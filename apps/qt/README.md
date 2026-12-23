# Qt frontend migration

The Qt Quick application is the single desktop and Android frontend. It
consumes the shared Rust application ABI and does not implement tools or
semantic object types; both platforms use the same QML implementation and
shared `Phenix.Ui` visual components.
Qt Quick Controls use the Material style on desktop and Android, following the
system light/dark appearance. The document canvas retains its own paper color.

## Appearance and swatches

The default app appearance follows the host: Catppuccin Latte for light
mode and Mocha for dark mode. The paper uses Base, the sidebar uses Mantle,
and its icon rail uses Crust. A divider separates the sidebar from the
page, including custom paper. Windows and Android use Qt’s native system
color-scheme hints. Linux prefers the FreeDesktop Settings portal, including
live changes, and falls back to Qt when the portal has no preference or is
unavailable. If neither source knows the preference, Canvas defaults to Mocha.

The default swatch set shows all 26 Catppuccin colors for that system
flavor. Use the dropdown in the Color row or the compact Color menu to
switch the displayed collection without changing the brush color. Select
**System** again to follow the device. The radial Quick Settings view
shows the whole palette in its outer ring, without an inner Color wedge.
Choosing a setting with several options temporarily replaces the palette;
choosing a value or dragging back to the center restores it. The **Palette**
wedge opens the same Color menu to switch collections. Tap the centered
live brush preview to open Tools, or the center in Tools to go back to
Quick Settings. A drag from or through the hub stays in the current view.
New notebooks and pages start with the appearance palette’s paper color.
Untouched writing brushes use the palette’s pencil color when it is readable
on that page. Existing paper and strokes do not recolor; explicit brush
colors stay selected until **Colors → Use palette default**. Highlighter
defaults are independent.

In **Manage swatches**, a custom palette can optionally define both UI
variants, with separate Paper and Pencil colors if desired. It remains
swatches-only until selected under **App Settings → Appearance**.
Document-linked palettes never opt the app in.

## Desktop

With Qt 6.8+, CMake, a Rust toolchain, and the repository dependencies available:

    cmake -S apps/qt -B build/qt -DCMAKE_BUILD_TYPE=Release
    cmake --build build/qt
    ctest --test-dir build/qt --output-on-failure
    ./build/qt/phenix-canvas

On the existing x86_64 Linux Nix setup, `nix run .` launches the desktop
application and `nix build .#qt` builds the package. For verification commands
use `nix build .#qt-verification`. The Qt smoke test loads the QML shell, creates a temporary
document, previews and commits a pressure stroke, undoes/redoes, and reopens it.
The test also paints the committed ink and a synthetic primitive scene into
images, checking fill winding, transforms, opacity, point batches and ribbons.
The `qt-render-checks` CI artifact includes the PNGs (and a Material shell
capture when available), individual logs and a result table, even on failure. These are renderer contract tests, not proof of
pixel-identical Android output or device performance.

## Android

The Qt Android job installs Qt 6.10.3 with the pinned Nix Android SDK, NDK r27c,
JDK and Rust toolchain, then builds arm64-v8a and x86_64 APKs from this same
`apps/qt` implementation. The emulator smoke job launches the application,
checks that it persists a valid notebook and captures a screenshot. The APK
uses package ID `dev.phenix.canvas`; the private review override can still use
a separate package ID for side-by-side installation.

To build locally with matching Qt host and Android kits, use
`nix develop .#qt-android --command bash nix/build-qt-android.sh arm64-v8a`
(with `QT_HOST_PATH` and `QT_ANDROID_PATH` set), or the explicit flake output:

    nix run .#apk -- arm64-v8a

The script stages the signed APK only after every bundled native library passes
the 16 KiB ELF check and `zipalign` verifies the package. Distribution requires
Qt license compliance and a persistent release signing key.

## Everyday notebook workflows

**Notebook** lists the pages: tap to open, drag to move, tap the handle to
select several, **…** for one page and **+** for a new one. Narrow, it holds the
settings of the open page. A single notebook can mix infinite canvases
and bounded paper. Paper patterns, viewport and authored marks are page-local.
With page swipes enabled, a deliberate three-finger swipe left goes to the next
page and right goes to the previous one. At the last page, a left swipe opens
Add page without inserting anything until you confirm. See
[notebook storage](../../docs/notebook-storage.md).

