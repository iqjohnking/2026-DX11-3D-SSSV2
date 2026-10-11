# Headless checks

Run these commands from the V2 project directory with Visual Studio 2026 installed:

- `tests\RunMovementCameraChecks.cmd`: CPU fall/jump/landing, finite ground, steps/walls/ceilings, cylinder and rotated ramps, stage-only queries, camera orbit/reset/occlusion, removed targets and F1 edges.
- `tests\RunGameplayMovementChecks.cmd`: build Debug/x64 first; load the actual Lucian and GameScene with WARP, then verify movement speeds, animations, collider synchronization and F1 control isolation.
- `tests\RunIniFileChecks.cmd`: typed INI reads, defaults, invalid numbers, long values, relative/Unicode paths and ASCII/UTF-16LE text. Fixtures stay in ignored build directories.
- `tests\RunInputActionsChecks.cmd`: gameplay/default bindings, alternate button aggregation, jump/chord/hold signals, RT threshold and focus baseline, reserved inputs, analog movement and actual FreeCameraController behavior; no connected hardware needed.
- `tests\RunAnimationClipChecks.cmd`: missing rotation-key fallback, bone capacity and const resource interfaces.
- `tests\RunAnimatorTransitionChecks.cmd`: CPU blend interpolation, interruption continuity, looping, completion and independent playback.
- `tests\RunLucianAnimationControllerChecks.cmd`: build Debug/x64 first, then test the actual 16 animation states and resource caches with a headless WARP device. The runner links the current project objects and writes its executable beside the built game's assets.

These checks do not launch the game window. Executables and temporary object files stay in ignored build/output directories.
