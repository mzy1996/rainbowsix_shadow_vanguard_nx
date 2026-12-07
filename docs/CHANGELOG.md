# Changelog

## 0.0.1 — 2026-12-07

* **Black screen on the first hardware run.** The port's `glViewport` /
  `glScissor` wrappers looked their "real" entry point up with
  `dcr_gl_lookup()`, which answers with the *wrapper* (that is what
  `port_gl_wrap` is for), so the first viewport the engine's GLES2 driver set
  called itself until the stack died. The real pointers are now captured in
  `port_gl_wrap` and every wrapper refuses to call itself; the same hardening
  covers `glBindFramebuffer`, `glGetString` and `glCompressedTexImage2D`.
* `Game.db()` / `Game.dc()` — the device id the licence check hashes through
  `GLUtils.Device.a()` — now answer a fixed, phone-shaped id. Before, the
  method was unhandled, the engine got a NULL array and threw
  `ArrayIndexOutOfBoundsException` from `GetByteArrayRegion`.
* First-call traces of `glGetString`, `glViewport` and `glBindFramebuffer`
  written to `debug.log` for the next bring-up round.
