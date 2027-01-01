# GD-AI

Experimental Geode mod for Geometry Dash 2.2091 targeting Windows x64 and Android arm64.

## Offline learning

- No API key, account, internet connection, or cloud model is required.
- Learns a small spike-jump timing adjustment from successful clears and deaths.
- Saves the learned timing and sample counts locally through Geode saved data.
- Learning is limited to the current basic spike-detection prototype.

## Current limits

This is not a general-purpose AI solver. It currently detects standard spike objects and adapts one jump-distance value. It does not yet understand every obstacle, game mode, speed change, portal, moving hazard, or custom mechanic.

The build must still pass CI and be tested in Geometry Dash on a real Android device before this project is described as fully verified. The MIT license remains intentionally omitted until those checks pass.
