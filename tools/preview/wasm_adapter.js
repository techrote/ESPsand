/* Thin C-ABI transport only. All world updates and rendering remain in C++. */
(function (root, createAdapter) {
  "use strict";
  if (typeof module === "object" && module.exports) {
    module.exports = createAdapter;
    return;
  }
  const ready = root.createESPsandModule().then((core) =>
    createAdapter(core, root.ESPSAND_WASM_METADATA));
  root.ESPSAND_LOCAL = {
    runtime: "WebAssembly",
    ready,
    async request(path, body) {
      const adapter = await ready;
      // Yield between replay chunks so a long imported trace can still paint.
      await new Promise((resolve) => setTimeout(resolve, 0));
      return adapter.request(path, body);
    },
  };
})(typeof window === "object" ? window : this, function createAdapter(core, metadata) {
  "use strict";
  const fields = [
    "gravity_x", "gravity_y", "gravity_magnitude", "gravity_confidence", "shake", "motion",
    "tap", "spin", "combo", "combo_event", "touch", "touch_position", "touch_strength",
    "noise", "noise_event",
  ];
  const defaults = [0, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, .5, 0, 0, 0];
  const fieldSet = new Set(fields);
  const maxSeed = 0xffffffffffffffffn;
  const catalogue = JSON.parse(core.UTF8ToString(core._espsand_preview_catalogue()));
  if (!metadata || !/^[a-f0-9]{64}$/.test(metadata.core_fingerprint || "")) {
    throw new Error("Missing or invalid C++ source fingerprint");
  }
  catalogue.core_fingerprint = metadata.core_fingerprint;
  catalogue.runtime = "WebAssembly";
  catalogue.timing_domain = "browser/Node WebAssembly clock; not ESP32 device timing";
  const sceneIds = new Set(catalogue.scenes.map((scene) => scene.id));
  const sessions = new Map();
  let nextSession = 1;
  let closed = false;
  const inputPointer = core._malloc(fields.length * Float32Array.BYTES_PER_ELEMENT);
  if (!inputPointer) throw new Error("Could not allocate WebAssembly input buffer");

  function object(value, label) {
    if (value === null || typeof value !== "object" || Array.isArray(value)) {
      throw new Error(`${label} must be an object`);
    }
    return value;
  }

  function integer(value, label) {
    if (typeof value !== "number" || !Number.isSafeInteger(value)) {
      throw new Error(`${label} must be an integer`);
    }
    return value;
  }

  function seed64(value) {
    if (typeof value === "number") {
      if (!Number.isSafeInteger(value)) {
        throw new Error("Pass a 64-bit seed as a decimal or hexadecimal string");
      }
    } else if (typeof value === "string") {
      value = value.trim();
      if (!/^(?:[0-9]+|0[xX][0-9a-fA-F]+)$/.test(value)) {
        throw new Error("Seed must be an unsigned 64-bit integer");
      }
    } else {
      throw new Error("Seed must be an integer or string");
    }
    const seed = BigInt(value);
    if (seed < 0n || seed > maxSeed) throw new Error("Seed must be an unsigned 64-bit integer");
    return seed;
  }

  function sceneId(value) {
    const scene = integer(value, "Scene");
    if (!sceneIds.has(scene)) throw new Error("Unknown product scene");
    return scene;
  }

  function inputFrame(controls) {
    if (controls === undefined || controls === null) controls = {};
    object(controls, "Input");
    for (const key of Object.keys(controls)) {
      if (!fieldSet.has(key)) throw new Error(`Unknown input field: ${key}`);
    }
    const values = new Float32Array(fields.length);
    fields.forEach((field, index) => {
      const value = Object.hasOwn(controls, field) ? controls[field] : defaults[index];
      if (typeof value !== "number" || !Number.isFinite(value) || Math.abs(value) > 1e30) {
        throw new Error("Input values must be finite numbers with magnitude at most 1e30");
      }
      values[index] = value;
      if (!Number.isFinite(values[index])) throw new Error("Input values must fit a finite float32");
    });
    return values;
  }

  function snapshot(session) {
    return JSON.parse(core.UTF8ToString(core._espsand_preview_snapshot(session.handle)));
  }

  function closeSession(key) {
    const session = sessions.get(key);
    if (session) {
      core._espsand_preview_destroy(session.handle);
      sessions.delete(key);
    }
  }

  function step(session, values, count) {
    // Read the current heap view in case the build policy ever permits growth.
    core.HEAPF32.set(values, inputPointer >>> 2);
    core._espsand_preview_step(session.handle, inputPointer, count);
  }

  function request(path, body) {
    if (closed) throw new Error("WebAssembly evaluator has closed");
    if (path === "/api/catalogue") return JSON.parse(JSON.stringify(catalogue));
    object(body, "Request");
    if (path === "/api/session") {
      const scene = sceneId(body.scene === undefined ? 2 : body.scene);
      const seed = seed64(body.seed === undefined ? 1 : body.seed);
      const now = Date.now();
      for (const [key, session] of sessions) {
        if (now - session.lastUsed > 3600000) closeSession(key);
      }
      if (sessions.size >= 16) throw new Error("Maximum 16 active evaluator sessions");
      const handle = core._espsand_preview_create(scene, seed);
      if (!handle) throw new Error("Could not allocate WebAssembly preview");
      const key = `wasm-${nextSession++}`;
      const session = {handle, scene, seed, lastUsed: now};
      sessions.set(key, session);
      return {session: key, state: snapshot(session)};
    }
    const session = sessions.get(body.session);
    if (!session) throw new Error("Session expired; reload the evaluator");
    session.lastUsed = Date.now();
    if (path === "/api/reset") {
      const scene = body.scene === undefined || body.scene === null ? session.scene : sceneId(body.scene);
      const seed = body.seed === undefined || body.seed === null ? session.seed : seed64(body.seed);
      core._espsand_preview_reset(session.handle, scene, seed);
      session.scene = scene;
      session.seed = seed;
    } else if (path === "/api/step") {
      if (body.sequence !== undefined && body.sequence !== null) {
        if (!Array.isArray(body.sequence) || body.sequence.length > 600) {
          throw new Error("Trace chunk must contain at most 600 frames");
        }
        // Validation is atomic: a bad later frame must not advance the world.
        const frames = body.sequence.map(inputFrame);
        for (const frame of frames) step(session, frame, 1);
      } else {
        const count = integer(body.steps === undefined ? 1 : body.steps, "Steps");
        if (count < 0 || count > 600) throw new Error("Steps must be between 0 and 600 per request");
        const values = inputFrame(body.input);
        step(session, values, count);
      }
    } else if (path === "/api/close") {
      closeSession(body.session);
      return {closed: true};
    } else {
      throw new Error("Unknown operation");
    }
    return {state: snapshot(session)};
  }

  function close() {
    if (closed) return;
    for (const key of sessions.keys()) closeSession(key);
    core._free(inputPointer);
    closed = true;
  }

  return {request, close};
});