**Notebook → Import PDF** accepts all pages, one page, or a range. Import at
source paper sizes or arrange selected sheets together on an infinite page.
**Import image** places an editable reference on the current page. See
[import](../../docs/import.md) for choices and format limits.

**Notebook → Share / Export** exports a page or drawn region as PNG or JPEG.
PDF can also export selected pages or the whole notebook. Bounded pages keep
their physical dimensions; infinite pages fit onto A4. Exported PDF pages are
raster output, not editable notebook interchange. See
[export](../../docs/share-export.md) and [notebook storage](../../docs/notebook-storage.md).

## Remaining device and rollout gates

- Measure stylus pressure, palm rejection, long strokes and erasing, dense
  graphite pan/zoom, and live setting previews on physical Android tablets.
  The Qt path has both software and hardware acceleration behind one
  semantic renderer; desktop path parity does not verify a mobile GPU.
- Verify Android file-provider selection, import, export/Share, system appearance,
  sidebar controls and page gestures with large fonts and TalkBack.
- Verify safe in-place updates with one retained private review signing key
  and a notebook migration/recovery check before replacing older installations.
- Keep new tools in the ordinary plugin composition rather than QML branches.

## Rust bridge direction

Qt Bridge for Rust (Technology Preview) provides idiomatic Rust/QML state bindings.
It requires Qt 6.10+ and does not currently list Android among supported targets.
Keep the common Rust controller independent of Qt and the working mobile ABI;
consider the official bridge once it has Android support. Low-level canvas
rendering/input may still need CXX-Qt or a native Qt integration.

## Input architecture

`canvas-input` is a device- and UI-independent Rust library. Qt normalizes
keyboard, mouse, pen and touch events in `input_adapter.h`, then sends the
complete signal set to the same router. Device scope and chords are data;
priority and specificity determine precedence. A gesture latches its resolved
tool on press, so changing modifiers cannot switch a stroke mid-flight.
Key actions are edge-triggered and suppressed while a gesture is active, except
explicit interrupt actions. Focus loss clears signals. The default profile is
ordinary configuration from canvas-standard and can be edited in Input settings.

Defaults: Space + mouse/pen drag pans, middle mouse pans, Z + drag zooms,
P/E/V/L select pen/eraser/selection/lasso, Ctrl/Meta+Z undoes, Ctrl/Meta+Y
or Shift+Z redoes, Ctrl/Meta+S saves, A/C/X/V/D with Ctrl/Meta select all,
copy, cut, paste or duplicate. Delete removes selected objects. Enter confirms
and Escape cancels or clears selection. With select/lasso active, Shift adds,
Ctrl/Meta toggles and Alt subtracts by click or drag. Tool scopes keep these
modifiers free for other tools. Clipboard commands currently use the document
editor clipboard, not the operating-system clipboard. Pen barrel and
inverted pen bindings override keyboard holds. Touch remains navigation by
default with opt-in finger drawing. The Qt app uses the new common Rust router
for desktop and Android.

### Input scenarios

The Rust application scenarios exercise normalized mouse, pressure/tilt pen,
keyboard selection/clipboard/history and mixed touch/device input through the
real default profile and plugin editor. Qt CTest scenarios additionally drive
mouse, keyboard, tablet and wheel event handlers and normalized touch frames,
verify gesture latching/cancellation,
and save one PNG per scenario in the render-checks artifact. These are synthetic
native-event tests, not physical-device certification. Android emulator startup
and notebook persistence remain separate. Touch scenarios cover optional finger
ink, second-contact cancellation, pinch and pen precedence. Precise trackpad
scroll pans and Ctrl + precise scroll zooms; regular wheel zoom remains.
Native trackpad pinch/rotation and platform touch delivery still need coverage.

