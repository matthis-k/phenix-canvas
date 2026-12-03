# Notebook storage

A notebook stores one ordinary Canvas document per page. Page IDs are local
to a notebook, increasing in creation order, and independent of artwork and
asset IDs. Pass page IDs as decimal strings through JS/QML; page 1 is also the
virtual page ID of a legacy document.

Page layout is stored separately from artwork. A page is infinite or has
fixed physical width and height in millimetres. Choose dimensions from the
ISO A presets or supply custom dimensions. Layout does not change document
measurement calibration, object coordinates, or paint order. Paper pattern,
spacing in Canvas units and snap preference use the shared paper lattice
and are not objects. Rendering page edges and clipping are separate work.

## Editor integration

Use `Notebook::catalog` for the picker; it fetches bounded page metadata,
not document blobs or assets. Open via `active_page`; keep just that page
in the editor. For a switch or append, finish or cancel any gesture and pass
the expected active ID and changed outgoing document, if any. The method
returns the new page only after storing the outgoing page, validating the
incoming page and committing the active ID. Replace editor state, cancel
page-scoped selections/previews, and mark the saved snapshot clean only after
success. A failed operation does not move the persisted active page. Run
storage outside the live pointer path; continue to serialize local saves and
check the in-memory revision before clearing the dirty flag.

## Format and limits

A legacy file opens read-only as one plain infinite page. Saving its drawing
alone remains in the single-document format. Appending a page or persisting
different layout promotes it transactionally: existing payload and assets
are preserved, and the original container row becomes a version-3 marker so
older single-document writers reject it rather than overwrite it.

Version 3 has one artwork blob per page and page-scoped asset rows. Only the
chosen page is deserialized and validated; corrupt artwork on another page
does not break the picker. One-time promotion does read and validate legacy
artwork/assets before copying. A page switch can still pay for one outgoing
serialization and one incoming deserialization; no latency guarantee is
claimed for very large pages. Catalogs are bounded to 10,000 pages and each
page has the existing 64 MiB snapshot and 256 MiB total asset budget (128 MiB
per asset). Active-ID checks prevent applying a stale snapshot to a different
page, not concurrent editing of the same page or external file replacement.

## Qt page workflow

Open **Notebooks and actions → Notebook pages** to switch pages, choose **Add
page**, or change the current **Page size**. A page is either infinite or a
sheet with exact physical dimensions. Choose DIN A0–A10 and its orientation
or give custom width and height in millimetres. Set each page’s pattern and
spacing in **Canvas paper**. The same Document colors editor operates on the
open page’s authored paint data; device color remains a device preference.

The display maps millimetres to canvas units at 96 units per inch, starting at
document (0, 0). Both Qt render paths clip the sheet, ink and guide overlays in
the transformed view, not to a screen-aligned bounding box. A drawing gesture
cannot start outside a sheet. Once started, it may cross its edge; geometry is
kept, not trimmed. Pan and zoom still work outside the sheet. A changed size
does not crop, move, or scale the document’s artwork.

Switching saves outgoing ink and stores that page’s view locally. Each opened
page receives a fresh editor, so selections, unfinished gestures, snap tool
state and undo/redo do not carry between pages. Persistent content and the last
active page reopen normally. This change does not add page deletion, ordering,
or notebook-wide export/print. Existing document export remains an active-page
operation with its existing bounds semantics; the legacy Android frontend
does not implement this Qt page workflow.
