# Godot desktop reference project

A small Godot 3.5.3 project used as the desktop reference for the Xbox 360 port.
It runs on normal desktop Godot; it does not prove console rendering.

## Scenes

- `scenes/Basic3D.tscn` — the hardware performance scene: a rotating cube and
  sphere with flat unshaded materials, a `WorldEnvironment` and a perspective
  camera. It deliberately contains no directional lights or visible CanvasItems,
  so the current opaque/untextured Xenos path can accept the complete frame
  without CPU vertex-lighting work. Frame timing is printed once per second
  instead of using an on-screen Label.
- `scenes/Main.tscn` — a `Control` page that counts `ui_accept` and
  `ui_cancel` presses.
- `scenes/Showcase.tscn` — a self-test scene for 2D canvas items, 3D meshes,
  2D/3D CPU particles, input actions, a runtime-built audio tone and the frame
  clock. It prints one `SHOWCASE PASS` or `SHOWCASE FAIL` line per check and
  exits with a non-zero code on failure. Its CanvasItems and CPU particles
  intentionally exercise the software fallback; it is not the GPU performance
  benchmark scene.

## Run the showcase self-test

Use a Godot 3.5.3 build (the official headless build is enough) and export
templates installed under `~/.local/share/godot/templates/3.5.3.stable/`:

```sh
GODOT_BIN=/path/to/Godot_v3.5.3-stable_linux_headless.64 \
  bash scripts/run_demo_showcase.sh
```

The script imports the project, runs `Showcase.tscn`, exports
`build/showcase.pck` and runs the same scene from the pack.

The headless rendering server draws no pixels, so the scene checks confirm that
scene setup, nodes, particles, input, audio playback and the frame clock work.
They do not confirm the 2D/3D image output; use a full desktop Godot build or
the Xbox 360 runtime for visual checks.

## Hardware performance scene

The default main scene is `Basic3D.tscn`. Its visible scene content is limited
to opaque, untextured 3D meshes with unshaded materials and a supported
clear/background. It has no directional light, so the renderer skips CPU
per-vertex lighting and normal/tangent preparation as well as avoiding the
CanvasItem rejection that previously forced the entire frame through the
1280x720 software renderer. Performance is logged as
`XBOX360 PERF: fps=... avg_frame_ms=... worst_frame_ms=...`.

Press Y on any connected controller (or F1 on a keyboard) to switch scenes. The hardware
scene uses a non-rendering `Node` for this input path; the desktop/demo scenes
retain the on-screen button. The Xbox OS maps `INPUT_GAMEPAD_Y` to
`JOY_XBOX_Y` (Godot button index 3). The switch handler consumes the
`InputEventJoypadButton` press directly.

This is still an experimental renderer path. A successful PowerPC build or a
host-side source test does not establish a console frame rate. Verify the
logged frame times and visible output on a physical Xbox 360 after exporting
the updated PCK/XEX.

## Console notes

One earlier retail-console run of the exported title started `Basic3D.tscn`,
stayed black for more than 15 seconds, then drew a blue cube and an orange
sphere at about 0.5 FPS. A later user-reported XEX run reached about 2 FPS
(130–150 ms between frames) and Y did not switch scenes. The new CanvasItem-free
scene and triple-buffered Xenos submission are intended to address those
reported problems; no post-change console measurement is available yet.

Godot 3.5 spells a release export `--export <preset> <path>`. `--export-release`
is a Godot 4 flag: 3.5 ignores it and runs the project, which looks like a hang.