The shell now has its own required CTest gate. Canvas and input tests
construct the real QQuickPaintedItem without loading QML, so shell startup
cannot conceal device-specific failures. Native trackpad pan/zoom is routed
through viewport navigation. Trackpad rotation still needs platform checks. Android emulator scenarios use
accessibility bounds to verify that default touch does not ink, opt-in touch
commits one stroke, and the stroke survives restart.

Run the installed executable checks with `nix build .#checks.x86_64-linux.qt` or
`bash nix/test-qt.sh result/bin/phenix-canvas qt-results` after `nix build .#qt-verification`.
The package build and test gate are separate so a failed scenario cannot hide
all the other evidence. The flake check remains strict. CTest and the installed
app read `apps/qt/executable-checks.tsv` for their shared executable scenarios.
CTest also runs separate component tests; the installed gate keeps the
benchmark and its machine-specific results. Local screenshots are captured in
the build tree under `check-results/`, with fresh settings per test.

Pointer ownership also scopes mouse and tablet streams by device identity.
Contacts rejected during ink remain rejected until the contact sequence ends;
new touch sequences may navigate normally. Mixed scenarios verify these rules.

## Performance benchmarks

The installed app accepts `--benchmark` with `CANVAS_RENDER_ARTIFACT_DIR`.
CI records per-workload p50/p95/max CPU milliseconds and notebook/ribbon PNGs.
Where a faster and a direct way exist, both run in the same process and must
give the same pixels.
Real plugin ink is exercised at 100/1000/4000 committed strokes, with 32/256/1024
sample previews and 1080p cold/warm raster. These are CPU-stage measurements,
not end-to-end display latency or physical tablet FPS. No wall-time threshold
is enforced on shared CI runners yet; correctness gates remain mandatory.

Unchanged scene reloads retain existing Rust snapshots and avoid rebuilding
Qt live-ID sets and raster prefix membership. Empty render subsets bypass
the renderer. Commit-and-undo timings at constant notebook size expose
transaction/history costs separately from preview and raster work.

## Plugin scenario coverage

Each contributed tool declares its supported methods and normalized device
profiles through `Tool::scenario_methods`, and supplies executable cases via
`Tool::scenarios`. Missing or failing cells block the bundled scenario matrix. Construction adapters derive rows from existing
representations and capture grammar (endpoint drag, two taps, tap-then-drag,
point and tangent), including required confirmation. Shapes supply fixture
coordinates; reference constructions inherit the same fixtures through their
ordinary adapter. Brush authors supply fixtures for each supported gesture.
Keyboard is applicable to actions, not freehand geometry without a pointer;
trackpad click/drag is normalized pointer input, not a native pinch assertion.
The matrix measures normalized tool semantics, while Qt native event and
Android scenarios test delivery separately. Complex tools should override the
fallback gesture/action row with their real supported workflows. Run
`cargo run --locked -p canvas-standard --bin scenario-matrix` to generate TSV.
CI publishes a collapsible per-tool report and raw rows.

Selection cases exercise tap/rectangle/lasso, move, membership operations,
clipboard actions and delete; eraser cases distinguish tap, sweep and miss.
Construction assertions also compare committed payload, placement and method
against the plugin's fixture geometry. Table, layer and media tools declare
additional expected workflows even before fixtures exist. Cross-plugin setup
(e.g. seed ink before selection) is an explicit fixture dependency of the
standard composition; it is not a runtime dependency between tools.

Plugin-specific checks may assert semantic state through a function pointer;
file import fixtures are embedded and materialized in an isolated temporary
directory, then removed. Media scenarios test asset retention and placement,
not native PDF decoding. Confirmable construction methods additionally cover
cancel, back/recapture, and rotation where the draft advertises a rotation
frame. These rows expand coverage requirements rather than hiding them.

Finger ink is opt-in only for brush tools, not geometry, selection, eraser or
interactive controls. The normal touch fallback is one-finger pan; two-finger
navigation cancels unfinished ink. A mouse right-click and touch hold request
the same plugin-owned context actions. The finger-ink preference persists.

