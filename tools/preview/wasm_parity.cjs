"use strict";
// Runs the real Emscripten module. No substitute or JavaScript model is used.
const fs = require("node:fs");
const crypto = require("node:crypto");
const assert = require("node:assert/strict");
const vm = require("node:vm");
const {performance} = require("node:perf_hooks");

function canonical(value) {
  if (Array.isArray(value)) return `[${value.map(canonical).join(",")}]`;
  if (value && typeof value === "object") {
    return `{${Object.keys(value).sort().map((key) => `${JSON.stringify(key)}:${canonical(value[key])}`).join(",")}}`;
  }
  return JSON.stringify(value);
}

function digest(value) {
  return crypto.createHash("sha256").update(canonical(value)).digest("hex");
}

function semantic(snapshot) {
  const result = {...snapshot, stats: {...snapshot.stats}};
  for (const key of ["step_us", "mean_step_us", "max_step_us", "render_us"]) delete result.stats[key];
  return result;
}

async function main() {
  const payload = JSON.parse(fs.readFileSync(0, "utf8"));
  const factory = require(payload.core_module);
  const core = await factory();
  const createAdapter = require(payload.adapter);
  const adapter = createAdapter(core, payload.metadata);
  const api = adapter.request;
  const catalogue = api("/api/catalogue");
  assert.equal(catalogue.core_fingerprint, payload.metadata.core_fingerprint);
  assert.equal(catalogue.runtime, "WebAssembly");
  const report = {
    passed: false, node_version: process.version, checked_snapshots: 0,
    checked_projection_frames: 0, simulated_ticks: 0, adversarial_checks: 0,
    final_hashes: [], mismatches: [],
  };
  const started = performance.now();
  try {
    for (const test of payload.cases) {
      const created = api("/api/session", {scene: test.scene, seed: test.seed});
      const session = created.session;
      let current = created.state;
      let tick = 0;
      try {
        for (const expected of test.checks) {
          if (expected.tick > tick) {
            current = api("/api/step", {session, sequence: payload.trace.slice(tick, expected.tick)}).state;
            report.simulated_ticks += expected.tick - tick;
            tick = expected.tick;
          }
          const state = semantic(current);
          const actual = digest(state);
          report.checked_snapshots++;
          report.checked_projection_frames += 6;
          if (actual !== expected.semantic_sha256) {
            const fields = Object.keys(expected.field_digests).filter((key) => digest(state[key]) !== expected.field_digests[key]);
            report.mismatches.push({scene: test.name, seed: test.seed, tick, expected_hash: expected.hash,
              actual_hash: state.hash, differing_fields: fields});
            // Preserve the first causal divergence instead of flooding the log.
            if (report.mismatches.length >= 5) throw new Error("Native/WebAssembly parity failed");
          }
          assert.equal(current.valid, true, `${test.name} invariant failure`);
          assert.ok(current.stats.frame_load <= 4096, `${test.name} output budget exceeded`);
          assert.ok(current.population.every((count, id) => id === 0 || count <= 15), `${test.name} population cap exceeded`);
        }
        report.final_hashes.push({scene: test.name, seed: test.seed, hash: current.hash});
        // Reset must clear presentation history as well as model state.
        const reset = api("/api/reset", {session, scene: test.scene, seed: test.seed}).state;
        assert.equal(digest(semantic(reset)), test.checks[0].semantic_sha256, "Reset retained old state or afterglow");
      } finally {
        api("/api/close", {session});
      }
    }

    function rejected(action) {
      assert.throws(action);
      report.adversarial_checks++;
    }
    for (const seed of [-1, 1.5, 9007199254740992, "18446744073709551616", "-1", "", true, {}, null]) {
      rejected(() => api("/api/session", {scene: 2, seed}));
    }
    for (const scene of [-1, 255, 2.5, "2", null]) {
      rejected(() => api("/api/session", {scene, seed: "1"}));
    }
    const created = api("/api/session", {scene: 2, seed: "0x8000000000000001"});
    const session = created.session;
    assert.equal(created.state.seed, "9223372036854775809");
    report.adversarial_checks++;
    const before = digest(semantic(created.state));
    for (const sequence of [
      [{tap: 1}, {unknown: 1}], [{tap: 1}, {shake: NaN}], [{tap: 1}, {shake: Infinity}],
      [{tap: 1}, {shake: 1e300}], [{tap: 1}, {gravity_x: "1"}], [{tap: 1}, []],
      Array.from({length: 601}, () => ({})), "invalid",
    ]) {
      rejected(() => api("/api/step", {session, sequence}));
      assert.equal(digest(semantic(api("/api/step", {session, steps: 0}).state)), before,
        "A rejected trace chunk partially changed the world");
    }
    for (const steps of [-1, 601, 1.5, "2", null, NaN]) {
      rejected(() => api("/api/step", {session, steps}));
    }
    rejected(() => api("/api/reset", {session, scene: catalogue.scenes[1].id, seed: "bad"}));
    assert.equal(digest(semantic(api("/api/step", {session, steps: 0}).state)), before);
    report.adversarial_checks++;
    api("/api/close", {session});
    rejected(() => api("/api/step", {session, steps: 1}));
    const sessions = [];
    for (let index = 0; index < 16; index++) {
      sessions.push(api("/api/session", {scene: 2, seed: String(index + 1)}).session);
    }
    rejected(() => api("/api/session", {scene: 2, seed: "99"}));
    for (const key of sessions) api("/api/close", {session: key});
    const replacement = api("/api/session", {scene: 2, seed: "99"});
    assert.equal(replacement.state.seed, "99");
    api("/api/close", {session: replacement.session});
    report.adversarial_checks++;

    // Exercise the delivered file's browser loader branch with no network.
    // This Node VM check does not claim actual browser/OS visual qualification.
    const html = fs.readFileSync(payload.standalone_html, "utf8");
    const scripts = Array.from(html.matchAll(/<script>\n([\s\S]*?)\n<\/script>/g), (match) => match[1]);
    assert.equal(scripts.length, 4, "Standalone HTML lost an inline script");
    assert.equal(/<script[^>]+\bsrc\s*=/.test(html), false, "Standalone HTML requires an external script");
    assert.equal(/<link[^>]+\brel=["']stylesheet/.test(html), false, "Standalone HTML requires an external stylesheet");
    let networkAttempts = 0;
    const forbiddenNetwork = () => { networkAttempts++; throw new Error("Standalone loader tried network I/O"); };
    const sandbox = {
      WebAssembly, performance, TextDecoder, TextEncoder, atob, btoa, setTimeout, clearTimeout,
      console, fetch: forbiddenNetwork, XMLHttpRequest: forbiddenNetwork,
      document: {currentScript: {src: "file:///offline/espsand/index.html"}},
      location: {href: "file:///offline/espsand/index.html"},
    };
    sandbox.window = sandbox;
    const context = vm.createContext(sandbox);
    for (const source of scripts.slice(0, 3)) vm.runInContext(source, context, {timeout: 30000});
    const standalone = await context.ESPSAND_LOCAL.ready;
    try {
      const test = payload.cases.find((item) => item.seed === "18446744073709551615");
      const local = await context.ESPSAND_LOCAL.request("/api/session", {scene: test.scene, seed: test.seed});
      const expected = test.checks.find((check) => check.tick === 37);
      const stepped = await context.ESPSAND_LOCAL.request("/api/step", {session: local.session, sequence: payload.trace.slice(0, 37)});
      assert.equal(digest(semantic(stepped.state)), expected.semantic_sha256);
      assert.equal(networkAttempts, 0);
      report.standalone_loader = {passed: true, environment: "Node VM; browser loader branch, file URL, network disabled",
        scripts_inlined: scripts.length, seed: test.seed, replayed_ticks: 37, hash: stepped.state.hash,
        network_attempts: networkAttempts, actual_browser_test: false};
    } finally {
      standalone.close();
    }
    report.passed = report.mismatches.length === 0;
  } catch (error) {
    report.error = error.stack || String(error);
  } finally {
    report.elapsed_seconds = (performance.now() - started) / 1000;
    adapter.close();
  }
  process.stdout.write(JSON.stringify(report));
  process.exitCode = report.passed ? 0 : 1;
}

main().catch((error) => {
  process.stdout.write(JSON.stringify({passed: false, error: error.stack || String(error)}));
  process.exitCode = 1;
});
