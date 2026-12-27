# Mesh LOD decision

Status: decided. Automatic mesh LOD stays unsupported in this port.

## Decision

The Xbox 360 CPU rasterizer draws every visible mesh surface at full detail. It
does not pick a lower-detail surface for a distant mesh. The distance selector
helper `xbox360_select_lod_level` stays in `rendering_features.h` as a tested
building block, but no scene code calls it and no draw changes because of it.

## Why

- Godot 3.5.3 gives this rasterizer one array per mesh surface. It has no
  per-surface LOD chain, and a `MeshInstance` has no LOD threshold or
  visibility range at this API boundary.
- The port does not fake LOD by dropping surfaces or whole meshes at a
  distance. That hides geometry the scene still asks to draw, and a player sees
  a mesh pop out of the world.
- A CPU distance selector with no LOD data to select from would only add a
  branch to the hot path. It would change no pixel.

## What to do instead

- Control detail in the scene: use fewer and cheaper materials, smaller meshes
  and shorter draw distances where the design allows it.
- If a future engine pin exposes per-surface LOD arrays or visibility ranges,
  the selector is ready. Its contract is pinned by host tests.

## Evidence

- `tests/test_rendering_features.cpp` checks the selector thresholds, bias,
  negative distance and null inputs.
- `docs/ROADMAP.md` and `docs/IMPLEMENTATION_CHECKLIST.md` carry the same
  decision, so the status docs do not claim LOD selection is done.
- No target build, console run or pixel comparison backs this decision. It is a
  boundary decision about missing engine data, not a rendering result.
