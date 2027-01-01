# GD-AI

Offline Geometry Dash AI mod targeting Geometry Dash 2.2091 on Windows x64 and Android arm64.

## Mode-aware controller foundation

- Detects cube, ship, ball, UFO, wave, robot, spider and swing modes
- Uses a separate input-hold profile for each detected mode
- Keeps explicit press and release handling
- Retains the in-game and pause-menu ON/OFF controls
- Retains per-level JSON adaptation for the current spike-trigger heuristic
- No API key or network connection required

## Current limitations

This is **not yet a complete universal level solver**. Per-mode detection and input timing are now in place, but obstacle perception and planning are still limited to the existing spike heuristic. It does not yet reliably solve slopes, orbs, pads, portals, moving hazards, dual-player coordination, platformer routes or arbitrary custom mechanics. Ship, wave and swing need continuous trajectory prediction rather than a jump-at-spike rule.

The next major milestone is a mode-specific state estimator and short-horizon physics/action planner. Builds must pass and Android gameplay must be tested before claiming full support. The MIT license remains intentionally omitted until Android device testing passes.
