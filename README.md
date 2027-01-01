# GD-AI

Offline Geometry Dash AI mod targeting Geometry Dash 2.2091 on Windows x64 and Android arm64.

## v1.5.0 systems

- Detects cube, ship, ball, UFO, wave, robot, spider and swing
- Tracks live mode and speed changes after portals
- Detects standard orb object IDs and attempts a short jump input while the player overlaps an orb
- Tracks dual mode and handles orb proximity for player 1 and player 2
- Detects Platformer Mode and adjusts the vertical hazard scan window
- Retains the in-game and pause-menu ON/OFF controls
- Retains per-level offline adaptation for the spike trigger

## Important limitations

This is a broader gameplay controller, **not a finished universal solver**. Portal transitions are performed by Geometry Dash itself and the mod reacts to the resulting player state; it does not yet plan routes through arbitrary portal sequences. Orb activation is proximity-based and needs level testing. Dual mode currently shares the basic spike action and has separate orb proximity handling, but does not yet independently solve both player trajectories. Platformer support is limited to mode awareness and nearby spike scanning; it does not yet navigate arbitrary platformer maps, ladders, keys, checkpoints or exits.

A true general solver still needs a validated physics predictor, collision-aware route planning, moving-object handling and broad in-game testing. Android device testing is still required before claiming full support. MIT license remains intentionally omitted until the project is verified on an Android device.
