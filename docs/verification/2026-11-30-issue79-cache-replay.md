# Issue #79: shader recompilation every session (cache replay refusals)

Issue: DivinusX/a-port-of-the-order-1886-thats-actually-alive#79 (RX 6600, Ryzen 7 5700G,
Windows 10). Base: `fix/issue-67` at 86e2f88 (v0.2.57 engine source; the v0.2.58-v0.2.61 engine
sources were not available in this checkout). Branch: `fix/issue-79-cache-replay`.

## Root cause

The cache is persisted correctly, but most of it is refused when a new process replays it.

`LoadShaderMeta` refuses every stage whose extended-userdata (SRT) flattening failed
(`srt_offset_fallback`, added in 87c69aa for v0.2.26). Those stages and every pipeline that uses
them are translated (GCN to SPIR-V) and built again on the draw that needs them, in every
session, however long the store has held them. Returning to the menu and reloading helps only
because the process still holds them in memory.

Ruled out from code and real stores:

- The cache directory: it is package-local, the launcher's namespace
  (`native-ps4-v1-<sha256 of the runtime>`) is a content hash. Computed in two separate processes
  it gave the same name as the folder that 20 sessions on Nov 25 wrote to.
- Archive corruption: `IsPipelineCacheArchived()` is hard-coded off; blobs are written beside the
  target and renamed into place. No `.tmp` leftovers in any store.
- Profile/driver invalidation: no "isn't compatible" or "cleared" line in any session log.
- Version mismatches: every meta in both stores is `ShaderMetaVersion 11 / ShaderBinaryVersion 17`.
- Missing blobs: every key's stage metas are present.
- Motion-vector vertex shaders: no key in either store has `motion_vectors` set (they are refused
  too, by design: they embed session-local addresses; FSR/DLSS temporal sessions would add them).

## Evidence before the change (real stores on this machine, same build per store)

The v0.2.56 package (`native-ps4-v1-07758239…`), sessions on 2026-11-25, NVIDIA RTX 5050 Laptop:

| session | replayed | skipped |
|---|---|---|
| 15:06 boot | 97 / 113 | 16 |
| 16:09 boot | 239 / 388 | 149 |
| issue67 15:12 | 433 / 1068 | 635 |
| issue67 18:03 | 543 / 1569 | 1026 |

Skips were silent (no reason logged). Offline classification of that store: 588 guest shaders
logged `SRT offset failure`; 620 of 1332 metas embed one of them; 1031 of 1569 keys reference
such a meta, against 1026 skipped at the last start.

## Runtime A/B on one executable (this branch)

Runtime SHA256 f5c706085fdb697a…, NVIDIA RTX 5050 Laptop, driver 621.40, Windows 11. Chapter II
"Evidence" from chapter select (Council cutscene), 30 FPS, windowed, launcher-default warm-up
(synchronous, pipeline binaries off). Probe: `tools/order1886_graphics_probe.py`, scene driver,
260 s per run, isolated state with a copy of the savedata. B and C start from a copy of A's cache;
nothing was rebuilt between runs.

| run | cache | `ORDER1886_REPLAY_SRT_FALLBACK` | warm-up | refusals | translations | SRT-fallback shaders translated | frames >100 ms | >250 ms | max | median / p95 / p99 |
|---|---|---|---|---|---|---|---|---|---|---|
| A | cold | 0 | — | — | 592 | 238 | 12 | 3 | 1169 ms | 33.3 / 33.9 / 34.3 ms |
| B | A's | 0 (default) | 308 / 566, 6.81 s | SRT fallback 258 | 299 | 220 | 7 | 1 | 469 ms | 33.3 / 33.9 / 34.2 ms |
| C | A's | 1 | 566 / 566, 8.39 s | none | 16 | 6 | 3 | 0 | 208 ms | 33.3 / 33.9 / 34.2 ms |

"Translations" counts `TranslateProgram` (one per guest shader translation) in `native.log`.
Frame times are host-present intervals outside loading screens (`frame-trace.csv`).

- B shows the defect in a single warm launch: 45% of the pipelines A wrote do not replay and 220
  shaders are translated again.