The Qt file picker routes declared file-input tools through native image and
PDF decoding, preserving original bytes and raster previews via the existing
plugin action. Qt PDF is required for this frontend (desktop Nix uses the Qt
WebEngine package providing QtPdf; Android kits request qtpdf). The media
scenario decodes actual PNG/PDF fixtures and verifies persisted objects.
Tools are found by the tags their plugins give them; row-panel reordering uses
plugin-provided command templates, with keyboard/touch-accessible arrows.

Pan, pinch, wheel and explicit zoom tools now share the same Rust viewport
anchor/scale invariant. The parity scenario compares actual retained render
geometry after drag and two-point capture across mouse, pen, trackpad and
touch, and checks selection/deletion through each adapter. Device-scoped
keyboard modifiers include trackpad and touch with a connected keyboard.

Pinch, native trackpad zoom and wheel zoom show nearby ratio rings around
the gesture center, together with the live percentage. All ring radii are
proportional to their zoom ratios; for example, the 100% guide has twice
the 50% radius. Only guides that fit in the indicator are labeled. With
rotation the same indicator carries the current horizon. **Settings → Snap to common
zoom levels** controls the soft stops, independently of quarter-turn
snapping. The gesture retains its raw zoom while a guide is held, so
continuing to pinch or scroll leaves the guide. The percentage in the
status strip resets to 100% without resetting the angle. Explicit Zoom
tool drags and programmatic views keep their existing exact behavior.


