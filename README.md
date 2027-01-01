# GD-AI

Offline Geometry Dash AI mod targeting Geometry Dash 2.2091 on Windows x64 and Android arm64.

## Current input controller

- Variable-duration jump presses with explicit release handling
- Hold duration adapts conservatively to measured horizontal speed
- ON/OFF controls in gameplay and the pause menu
- Per-level JSON learning for the current spike-jump heuristic
- No API key or network connection required

## Important status

This is an incremental controller update, **not a universal solver yet**. The current perception logic still detects a narrow class of spike objects and does not reliably understand every game mode, portal, speed change, moving hazard, slope, or custom mechanic. Human-like hold timing is only an input-control improvement; it does not make the AI understand every level.

A genuine general solver still needs mode-aware state estimation, broader object classification, collision/physics prediction, and a tested action planner. Builds and Android in-game behavior must be verified before claiming full support. The MIT license remains omitted until Android device testing passes.
