# Design

## Context

See `proposal.md` - Why. Constraints that shape the approach:

- MinGW-w64 GCC 16.2.0 on x86-64 emits `call ___chkstk_ms` (three underscores)
  for a prologue that allocates a frame large enough to probe. Measured during
  the explore spike with `-Os -ffreestanding` and default probing:
  `src/bignumber/bignumber.c`, `src/crypto/ec_p256.c`, and
  `src/tls/tls_handshake.c` all reference it; a VLA/`alloca` emits the call
  followed by `subq %rax, %rsp`; a 3976-byte local already triggers it, so the
  trigger is near one page rather than strictly above 4096 bytes.
- `libgcc` provides the symbol; freestanding builds do not link it.
- Linux x86-64 does not need this helper for normal stack growth, so the issue
  is Windows-specific.
- All 16 in-repo freestanding Windows demo scripts and the `fundamental-cli`
  build template compile `arch/startup/windows-amd64/windows.c` to obtain
  `mainCRTStartup` and the `cli_main` argument bridge. Consumers that supply
  their own entry point must also provide the helper (or link the startup
  object); this precondition is documented in the README.

## Goals / Non-Goals

**Goals:**

- Resolve `___chkstk_ms` from the library in `-nostdlib` builds with probing
  enabled.
- Keep the change contained so existing freestanding consumers that already
  link the startup object need no new source file in their build lists.
- Prove the behavior with a freestanding test that uses a multi-page frame and
  directly checks the helper's register contract.

**Non-Goals:**

- Providing `__chkstk` (the 32-bit x86 variant) or ARM64 variants; the library
  only targets x86-64 on Windows today.
- Implementing general stack-clash hardening beyond the compiler's own probing.
- Changing `fundamental-cli` here; it is a separate repository and can stop
  passing `-mno-stack-arg-probe` once it re-vendors this change.

## Decisions

### D1. Define the helper in the Windows startup object

`arch/startup/windows-amd64/windows.c` gains a file-scope `__asm__` block that
emits `___chkstk_ms`. Alternatives:

- *Link `libgcc`* — rejected: contradicts the dependency-free goal in the
  proposal.
- *Keep `-mno-stack-arg-probe`* — rejected: reintroduces the guard-page crash
  the issue reports.
- *Add a new `.S`/`.c` file to every build script* — rejected: it would add a
  second source-list edit to the same set of scripts this change already
  updates, and a consumer that forgets it silently regresses. A dedicated file
  can be introduced later if non-startup consumers need the helper.

File-scope asm is used instead of a separate `.S` because the build system
enumerates `.c` files explicitly; it emits the same COFF symbol with GCC and
needs no build-system changes. The README link command now includes the startup
object so the helper is actually present.

### D2. Mirror the established `_chkstk_ms` probing algorithm

The helper is called with the requested frame size in `RAX` before the caller
executes `sub %rax, %rsp`. It saves `RCX`/`RAX`, computes the return-address
location, then touches one byte per 4 KiB page while walking down to the
requested depth, and finally restores the registers. Its first probe address is
the return-address slot plus eight bytes (the caller's pre-call stack pointer)
minus the requested size, so for a request of one page or less it touches only
one byte at that depth rather than a full page below; that is why the spec does
not claim a full-page probe in that case. This is the same shape used by MinGW's `libgcc`
implementation and matches Windows on-demand stack growth (each touch commits a
page through the guard page).

The symbol is spelled with three underscores because that is the COFF name GCC
references on this ABI.

### D3. Drop the `-mno-stack-arg-probe` workaround

The README zero-stdlib instructions and the 16 freestanding demo build scripts
stop passing `-mno-stack-arg-probe`. All those demos already link the startup
object, so the helper resolves and probing stays enabled. Every updated demo is
rebuilt during implementation to catch link failures rather than relying on a
`grep`.

### D4. Regression test compiles freestanding with probing enabled

A new `tests/stackprobe/` suite builds `test.exe`/`test` with `-nostdlib` and
without `-mno-stack-arg-probe`. It has two parts:

- A portable `noinline` function with a volatile 12 KiB frame, written and read
  on every page, proving the probed frame is usable.
- A Windows-only unit (`test_stack_probe_abi_windows.c`) that calls the helper
  directly from inline asm with boundary sizes (0, 1, 0xfff, 0x1000, 0x1001,
  0x2fff, 0x3000), planting sentinels in `RCX`/`RBX` to verify the register
  contract. The Windows build script enables it with
  `-DFUNDAMENTAL_TEST_STACK_PROBE_ABI`; the shared test source carries no
  platform `#ifdef`.

The test enters through `cli_main`, matching the startup bridge. Linux runs the
portable part through its freestanding startup to keep that path covered; it
does not exercise the Windows helper.

## Risks / Trade-offs

- **Duplicate symbol when a consumer also links `libgcc`** → archive members
  are only extracted when an undefined symbol needs them; because the startup
  object defines `___chkstk_ms`, `libgcc`'s `_chkstk_ms.o` member is not pulled
  in. This holds for normal MinGW `-lgcc` linking, not for forcibly linking
  both objects.
- **Assembly is toolchain-specific** → the project only supports GCC/MinGW on
  x86-64; a non-GCC build would need its own runtime anyway.
- **Demos may reveal pre-existing large-frame bugs once probing is on** → that
  is the intended safety improvement; any failure is a real guard-page bug, not
  a regression from this change.
- **Test frame optimized away** → the frame is `volatile`, written on every
  page, and the function is `noinline`, so the allocation is required; the
  Windows binary is also checked to contain a `___chkstk_ms` call.

## Migration Plan

Consumers delete `-mno-stack-arg-probe` from their freestanding Windows builds
and keep linking the startup object; no API or source-list change is required.
Rollback is re-adding the flag, which restores the old (unsafe) behavior without
recompiling the library.