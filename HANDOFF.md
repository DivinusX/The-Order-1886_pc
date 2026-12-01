# Handoff

## Permanent invariant: the F1 in-game menu

The F1 menu (`gpu/shim/ps4_overlay.cpp`, launcher switch `in_game_menu` /
`ORDER1886_SETTINGS_MENU`) is a protected feature. It was broken once by unrelated work and had
to be restored. No change may remove it, disable its activation (F1, Insert, R3+L2), drop any of
its settings, break its keyboard/controller routing or its persistence (`runtime-menu.ini`,
launcher import), or leave it out of a Windows or Linux package. A change that touches the
overlay, input routing, settings files or packaging must check: F1 opens and closes, repeatedly,
in gameplay; live settings apply; settings survive a restart, including closing with the menu
open; gameplay input resumes after closing.

## Issue #83: crash after 9 minutes, exit 3 (branch `fix/issue-83-crash`)

Status: allocator identified, crash not reproduced, no fix. The main thread faults writing to null
at guest 0x95e2fa: the game's "Physics Heap" (Elephant memory manager, 350 MB committed at boot,
identified by reading the live process) returned null while a physics pair map grew its
0x1D0-byte record array. The runtime is not on that path, and the resolution recipe does not
touch that heap. The reporter's hospital lycan (IV "Left Behind") and bridge (VIII) were played
at their settings with FSR 1 and with DLSS: no fault; the maps peaked under 8% of capacity.
Change: the Windows fault report now prints r8..r15 and 32 stack words, so the next crash log
shows the requested size (exhaustion vs corruption). F1 checked: open/close, live settings,
persistence across a restart including closing with the menu open.
The analysed log is the bridge crash (the reporter confirmed). Next: a crash log from a build
with this report. The airship flicker
is a separate defect, not investigated. Evidence: `docs/verification/ISSUE_83_CRASH.md`.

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
