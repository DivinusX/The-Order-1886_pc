# Issue #83: game crashed after 9 minutes (exit 3)

Issue: DivinusX/a-port-of-the-order-1886-thats-actually-alive#83 (no text; three attachments).
Branch: `fix/issue-83-crash` from `release/v0.2.64`. Status: **the failing allocator is the
game's fixed 350 MB Physics Heap; the crash was not reproduced locally (hospital and bridge,
reporter's settings, FSR 1 and DLSS); why the heap ran out is not established. Code change: the
fault report now prints r8..r15 and the stack, which hold the size of the failed request.**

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

## Which heap ran out (follow-up, 2026-12-01)

The game manages memory with the Elephant memory manager (strings "Elephant Memory Manager
Mode", "System.Global Game Heap", "SystemPaged.Physics Heap", "SystemPaged.Lua Heap").

- **The failing allocator is the game's "Physics Heap"** ("SystemPaged.Physics Heap"). The
  object in `rbx` at the fault (0x10099ded00) sits at the same address in a local run with the
  reporter's settings, and was read from that live process with ReadProcessMemory (read-only;
  guest addresses are host addresses): its name strings are "Physics Heap" and
  "SystemPaged.Physics Heap", and its region is 0x107f000000, 0x15e00000 bytes (350 MB).
- **Its budget is fixed at boot.** The reporter's log reserves that 350 MB range
  (`reserved virtual range 000000107f000000, size=367001600`) and immediately allocates all 175
  2 MB direct-memory pages for it, before the game starts. No direct or flexible allocation
  after boot belongs to it, so the runtime is not on the failing path: the heap ran out inside
  its own 350 MB.
- The failing request: the pool's small-block classes go up to 16 KB (`[pool+98h]` = 14) and
  the large path passes `size+8` to the backend. The caller grows a hash map's 0x1D0-byte
  record array (`0x976000`: 8-byte key of four 16-bit ids, 0x40000 buckets) by
  `capacity * 0x1D0` bytes, so the failed request is a large reallocation of that array. The
  map is cleared at 0x97631e/0x9765ba/0x97898d, so it does not grow forever: the failure is a
  peak. The size and the heap's free space at the moment are not in the log.
- The resolution recipe patches only GPU memory sizes (GPU heap, render-target stack, Iggy
  pool: direct memory type 3); it does not touch this heap. Direct memory was not exhausted:
  1398 allocations summing to 4554 MB of the 5280 MB pool, so no request failed for size and
  the 4096-slot block table was not full. (A failed `sceKernelAllocateDirectMemory` returns
  NO_SPACE without a log line, so this is inferred from the sum, not observed.)

## What is not established

- What fills the Physics Heap at the crash point, and why the reporter's settings make the
  hospital encounter crash every time while defaults do not. 60 FPS changes the engine's frame
  interval (`order1886-a8ce-engine-60-v1`), which plausibly changes the physics step and so
  the contact/pair counts; that is a hypothesis, not a measurement.
- The reporter's "ambient occlusion" does not match any setting in this port. Their effective
  settings (from `last-run.json`) were: 60 FPS, width 2560, original aspect, DLSS, motion blur,
  depth of field and film grain off, chromatic aberration on, and F1 shadows off and temporal
  AA off.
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

## Reproduction of the reporter's scenes (2026-12-01)

The reporter's new information: the crash repeated on the bridge right after Galahad's rocket
launcher, and an earlier crash happened every time in the hospital when shooting the first
werewolf in the head as it climbed the steps, until all settings went back to defaults.

Same machine and development runtime as above, the reporter's effective settings (60 FPS, width
2560, original aspect, motion blur, depth of field and film grain off), chapter select, a copy
of a playthrough save in a run state directory. Read-only samplers read the guest process while
playing (ReadProcessMemory; no runtime change): the Physics Heap object, and the two 0x1D0-record
maps and their 0x1A8-record siblings that live in that heap (`0x107f5e9260`, `0x107f5e9e90`,
`0x107f5e9228`, `0x107f5e9e58`: record capacity 8192, growth step 8192).

