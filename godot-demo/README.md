# Godot desktop reference project

A small Godot 3.5.3 project used as the desktop reference for the Xbox 360 port.
It runs on normal desktop Godot; it does not prove console rendering.

## Scenes

- `scenes/Basic3D.tscn` — rotating cube and sphere with a directional light,
  a `WorldEnvironment` and a perspective camera.
- `scenes/Main.tscn` — a `Control` page that counts `ui_accept` and
  `ui_cancel` presses.
- `scenes/Showcase.tscn` — a self-test scene for 2D canvas items, 3D meshes,
  2D/3D CPU particles, input actions, a runtime-built audio tone and the frame
  clock. It prints one `SHOWCASE PASS` or `SHOWCASE FAIL` line per check and
  exits with a non-zero code on failure.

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

## Frame counter

`Basic3D.tscn` (the default main scene) and `Showcase.tscn` show `FPS`, frame
time and worst frame time in the top-left corner. A console run can read the
real frame cost from the screen, without a debugger or a log stream.

## Console notes

One retail-console run of the exported title has happened. It started
`Basic3D.tscn`, stayed black for more than 15 seconds, then drew a blue cube and
an orange sphere at about 0.5 FPS. The Godot loading screen never appeared, and
no particles or sound came from that scene. Treat desktop output as reference
only; the console frame rate is still open work.

The headless editor used in this environment hangs on `--export-release` for a
Linux binary. The PCK export above works; a full binary export needs a desktop
editor session.
