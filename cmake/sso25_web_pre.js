// WebKit on Linux (GNOME Web and others) has shared memory on an isolated page but hides its name, and
// Emscripten then refuses to start a thread: the page stopped with "Runtime error". This gives the name
// back, on the page and in its workers.
if (typeof SharedArrayBuffer === 'undefined' && globalThis.crossOriginIsolated) {
  try {
    globalThis.SharedArrayBuffer = new WebAssembly.Memory({ initial: 0, maximum: 0, shared: true }).buffer.constructor;
  } catch (e) {}
}