| Scene | Upscaler | Attempts | Result | Map peak (of 8192) |
|---|---|---|---|---|
| Hospital: IV "Left Behind", morgue lycan, headshots with the auto-rifle as it comes over the counter | FSR 1 | ~12 deaths and retries, 10 min | no fault | 145 / 636 / 397 / 446 |
| same | DLSS 310.9.16 preset K (the reporter's) | ~8 deaths and retries, 4 min | no fault | 145 / 632 / 397 / 434 |
| Bridge: VIII "The Battle of the Bridge", cover combat, grenades | DLSS | ~7 min | no fault | 293 / 395 / 185 / 158 |

- The hospital scene matches the report (the lycan walks up and climbs onto the slab; control is
  given back with the auto-rifle). Hits on the head were confirmed by the crosshair and ammo
  count in the shots, but I am a scripted player: the lycan won every time.
- The bridge's rocket-launcher moment was not reached.
- The maps never came near a resize: under 8% of their capacity. Two Physics Heap counters
  (`[backend+40h]` rises by 259 every 19 s whatever happens; `[backend+48h]` stays at 234 MB)
  are not usage measures; the heap's real free space was not measured.
- For DLSS the v0.2.56 package's `order1886_dlss.dll` and `nvngx_dlss.dll` were copied next to
  the development runtime (the bridge is unchanged since v0.2.56) and removed afterwards.

So the crash was **not reproduced**, and the settings matrix (1920/2560 x 30/60) was not run: with
no failing configuration it cannot single out a setting. Not established: whether the failed
request was a legitimate large resize (the heap was nearly full) or an absurd one (a count or
size corrupted earlier). The crash log cannot tell them apart.

## Change: the fault report shows the request

`src/probe.c` (`fatal_exception`, Windows): the guest fault report now also prints r8..r15 and
the top 32 stack words. At 0x95e2fa the pool function has pushed its caller's `rbx`, which holds
the size the game asked the Physics Heap for, at `[rbp-8]`; with the stack in the log the next
crash report gives that size, and a size of tens of GB would mean corruption rather than
exhaustion. It runs only when the process is already dying, so it costs nothing in play, and the
reporter needs no setting.

Verified on the real runtime: a thread started at address 0 inside a running game (run `h6`)
produced the report with the new lines, the fault dump, and exit 3:

```
  r8 =0000000000000000 r9 =0000000000000000 r10=0000000000000000 r11=0000000000000000
  r12=0000000000000000 r13=0000000000000000 r14=0000000000000000 r15=0000000000000000
  [rsp+00] 00007ffb3965dda7 0000000000000000 0000000000000000 0000000000000000
  ...
```

`bash build.sh --test`: 61 native checks pass. Linux: the signal handler prints no registers at
all and is unchanged; not built here.

No fix to the crash itself. Enlarging the Physics Heap (350 MB, fixed by the game at boot) or
making the allocator tolerate null would hide the defect without knowing it.

## F1 menu

No F1 code was touched. Checked with the rebuilt runtime, F1 menu on, bridge gameplay:

- F1 opens during gameplay and from the title; F1 and Esc close it; gameplay input resumes
  (aiming and walking after closing).
- Live: Shadows off took effect at once (`Quality: shadows off, N shadow-map draws skipped`).
- Persistence: Shadows off, Temporal AA off and "Cinematic picture fills the window" on were
  saved; Temporal AA was changed with the menu open and the window closed (WM_CLOSE) without
  closing the menu. After a restart the log read `shadows off, temporal off, ultrawide on` and
  F1 showed the same values.
- Sharpening changed in F1 is not saved for the next launch; `Save()` in
  `gpu/shim/ps4_settings.cpp` never wrote it (it is a launcher setting). Existing behaviour.

## Not done

- The airship's black flicker (reported) is a separate visual defect and was not investigated;
  it is not linked to the shadow-flicker investigation.
- Cooperative features were not tested (none in this path).

## Next evidence to collect

A crash log from a build with this report, at the bridge or the hospital: the requested size in
the stack words decides between exhaustion and corruption. The reporter answered that the
original attachments are the bridge crash, so the fault analysed above (0x95e2fa, 9 minutes in)
is the bridge crash, right after the rocket launcher. No log of the hospital crash exists.