The quick strip reads the plugin's quick parameter metadata, with presets,
logarithmic slider mapping, percentages and exact numeric entry. Pending
row-panel text actions (such as calibration's known distance) are surfaced
without reopening tool settings. Coarse touch expands control targets and
provider handle visuals while preserving the same geometric coordinates;
mouse and pen retain normal precision. The Rust input profile now tests
connected-keyboard touch overrides and isolation of pen-only signals.

## Automated performance references

`cargo run --release --locked -p canvas-standard --bin scenario-bench`
replays every contributed scenario with one warmup and 15 measured fresh-editor
runs. Each row records tool, method, device, stage, operation tool, count,
p50/p95/max milliseconds. The workflow total includes assertions and final
render; stage rows isolate preview, commit, action, file import, confirm and
render/overlay. CI retains TSV, logs, summary and runner fingerprint for 90
days. Missing or failing bundled scenarios are errors. Shared-runner timing thresholds are intentionally not hard gates.
The Qt suite includes same-process culled/unculled exact pixel comparisons and
mixed notebooks with six brushes, geometry, guides and tables, plus selection,
erase, pan and preview paint timings. Android uses its platform PDF decoder
because the Android Qt kit does not distribute QtPdf.

CI also downloads the newest complete performance artifact on the same branch
and reports matched-workload p95 changes. The runner model, architecture and
schema are recorded; heterogeneous runners are explicitly flagged. Timing
comparisons are advisory and unrelated failures do not erase benchmark data.

Brush previews may render typed transient data through the Brush contract.
The default still validates and renders the committed payload; the ink plugin
uses one typed builder and one renderer for both paths, avoiding JSON encoding
and two decodes per preview. A parity test covers all six brush presets with
mouse and pen dynamics. No unchanged preview packet is sent twice.

## Sources

| File | Responsibility |
| --- | --- |
| `canvas_item.h` | The canvas as QML sees it, and its state |
| `canvas_gesture.cpp`, `canvas_input_events.cpp` | Input and the gesture of the current tool |
| `canvas_navigation.cpp` | Pan, zoom and rotation with their snapping |
| `canvas_parameters.cpp` | Tool settings, previews and paper-dependent colors |
| `canvas_pages.cpp`, `canvas_notebook_io.cpp`, `canvas_saved_views.cpp` | Notebooks, pages and views |
| `canvas_scene_sync.cpp` | Changes arriving from the core |
| `hybrid_scene.cpp`, `canvas_painting.cpp` | The page with and without a GPU |
| `prepared_scene.h`, `coverage_fills.h`, `ribbon_raster.h` | Content as Qt can paint it |
| `Main.qml` | The window, its state and what connects the panels |
| `SidebarPresenter.qml`, `PinnedToolRail.qml`, `DockDrag.qml`, `SidebarEntries.js` | The areas of tools, dragging between them, and what is in them |
| `NotebookPanel.qml`, `PageBubble.qml` | Pages, and the settings of one page |
| `*Panel.qml` | One panel of the sidebar each |
| `verification/` | Checks that drive the finished app, one file per area |

How a frame is built: [docs/rendering.md](../../docs/rendering.md).

### Notebook and tools sidebar

On first use the hand in the drawing tip enables finger drawing. The
sidebar hand shows **Pan** or **Draw** while a brush is selected.
**Settings → Tips** reopens the gesture guide and the same switch.

Notebook, Tools and Colors at the top of the sidebar and the buttons at its
bottom are fixed. The area between them is yours: single tools and groups, in any
order. It starts with the group **Brushes** and the eraser. A tap selects the
tool, or the one last used in a group, and leaves a folded sidebar folded.
Holding also opens what is behind it: the settings of a tool, or the content of a
group. A group is such an area too, and can hold groups again; the arrow above it
leads back. While the sidebar is open it follows the tapped item, and a tap on
the item in use folds it.

Every tool has tags such as `brush`, `eraser`, `shape` or `guide`. **Tools**
finds tools by name and by tag; several tags narrow the result together. With one
tag chosen, all of its tools can be added as one group. That group follows the
tag, so tools that get it later are in it too, until something in it is moved,
added or removed: then it is a list of its own.

While **Tools** is open, drag items to arrange them: between two others to move
one, or onto the middle of another to make a group or add to it. Hold a group to
open it next to the sidebar and drag between both; drop something on its arrow to
take it out. **+** puts a tool into the open group, or into the sidebar. The
dragged item floats beside the sidebar and says what letting go does. When an
area is too long to show at once, a drag along it scrolls, and holding an item or
pulling it sideways lifts it. **List** shows everything as one list.

Tap the arrow on the sidebar edge to open the next
available layout. At full width, tap again to return to Quick. Drag the sidebar's
canvas-side divider to reveal or fold columns without changing tools.
The icon columns stay narrow; when settings have enough room, the same
column switches from the vertical Quick controls to the full settings.
A line and label preview the destination while the current panel stays
in place. Between layouts, flick outward to open one more; pause before
releasing to settle back to the lower fitting width. An inner divider folds its
column and any dependent columns. When a grip has focus, use Left or
Right to step between layouts.

The **Colors** rail button opens swatches for the active tool without
changing that tool. **Manage swatches…** opens the editor in the sidebar.

The **Notebook** button opens the page list; hold it to browse notebooks.
Select
**Layers** to reorder with a grip. Keyboard users can focus a grip and press
Up or Down. Holding on an object opens the available context actions beside it.
The sliders icon opens **App settings** directly. Recording and pending
trace actions live in its separate **Diagnostics** section.

Use **Notebook → Palettes · Manage swatches** or the **Manage swatches…** link
under a tool’s Color setting to edit literal swatches. Untouched preferences
start with a curated Catppuccin Mocha swatch set. **Document colors · Linked
swatches**, also available as **Document palettes…** under Color, edits the
notebook’s independent named color references. Neither
changes existing literal ink colors or the application theme.

### Canvas paper

The narrow **Notebook** panel sets the open page's color, pattern, pattern color
and scale. **Pattern → Exact spacing…** opens all options: plain, ruled,
rectangular grid (equal spacings give squares), hexagonal grid, or dot grid, and
a custom paper color. Spacings are in canvas units; hex uses side length.
Paper color is stored per page; a new page starts from the selected app
appearance or an explicit device paper preference. Patterns follow canvas pan,
zoom, and rotation but are not document objects, so they are not selected,
copied, or exported. Snapping is off by default.

To use paper as an input aid, turn on **Snap to paper** in an individual
construction tool's settings or in the artwork Line tool. Ruled paper offers
Lines only; dot paper offers Points only. Rectangular and hexagonal grids
offer Lines, Points, or Both (use a vertex when very close to it, and an edge
elsewhere).
Existing construction and artwork snap targets take precedence. This only
changes captured coordinates: it never changes freehand ink, object editing,
or associates an object with the paper.
