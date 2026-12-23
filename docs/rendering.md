# Rendering

The document is the authority and knows nothing about pixels. `canvas-render` (Rust) decides what to keep, prepare and repaint. The Qt shell owns textures and paints. Plugins never see a cache, a texture or a tile.

## One frame on the GPU

`apps/qt/hybrid_scene.cpp` builds the scene; each step is one method of `HybridFrame`.

1. **Camera** (`canvas-render/src/camera.rs`). While the camera moves, finished content stays painted for one *frozen* camera and the GPU moves the pixels. The camera is refrozen when the content would look soft (zoom beyond 0.6–1.6×), when it would cover too many tiles, when drawing starts and when movement ends. If only the camera changed and the view is at least half a tile inside prepared content, the frame just moves finished nodes: no scene query, no tile plan, no cache lookup.
2. **Candidates** (`bounds.rs`). A bounds hierarchy finds the objects near the view, in paint order. Objects with unknown bounds are always included.
3. **Runs.** Consecutive ordinary objects form a run, cut wherever graphite, highlights or live content must lie in between. Finished runs become 256 px tiles; small ones and live ones become one image.
4. **Tiles** (`tiles.rs`). A tile is identified by scale, rotation, sub-pixel phase and the exact ordered content. A whole-pixel pan therefore keeps every tile. After an edit, `camera::patch` finds the part of a tile that differs and only that part is painted again.
5. **Neighbors.** One tile beyond every edge is prepared, visible tiles first and then in the direction of travel, within a small time budget (`schedule.rs`). Never while drawing.

Highlights that touch blend as one area; the others are painted separately (`camera::touching`, `coverage_fills.h`). Graphite is accumulated on the GPU, see `contact_accumulation.h` and `textured_mesh_item.h`.

## Without a GPU

`canvas_painting.cpp` paints the page in order with the functions of `prepared_scene.h`, which page export and previews use as well. The finished page is kept as one image until it or the camera changes. There are no further shortcuts: this path must be correct, not fast. It also is the reference that tests compare GPU frames with.

## Rules

- Every change other than a camera movement goes through `CanvasItem::update()`, which marks the scene as changed.
- Required content is never dropped for a time budget. When tiles cannot be made, a complete image is painted.
- Identities are exact. Anything that changes a pixel is part of the identity or gets a new generation number.
- Unknown bounds mean "could be anywhere": always visible, repaint everything.
- An optimization needs a comparison with the direct result, and either a deterministic work count or a measured benefit.

A plugin helps by describing its content, not by asking for an optimization: conservative bounds (`ObjectType::paint_bounds`) and analytic strokes (`ObjectType::contact_segments`). Add such a description only together with shared code that uses it and a fallback for objects without it.
