# GD-AI

Experimental Geode mod for Geometry Dash 2.2091 targeting Windows x64 and Android arm64.

## Features

- Offline adaptive spike-jump timing with no API key or network connection.
- Large in-game `GD-AI: ON/OFF` control.
- Learns separately for each Geometry Dash level ID.
- Saves level ID, trigger distance, successful jumps, and failed jumps in a JSON object stored through Geode's mod save data.
- Remembers the global ON/OFF setting between launches.

## Current limits

This is still a basic spike-only prototype, not a universal AI solver. It does not yet understand every obstacle, game mode, speed change, portal, moving hazard, or custom mechanic.

The previous version's Windows and Android64 CI builds passed. This new UI and per-level save update needs its own CI build and real in-game testing before it can be called verified. The MIT license remains intentionally omitted until successful compilation and Android device testing are confirmed.
