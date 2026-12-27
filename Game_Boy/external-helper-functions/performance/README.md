# Speed measurements

Local CSV captures live in `runs/` and are excluded from Git. See [Phase 14](../../docs/Development.md#fast-forward-measurements) for the measured results.

Divide the change in CPU cycles by the elapsed seconds to obtain cycles per second. Divide that rate by 4,194,304 for the speed multiplier or by 70,224 for emulated FPS. Use an uninterrupted interval at one speed. Exclude pauses, game loading and speed changes. Compare runs using the same game, scene and build configuration.

A monitor can present fewer frames than the emulator processes. Use the cycle count to check timing and the display to judge smoothness.
