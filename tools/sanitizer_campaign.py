#!/usr/bin/env python3
"""Qualify selected shared-core suites under ASan/UBSan and record static stack frames.

Requires the existing native C++ compiler and PlatformIO's downloaded Unity source.
No toolchain or dependency is downloaded. Stack reports are separate, unsanitized
compiler observations: individual function frames, not whole call-chain bounds.
Leak detection is disabled only if its valid-program probe explicitly reports
ptrace incompatibility; address and undefined-behaviour gates remain enabled.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
SUITES = (
    "test_product_anthology", "test_product_admission", "test_advanced_materials", "test_ecology_scenes",
    "test_runtime_delivery", "test_output_exact", "test_presentation", "test_simulation_core",
)
SANITIZERS = ["-fsanitize=address,undefined,float-cast-overflow", "-fno-sanitize-recover=all"]
STRICT = ["-Wall", "-Wextra", "-Wpedantic", "-Werror"]


def fingerprint(paths, root):
    digest = hashlib.sha256()
    for path in sorted(paths):
        label = path.relative_to(root).as_posix() if path.is_relative_to(root) else str(path)
        digest.update(label.encode())
        digest.update(path.read_bytes())
    return digest.hexdigest()


def version(compiler):
    return subprocess.check_output([compiler, "--version"], text=True).splitlines()[0]


def execute(command, log, *, cwd, env=None, timeout=240):
    started = time.perf_counter()
    try:
        result = subprocess.run(command, cwd=cwd, env=env, text=True,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        text = result.stdout
        code = result.returncode
    except subprocess.TimeoutExpired as error:
        partial = error.stdout or ""
        text = partial.decode(errors="replace") if isinstance(partial, bytes) else partial
        text += f"\nCampaign timeout after {timeout} seconds.\n"
        code = -999
    log.write_text(text)
    return {"returncode": code, "wall_seconds": time.perf_counter() - started,
            "log": str(log), "command": list(map(str, command))}, text


def stack_report(compiler, flags, sources, include, destination):
    destination.mkdir(parents=True, exist_ok=True)
    command = [compiler, "-std=gnu++17", *flags, *STRICT, "-fstack-usage", "-I" + str(include),
               "-c", *map(str, sources)]
    result, text = execute(command, destination / "compile.log", cwd=destination)
    result.update({"compiler": version(compiler), "available": result["returncode"] == 0,
                   "scope": "Unsanitized individual function frames emitted by this compiler and these flags; excludes whole-call-chain, interrupt/RTOS and device execution measurements"})
    if result["returncode"] != 0:
        result["error_excerpt"] = text[-2000:]
        return result
    frames = []
    for file in sorted(destination.glob("*.su")):
        for line in file.read_text().splitlines():
            parts = line.rsplit("\t", 2)
            if len(parts) == 3 and parts[1].isdigit():
                frames.append({"function": parts[0], "bytes": int(parts[1]), "kind": parts[2],
                               "file": file.name})
    frames.sort(key=lambda item: (-item["bytes"], item["function"]))
    result["frame_count"] = len(frames)
    result["largest_individual_frame_bytes"] = max((frame["bytes"] for frame in frames), default=0)
    result["unbounded_dynamic_frames"] = [frame for frame in frames if frame["kind"] == "dynamic"]
    result["largest_frames"] = frames[:40]
    (destination / "frames.json").write_text(json.dumps(frames, indent=2) + "\n")
    return result


def campaign(root, output, unity, cxx, cc, target_cxx, stack):
    sources = sorted((root / "lib/espsand_core/src").glob("*.cpp"))
    include = root / "lib/espsand_core/include"
    headers = sorted(include.rglob("*.hpp"))
    tests = [root / "test" / suite / "test_main.cpp" for suite in SUITES]
    unity = unity or root / ".pio/libdeps/native/Unity/src"
    unity = unity.resolve()
    for path in tests + [unity / "unity.c", unity / "unity.h", unity / "unity_internals.h"]:
        if not path.is_file():
            raise RuntimeError(f"Required source missing: {path}. Pass --unity if needed.")
    cxx = cxx or os.environ.get("CXX") or shutil.which("g++") or shutil.which("clang++")
    cc = cc or os.environ.get("CC") or shutil.which("gcc") or shutil.which("clang")
    if not cxx or not cc:
        raise RuntimeError("A native C and C++ compiler are required")
    compiled_inputs = sources + headers + tests + sorted(unity.glob("*.h")) + [unity / "unity.c"]
    identity = fingerprint(compiled_inputs, root)
    output.mkdir(parents=True, exist_ok=True)
    report = {
        "schema": 1, "passed": False, "source_root": str(root),
        "compiled_inputs_sha256": identity,
        "script_sha256": hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),
        "compiler": version(cxx), "c_compiler": version(cc),
        "host": {"system": platform.system(), "machine": platform.machine(), "release": platform.release()},
        "sanitizers": ["address", "undefined", "float-cast-overflow"],
        "scope": "Selected actual shared-core Unity suites on this host; no target-device execution or physical observations",
        "suites": [], "stack_usage": {},
    }
    try:
        report["git_commit"] = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
        report["working_tree_dirty"] = bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=root, text=True))
    except (OSError, subprocess.CalledProcessError):
        report["git_commit"], report["working_tree_dirty"] = "unavailable", None
    report["source_paths"] = [str(path.relative_to(root)) for path in sources + headers + tests]
    report["unity_directory"] = str(unity)
    unity_header = (unity / "unity.h").read_text()
    report["unity_version"] = ".".join(re.search(r"#define UNITY_VERSION_" + field + r"\s+(\d+)", unity_header)[1]
                                         for field in ("MAJOR", "MINOR", "BUILD"))
    environment = dict(os.environ)
    environment["ASAN_OPTIONS"] = "detect_leaks=1:halt_on_error=1:strict_string_checks=1"
    environment["UBSAN_OPTIONS"] = "halt_on_error=1:print_stacktrace=1"
    report["sanitizer_environment"] = {key: environment[key] for key in ("ASAN_OPTIONS", "UBSAN_OPTIONS")}
    # Fixed-address test executables avoid Linux PIE/shadow-address collisions. This is a
    # host qualification flag only; production firmware flags are never changed.
    pie_compile = ["-fno-pie"] if platform.system() == "Linux" else []
    pie_link = ["-no-pie"] if platform.system() == "Linux" else []
    flags = ["-std=c++17", "-O1", "-g", *STRICT, *SANITIZERS, "-fno-omit-frame-pointer", *pie_compile]
    report["project_compile_flags"] = flags
    started = time.perf_counter()
    try:
        # Use a unique intermediate directory; completed logs/binaries remain in output.
        with tempfile.TemporaryDirectory(prefix="objects-", dir=output) as temporary:
            objects = Path(temporary)
            probe = output / "runtime_probe.cpp"
            probe.write_text("int main() { volatile int i = 3; int* p = new int[4]{1,2,3,4}; int value = p[i]; delete[] p; return value == 4 ? 0 : 1; }\n")
            command = [cxx, *flags, str(probe), *pie_link, "-o", str(output / "runtime_probe")]
            built, text = execute(command, output / "runtime-probe-build.log", cwd=objects)
            if built["returncode"] != 0:
                report["runtime_probe"] = built
                raise RuntimeError("Sanitizer runtime probe did not compile: " + text[-2000:])
            probed, text = execute([str(output / "runtime_probe")], output / "runtime-probe.log",
                                   cwd=objects, env=environment)
            report["leak_sanitizer"] = {"enabled": True, "available": probed["returncode"] == 0}
            if probed["returncode"] != 0 and "LeakSanitizer does not work under ptrace" in text:
                report["leak_sanitizer"] = {
                    "enabled": False, "available": False,
                    "reason": "Runtime explicitly reports LeakSanitizer cannot operate under ptrace",
                    "failed_capability_probe": probed,
                }
                environment["ASAN_OPTIONS"] = environment["ASAN_OPTIONS"].replace("detect_leaks=1", "detect_leaks=0")
                report["sanitizer_environment"]["ASAN_OPTIONS"] = environment["ASAN_OPTIONS"]
                probed, text = execute([str(output / "runtime_probe")], output / "runtime-probe-address-undefined.log",
                                       cwd=objects, env=environment)
            report["runtime_probe"] = {**probed, "available": probed["returncode"] == 0}
            if probed["returncode"] != 0:
                raise RuntimeError("Sanitizer runtime is unavailable or failed its valid-program probe: " + text[-2000:])

            command = [cxx, *flags, "-I" + str(include), "-c", *map(str, sources)]
            built, text = execute(command, output / "shared-core-build.log", cwd=objects)
            report["shared_core_build"] = built
            if built["returncode"] != 0:
                raise RuntimeError("Sanitized shared-core compilation failed: " + text[-2000:])
            common = sorted(objects.glob("*.o"))
            fixtures = []
            for callback in ("setUp", "tearDown"):
                fixture = objects / (callback + ".c")
                fixture.write_text(f"void {callback}(void) {{}}\n")
                fixtures.append(fixture)
            command = [cc, "-std=c99", "-O1", "-g", *SANITIZERS, "-fno-omit-frame-pointer",
                       *pie_compile, "-I" + str(unity), "-c", str(unity / "unity.c"), *map(str, fixtures)]
            built, text = execute(command, output / "unity-build.log", cwd=objects)
            if built["returncode"] != 0:
                raise RuntimeError("Sanitized Unity compilation failed: " + text[-2000:])
            common += [objects / "unity.o"]
            for suite, source in zip(SUITES, tests):
                executable = output / suite
                # PlatformIO supplies empty callbacks only when a suite does not define them.
                # Preserve explicit suite callbacks and mirror that default for the others.
                source_text = source.read_text()
                callbacks = [objects / (name + ".o") for name in ("setUp", "tearDown")
                             if not re.search(r"void\s+" + name + r"\s*\([^)]*\)\s*\{", source_text)]
                command = [cxx, *flags, "-I" + str(include), "-I" + str(unity), str(source),
                           *map(str, common + callbacks), *pie_link, "-o", str(executable)]
                built, text = execute(command, output / (suite + "-build.log"), cwd=objects)
                if built["returncode"] != 0:
                    report["suites"].append({"suite": suite, "passed": False, "build": built})
                    raise RuntimeError(suite + " did not compile: " + text[-2000:])
                result, text = execute([str(executable)], output / (suite + ".log"),
                                       cwd=objects, env=environment)
                summary = re.search(r"(\d+) Tests (\d+) Failures (\d+) Ignored", text)
                result["suite"] = suite
                result["passed"] = result["returncode"] == 0 and summary is not None and int(summary[2]) == 0
                if summary:
                    result.update(tests=int(summary[1]), failures=int(summary[2]), ignored=int(summary[3]))
                report["suites"].append(result)
                print(f"{suite}: {'PASS' if result['passed'] else 'FAIL'} ({result['wall_seconds']:.2f}s)", flush=True)
                if not result["passed"]:
                    result["error_excerpt"] = text[-4000:]

        if stack:
            report["stack_usage"]["host"] = stack_report(cxx, ["-O2"], sources, include, output / "stack-host")
            if target_cxx is None:
                home = Path(os.environ.get("PLATFORMIO_CORE_DIR", str(Path.home() / ".platformio")))
                candidate = home / "packages/toolchain-xtensa-esp32s3/bin/xtensa-esp32s3-elf-g++"
                target_cxx = str(candidate) if candidate.is_file() else shutil.which("xtensa-esp32s3-elf-g++")
            if target_cxx:
                target = stack_report(target_cxx, ["-Os", "-fno-exceptions", "-fno-rtti"], sources,
                                      include, output / "stack-xtensa")
                target["scope"] = "Static Xtensa compiler view of pure core at the recorded -Os flags; not a full Arduino link/call-chain bound, stack watermark, or device timing"
                report["stack_usage"]["xtensa"] = target
            else:
                report["stack_usage"]["xtensa"] = {"available": False, "reason": "Pinned PlatformIO Xtensa compiler not present; no toolchain downloaded"}
        report["compiled_inputs_unchanged"] = fingerprint(compiled_inputs, root) == identity
        report["tests"] = sum(item.get("tests", 0) for item in report["suites"])
        report["passed"] = report["compiled_inputs_unchanged"] and len(report["suites"]) == len(SUITES) and all(item["passed"] for item in report["suites"])
    except Exception as error:
        report["error"] = str(error)
    finally:
        report["campaign_wall_seconds"] = time.perf_counter() - started
        (output / "report.json").write_text(json.dumps(report, indent=2) + "\n")
    print(json.dumps({key: report.get(key) for key in ("passed", "git_commit", "working_tree_dirty", "compiled_inputs_sha256", "tests", "campaign_wall_seconds", "error")}, indent=2))
    return report["passed"]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, default=ROOT)
    parser.add_argument("--output", type=Path, default=ROOT / ".build/sanitizers")
    parser.add_argument("--unity", type=Path, help="Existing Unity src directory")
    parser.add_argument("--cxx", help="Native C++ compiler")
    parser.add_argument("--cc", help="Native C compiler")
    parser.add_argument("--target-cxx", help="Optional existing pinned Xtensa compiler for static frames")
    parser.add_argument("--skip-stack", action="store_true", help="Run only the sanitizer campaign")
    args = parser.parse_args()
    passed = campaign(args.source_root.resolve(), args.output.resolve(), args.unity,
                      args.cxx, args.cc, args.target_cxx, not args.skip_stack)
    raise SystemExit(0 if passed else 1)


if __name__ == "__main__":
    main()