- C replays the whole store: translations drop from 299 to 16 (the 6 fallback shaders it still
  translated were never in A's cache), long frames from 7 to 3, and no frame reaches 250 ms. The
  boot warm-up builds those pipelines instead (+1.6 s behind the loading screen).
- No `STOP:`, host fault, driver-rejected pipeline or permutation conflict in C.
- Screenshots at the same wall time (`runB-t50.png` / `runC-t50.png`, t80) show the same shading
  and the same subtitle line. Visual parity in this cutscene only.

## Prompt glyphs with replay on (the v0.2.26 concern)

Same runtime, Prologue > "Desperate Measures" from chapter select (the scene loops on a failed
QTE, so its prompts repeat). pA: cold cache; pB2: A's cache, replay off; pC: A's cache, replay
on. Shots every 8 s.

| run | warm-up | refusals | translations | SRT-fallback shaders translated | frames >100 ms | max |
|---|---|---|---|---|---|---|
| pA | — | — | 421 | 110 | 10 | 534 ms |
| pB2 | 214 / 346 | SRT fallback 132 | 201 | 122 | 6 | 236 ms |
| pC | 346 / 346 | none | **0** | 0 | 4 | 226 ms |

pB2 got past the QTE into scenes outside A's cache, so its translation count includes new
content; pC stayed in the cached loop.

- The in-world QTE prompt (cross button disc on the hand) and the "Turning Point" tutorial panel
  (R stick, square) render with their button symbols in pC, the same as in the cold run
  (`docs/images/issue79/glyph-qte-compare.png`, `glyph-panel-compare.png`; the outer ring in one
  pC crop is the QTE timer at another moment). pC translated nothing, so every pipeline it drew,
  the prompts' included, came from the store.
- A pass census (run pD2: replay on, census shader list raised from 8 to 256 in a local,
  uncommitted build) shows replayed SRT-fallback shaders on screen in this scene: 18-30 per
  frame in 5 of 30 captured frames. No frame showed corruption.
- Not proven: that the prompt glyph's own shader is an SRT-fallback variant in this build (the
  v0.2.26 commit says it was then). The census frames could not be aligned with the frames that
  show the prompt (shots follow each capture by about 0.3 s).
- The newspaper prompt named in 5379433 was not reached.

![QTE prompt](../images/issue79/glyph-qte-compare.png)
![Tutorial panel](../images/issue79/glyph-panel-compare.png)

## Not verified

- AMD / RDNA 2 (the reporter's RX 6600), Windows 10, a Windows reboot between sessions: not
  tested. Every session here is a full process start; no OS restart was done.
- Cutscene A/V: subtitles at t50/t80 matched between the cold run (5.1 s of frames over 50 ms)
  and the warm runs, so no accumulating drift was visible at subtitle granularity at 30 FPS on
  this machine. No audio was captured; the 60 FPS and menu-reload comparisons were not run. No
  timing change was made.
- GPU utilisation: about 23% at 30 FPS on this GPU; not representative of the RX 6600.

## Change

- `vk_replay_policy.h` (new): the stage replay policy and thread-safe refusal counters.
- `vk_pipeline_serialization.cpp`: every refusal in `LoadShaderMeta`, the meta/SPIR-V lookups
  and the background reader is counted; both warm-up summaries print
  `Pipeline warm-up refusals: <reasons> (SRT fallback replay on|off)`.
  `ORDER1886_REPLAY_SRT_FALLBACK=1` replays SRT-fallback variants; motion-vector vertex shaders
  are never replayed.
- `order1886.py`: the switch is in `DIAGNOSTIC_ENVIRONMENT`, so a player can set it in the
  Windows environment and the launcher passes it through.
- Tests: `tests/test_replay_policy.cpp` (native, in `build.sh --test`), and the passthrough in
  `tests/test_order1886.py`.

## Tests

- `bash build.sh --test`: build passed, 60 native checks passed (including replay-policy).
- `python -m unittest discover -s tests` (Windows Python 3.12): 644 run, 640 pass, 8 skipped,
  1 failure + 3 errors. The same four fail identically without this change: glyph-mod keyboard
  labels (`'Q' != 'Y'`), and three that need `cryptography` or a fixture missing on this machine.

## For the reporter (RX 6600)

With the diagnostic build, play the same area twice (close the game fully in between), first
with the default, then with `ORDER1886_REPLAY_SRT_FALLBACK=1` set in the Windows user
environment before starting the launcher. Send the newest log from `user/order1886/logs` for
each, and say whether world interaction prompts show their button symbol. The
`Pipeline warm-up refusals:` line shows how many stages were refused and why.
