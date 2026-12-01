# Handoff

## Issue #79: shader recompilation every session (branch `fix/issue-79-cache-replay`)

Status: diagnostics and an opt-in fix implemented, build- and runtime-verified on NVIDIA
(RTX 5050 Laptop, Windows 11). Pending: the newspaper prompt and the
reporter's AMD RX 6600.

- Root cause: the cache is saved correctly, but `LoadShaderMeta` refuses stages whose SRT
  flattening failed (`srt_offset_fallback`, v0.2.26). 45-65% of real stores never replay, so
  those shaders are translated and their pipelines built again in every session.
- Every refusal now has a counted reason in `Pipeline warm-up refusals: …`.
- `ORDER1886_REPLAY_SRT_FALLBACK=1` (passed through by the launcher) replays them. Measured on
  one executable and one cache: translations 299 -> 16, frames >100 ms 7 -> 3, max 469 -> 208 ms.
- Prompt glyphs with replay on: the Prologue QTE prompt and the Turning Point tutorial panel
  render correctly with the whole store replayed (0 translations); replayed SRT-fallback shaders
  draw on screen in that scene. Not proven that the glyph's own shader is a fallback variant, and
  the newspaper prompt (5379433) was not reached.
- Default still off. Making it default-on is the owner's call on this evidence; a newspaper
  prompt check and the reporter's RX 6600 logs would close the remaining gaps.
- Cutscene A/V drift was not reproduced at subtitle granularity at 30 FPS; no timing change.

Evidence: `docs/verification/2026-11-30-issue79-cache-replay.md`.
