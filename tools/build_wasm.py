#!/usr/bin/env python3
"""Build a single-file, offline evaluator from the exact native/firmware C++ core.

Requires official emsdk 3.1.74 (https://github.com/emscripten-core/emsdk/tree/3.1.74).
Install/activate that SDK before running this tool; it does not download toolchains.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[1]
SDK_VERSION = "3.1.74"
# The SDK repository tag and the binary release package have different hashes.
SDK_GIT_COMMIT = "3d6d8ee910466516a53e665b86458faa81dae9ba"
SDK_RELEASE = "c2655005234810c7c42e02a18e4696554abe0352"
EXPORTS = [
    "_espsand_preview_create", "_espsand_preview_destroy", "_espsand_preview_reset",
    "_espsand_preview_step", "_espsand_preview_snapshot", "_espsand_preview_catalogue",
    "_malloc", "_free",
]


def source_files(root):
    sources = sorted((root / "lib/espsand_core/src").glob("*.cpp"))
    sources += [root / "tools/preview/bridge.cpp"]
    headers = sorted((root / "lib/espsand_core/include").rglob("*.hpp"))
    return sources, headers


def core_fingerprint(root, sources, headers):
    # Keep this source identity identical to tools/preview.py. Toolchain and ABI
    # are recorded separately so a replay can be checked across native and Wasm.
    digest = hashlib.sha256()
    for path in sources + headers:
        digest.update(str(path.relative_to(root)).encode())
        digest.update(path.read_bytes())
    return digest.hexdigest()


def script_tag(script):
    return "<script>\n" + re.sub(r"</script", r"<\\/script", script, flags=re.I) + "\n</script>"


def build(root, output, emxx):
    compiler = emxx or os.environ.get("EMXX") or shutil.which("em++")
    if not compiler:
        raise RuntimeError("Activate official emsdk 3.1.74, or pass --emxx /path/to/em++")
    version = subprocess.check_output([compiler, "--version"], text=True)
    if not re.search(r"\b3\.1\.74\b", version):
        raise RuntimeError(f"Expected pinned Emscripten {SDK_VERSION}; found: {version.splitlines()[0]}")
    web = root / "tools/preview"
    app = (web / "app.js").read_text()
    if "ESPSAND_LOCAL" not in app:
        raise RuntimeError("The evaluator app must dispatch api() through window.ESPSAND_LOCAL.request")
    sources, headers = source_files(root)
    if not sources or not headers:
        raise RuntimeError("Could not locate shared C++ core sources and headers")
    fingerprint = core_fingerprint(root, sources, headers)
    output.mkdir(parents=True, exist_ok=True)
    target = output / "espsand_core.js"
    command = [
        compiler, "-std=c++17", "-O2", "-Wall", "-Wextra", "-Wpedantic", "-Werror",
        "-ffp-contract=off", "--no-entry", "-I" + str(root / "lib/espsand_core/include"),
        *map(str, sources), "-sSINGLE_FILE=1", "-sMODULARIZE=1",
        "-sEXPORT_NAME=createESPsandModule", "-sWASM_BIGINT=1", "-sENVIRONMENT=web,node",
        "-sFILESYSTEM=0", "-sALLOW_MEMORY_GROWTH=0", "-sINITIAL_MEMORY=16777216",
        "-sSTACK_SIZE=262144", "-sEXIT_RUNTIME=0", "-sABORTING_MALLOC=0",
        "-sEXPORTED_FUNCTIONS=" + json.dumps(EXPORTS, separators=(",", ":")),
        '-sEXPORTED_RUNTIME_METHODS=["UTF8ToString","HEAPF32"]', "-o", str(target),
    ]
    print("Building the shared C++ core as single-file WebAssembly…", flush=True)
    subprocess.run(command, cwd=root, check=True)
    # Never package an artifact if any of its C++ inputs changed while compiling.
    if core_fingerprint(root, *source_files(root)) != fingerprint:
        raise RuntimeError("C++ sources changed during compilation; rerun the build")
    try:
        commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=root, text=True).strip()
        dirty = bool(subprocess.check_output(["git", "status", "--porcelain"], cwd=root, text=True))
    except (OSError, subprocess.CalledProcessError):
        commit, dirty = "unavailable", None
    metadata = {
        "schema": 1, "runtime": "WebAssembly", "core_fingerprint": fingerprint,
        "git_commit": commit, "working_tree_dirty": dirty,
        "emscripten_version": SDK_VERSION, "emsdk_git_commit": SDK_GIT_COMMIT,
        "emsdk_binary_release": SDK_RELEASE,
        "compiler": version.splitlines()[0], "linear_memory_bytes": 16777216,
        "timing_domain": "browser/Node WebAssembly clock; not ESP32 device timing",
    }
    html = (web / "index.html").read_text()
    style_link = '<link rel="stylesheet" href="/style.css">'
    app_link = '<script src="/app.js"></script>'
    if html.count(style_link) != 1 or html.count(app_link) != 1:
        raise RuntimeError("Expected exactly one evaluator stylesheet and app script")
    html = html.replace(style_link, "<style>\n" + (web / "style.css").read_text() + "\n</style>")
    # Text substitutions describe the actual transport used in this artifact.
    html = html.replace("NATIVE OBSERVATORY", "OFFLINE OBSERVATORY")
    html = html.replace("Connecting to C++ core", "Starting WebAssembly C++ core")
    html = html.replace("Native firmware simulation", "Shared firmware simulation")
    html = html.replace("same native model", "same C++ model")
    html = html.replace("runs the native core again", "runs the same C++ core again")
    html = html.replace("HOST MODEL /", "WASM MODEL /")
    html = html.replace("C++ model bytes on this host", "C++ model bytes in WebAssembly")
    html = html.replace("includes host scheduling noise", "includes browser scheduling noise")
    html = html.replace(
        "Python serves the evaluator; JavaScript controls and draws it. Simulation, ecology, materials, projection and power limiting execute natively.",
        "This file works offline. JavaScript controls and draws it; simulation, ecology, materials, projection and power limiting execute in the compiled C++ WebAssembly core.",
    )
    metadata_js = "window.ESPSAND_WASM_METADATA = " + json.dumps(metadata).replace("<", "\\u003c") + ";"
    bundle = "\n".join(script_tag(script) for script in (
        target.read_text(), metadata_js, (web / "wasm_adapter.js").read_text(), app,
    ))
    html = html.replace(app_link, bundle)
    destination = output / "index.html"
    destination.write_text(html)
    metadata["javascript_sha256"] = hashlib.sha256(target.read_bytes()).hexdigest()
    metadata["html_sha256"] = hashlib.sha256(destination.read_bytes()).hexdigest()
    metadata["html_bytes"] = destination.stat().st_size
    metadata["source_paths"] = [str(path.relative_to(root)) for path in sources + headers]
    (output / "build.json").write_text(json.dumps(metadata, indent=2) + "\n")
    print(json.dumps(metadata, indent=2))
    return metadata


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-root", type=Path, default=ROOT)
    parser.add_argument("--output", type=Path, default=ROOT / ".build/wasm")
    parser.add_argument("--emxx", help="Path to the pinned Emscripten C++ driver")
    args = parser.parse_args()
    build(args.source_root.resolve(), args.output.resolve(), args.emxx)


if __name__ == "__main__":
    main()
