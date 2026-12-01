# Issue #83: game crashed after 9 minutes (exit 3)

Issue: DivinusX/a-port-of-the-order-1886-thats-actually-alive#83 (no text; three attachments).
Branch: `fix/issue-83-crash` from `release/v0.2.64`. Status: **diagnosed to the failing guest
code; root cause of the exhaustion not established; no code change.**

## Evidence

All three attachments were downloaded and read in full. `20261201T031356.150465Z-boot.json` and
`last-run.json` are byte-identical; their `log` names the attached boot log, so they describe
the same session.

| | |
|---|---|
| Release | v0.2.63 (`source_revision 0d6b00b`, `source_dirty false`), runtime SHA256 `d3ac4756…` |
| Game | CUSA00076, APP_VER 01.02, image `a4bac7f5…` |
| GPU | NVIDIA GeForce RTX 4070 SUPER |
| Settings | DLSS (preset K, 2560x1067 internal), render width 2560, 60 FPS (vblank 60, cap 120), borderless, vsync, F1 menu on, shadows off, `ORDER1886_DMEM_MB=5280` |
| Result | `status failed`, runtime exit code 3 after 541.8 s; no `STOP:` line |

## Session

Boot, warm-up (346 of 939 pipelines, 593 refused: the #79 behaviour, not related to the crash),
guest start, 27 000 DLSS frames of play, save mounts (`Profile`, `Playthrough00`), a first
`Trophy Unlock Thread` (play continued), a second one, then:

```
Fault: write access to 0000000000000000 at guest offset 0x95e2fa (thread 18624)
  rax=0000000000000000 rbx=00000010099ded00 rcx=fffffffdffffffff ...
  #0 0x95ee3c  #1 0x976181  #2 0x976de1  #3 0x25904f  #4 0x9922da ... #10 0xdf
```

Exit code 3 follows the runtime's guest-fault report. The faulting thread is the game's main
thread (frame #10 is next to the entry at guest offset 0xa0), not the trophy thread. The SRT
offset errors before it are shader-translation messages present in healthy runs.

## What the guest code does

Disassembled from an image prepared locally with the reporter's recipes (60 FPS, width 2560;
the language recipe differs per edition, so the image hash differs; the code at these offsets is
the 1.02 executable):

- `#1` 0x976181: a growable array of 0x1D0-byte elements is resized through its allocator's
  virtual reallocate (`call [rax+18h]`, size `n * 0x1D0`). `#2`..`#4` are per-frame world update
  code (a loop over objects of stride 0x1BF0, scaled by the frame time).
- `#0` 0x95ee3c -> 0x95e230: a pool allocator. Its free list is empty (`cmp r8d,-1; je`), so it
  falls back to `call 0x205650`, the game's own general heap (an mspace-style allocator compiled
  into the game: 0x66c0 / 0x39c0 / 0xc660 are game functions, not imports).
- 0x95e2fa: the game writes the block header `0xFFFFFFFDFFFFFFFF` to the returned pointer
  without checking it. The heap returned null.

So the crash is **the game's own heap running out**, observed as a null write. The runtime did
not fault; no host allocation, Vulkan call or HLE function is on the faulting path.

## What is not established

- Which heap ran out and why. Ruled out: guest direct memory (allocations peak at 4558 MB of the
  5280 MB budget and stop ~2400 lines before the fault). Not ruled out: the 2560 render recipe
  (`scripts/order1886_resolution.py` grows the GPU heap, render-target stack and Iggy pool),
  growth tied to 60 FPS, or a runtime behaviour that lets a game container grow.
- Whether the trophy unlock just before the fault is related. The trophy HLE
  (`src/runtime_trophies.c`) logged neither an unlock nor a failure, and the fault is on the main
  thread.

Checked history (v0.2.28, v0.2.30, v0.2.37, v0.2.46, v0.2.60 FSR 4, v0.2.60 F1 persistence):
none touches the game's heap or this path, and none of their failure signatures (driver
rejection, device lost, constant-ring wait, FPS counter, assertion) appears in this log.

## Reproduction attempt

v0.2.64 development runtime (`out/order1886-runtime.exe`, v0.2.63 plus #79 diagnostics) on an
NVIDIA RTX 5050 Laptop GPU, Windows 11: 60 FPS, render width 2560, borderless, Prologue >
Desperate Measures (a looping QTE scene), 1081 s. **No fault**; the game was still running at
the end. Limits: DLSS did not load (the development build has no DLSS provider, FSR 1 presented),
the scene is not the reporter's, and no trophy unlocked.

## Change

None to code. A fix would need to show which heap is exhausted and why; patching the game's
allocator to tolerate null, or enlarging a heap blindly, would hide the defect.

## F1 menu

No F1 code was touched. `gpu/shim/ps4_overlay.cpp` toggles the menu on F1 or Insert and closes
it on Esc; the log line `menu ready (Insert or R3+L2)` omits F1 but the key is handled. F1
regression tests were not run (no change to test).

## Next evidence to collect

From the reporter: where in the game it happened, whether it happens again at the same place,
and whether it happens with render width 1920 (original). A reproduction at the reporter's save
point would allow a guest-memory dump (`ORDER1886_FATAL_DUMP`) of the allocator at `rbx`.
