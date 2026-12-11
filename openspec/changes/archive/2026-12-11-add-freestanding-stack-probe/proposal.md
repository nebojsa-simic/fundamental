# Proposal

## Why

Freestanding `-nostdlib` Windows builds currently have to pass
`-mno-stack-arg-probe` (or link `libgcc`) because the compiler emits calls to
`___chkstk_ms` for functions whose stack frame is large enough to trigger
probing. Disabling probing is unsafe: large-frame paths such as the TLS
handshake, `bignumber.c`, and `ec_p256.c` can skip the stack guard page and
fault. Linking `libgcc` contradicts the library's dependency-free, zero-stdlib
goal (GitHub issue #5).

## What Changes

- Provide the x86-64 Windows stack-probe helper `___chkstk_ms` in the
  freestanding startup support, so `-nostdlib` links that include the startup
  object resolve it without `libgcc` and without disabling stack probing.
- Enable stack probing in freestanding builds and documentation: drop the
  `-mno-stack-arg-probe` workaround from the zero-stdlib build instructions and
  the 16 freestanding Windows demo build scripts, and document that the startup
  object must be part of the link.
- Add a freestanding regression test that (a) runs a function with a
  multi-page stack frame under probing and (b) directly checks the helper's
  `RAX`/`RCX`/`RBX` preservation across boundary sizes. Windows exercises the
  helper; Linux runs the same portable test through its freestanding startup.

## Capabilities

### New Capabilities

- `freestanding-runtime`: Runtime support required to link and execute
  `-nostdlib` freestanding binaries, including the Windows stack-probe helper.

### Modified Capabilities

(none; the helper lives in the Windows startup object, which the existing
`startup-framework` spec does not describe - that spec covers the initialization
dispatcher, not the freestanding entry/runtime shim.)

## Impact

- `arch/startup/windows-amd64/windows.c` (defines `___chkstk_ms`)
- `README.md` (zero-stdlib build instructions no longer disable probing and now
  show the startup object in the link)
- New `tests/stackprobe/` build scripts and test units
- 16 freestanding Windows demo build scripts drop `-mno-stack-arg-probe`
  (including `demos/gpt-demo/tools/build-windows-amd64.bat`)
- Consumers must link the Windows startup object (already required for the
  freestanding `mainCRTStartup`/`cli_main` entry); a consumer that supplies its
  own entry point instead must provide the helper itself (the symbol is strong,
  so both cannot be linked).
- No public API change.