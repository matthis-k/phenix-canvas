use canvas_core::{
    load,
    notebook::{Notebook, PageId, PageLayout, PagePaper, PageSize},
    paper::{PaperGrid, PaperPattern, PaperSnap},
    save, Document,
};
use rusqlite::Connection;
use std::{
    path::PathBuf,
    sync::atomic::{AtomicUsize, Ordering},
};

struct Case(PathBuf);
impl Case {
    fn new() -> Self {
        static NEXT: AtomicUsize = AtomicUsize::new(0);
        let path = std::env::temp_dir().join(format!(
            "phenix-notebook-{}-{}",
            std::process::id(),
            NEXT.fetch_add(1, Ordering::Relaxed),
        ));
        std::fs::create_dir(&path).unwrap();
        Self(path)
    }
    fn file(&self) -> PathBuf {
        self.0.join("notebook.canvas")
    }
}
impl Drop for Case {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

fn layout(size: PageSize, pattern: PaperPattern, snap: PaperSnap) -> PageLayout {
    PageLayout {
        size,
        paper: PagePaper::new(PaperGrid::from_pattern(pattern, 24., 48.).unwrap(), snap),
    }
}

fn artwork(name: &str, data: u8) -> Document {
    let mut doc = Document::default();
    let layer = doc.add_background_layer(name).unwrap();
    // Same local asset ID on independently edited pages, different bytes.
    let asset = doc
        .add_asset("application/octet-stream", vec![data])
        .unwrap();
    assert_eq!(asset, 2);
    // Persist opaque content even with no provider for this test object.
    doc.insert_with_resources(
        layer,
        "test.opaque",
        7,
        serde_json::json!({"page": data}),
        vec![asset],
    )
    .unwrap();
    doc
}

#[test]
fn mixed_pages_keep_order_layout_content_assets_and_active_page() {
    let case = Case::new();
    let a4 = layout(
        PageSize::iso_a(4, false).unwrap(),
        PaperPattern::Grid,
        PaperSnap::Both,
    );
    assert_eq!(
        a4.size,
        PageSize::Fixed {
            width_mm: 210.,
            height_mm: 297.
        }
    );
    let infinite = layout(PageSize::Infinite, PaperPattern::Dots, PaperSnap::Both);
    assert_eq!(infinite.paper.snap(), PaperSnap::Points);
    let a2 = layout(
        PageSize::iso_a(2, true).unwrap(),
        PaperPattern::Ruled,
        PaperSnap::Lines,
    );
    assert_eq!(
        a2.size,
        PageSize::Fixed {
            width_mm: 594.,
            height_mm: 420.
        }
    );
    let doc1 = artwork("first", 1);
    let doc2 = artwork("second", 2);
    let doc3 = artwork("third", 3);
    let book = Notebook::create(case.file(), a4).unwrap();
    let first = book.active_page().unwrap().info.id;
    let second = book
        .append_page(first, Some(&doc1), infinite)
        .unwrap()
        .info
        .id;
    let third = book.append_page(second, Some(&doc2), a2).unwrap().info.id;
    book.save_active(third, &doc3).unwrap();
    let reopened = Notebook::open(case.file()).unwrap();
    let catalog = reopened.catalog().unwrap();
    assert_eq!(catalog.active, third);
    assert_eq!(
        catalog
            .pages
            .iter()
            .map(|p| (p.id, p.layout))
            .collect::<Vec<_>>(),
        [(first, a4), (second, infinite), (third, a2)]
    );
    assert_eq!(catalog.pages[0].layout.paper.grid().spacing(), [24., 48.]);
    for (id, doc) in [(first, doc1), (second, doc2), (third, doc3)] {
        assert_eq!(reopened.load_page(id).unwrap().document, doc);
    }
    let custom = layout(
        PageSize::Fixed {
            width_mm: 123.45,
            height_mm: 677.8,
        },
        PaperPattern::Hex,
        PaperSnap::Both,
    );
    reopened.set_active_layout(third, custom).unwrap();
    assert_eq!(
        Notebook::open(case.file())
            .unwrap()
            .active_page()
            .unwrap()
            .info
            .layout,
        custom
    );
    assert!(reopened.save_active(first, &Document::default()).is_err());
    assert!(Notebook::create(case.file(), a4).is_err());
}

#[test]
fn legacy_read_and_plain_save_keep_format_then_upgrade_preserves_artwork() {
    let case = Case::new();
    let original = artwork("legacy", 7);
    save(case.file(), &original).unwrap();
    let original_bytes = std::fs::read(case.file()).unwrap();
    let book = Notebook::open(case.file()).unwrap();
    let first = book.active_page().unwrap();
    assert_eq!(first.info.id, PageId::FIRST);
    assert_eq!(first.info.layout, PageLayout::default());
    assert_eq!(first.document, original);
    assert_eq!(book.catalog().unwrap().pages, [first.info]);
    assert_eq!(std::fs::read(case.file()).unwrap(), original_bytes);
    let edited = artwork("edited legacy", 9);
    book.save_active(first.info.id, &edited).unwrap();
    assert_eq!(load(case.file()).unwrap(), edited);

    let new = book
        .append_page(first.info.id, None, PageLayout::default())
        .unwrap()
        .info
        .id;
    let file_after_upgrade = std::fs::read(case.file()).unwrap();
    assert!(load(case.file()).is_err());
    assert!(save(case.file(), &Document::default()).is_err());
    assert_eq!(std::fs::read(case.file()).unwrap(), file_after_upgrade);
    let book = Notebook::open(case.file()).unwrap();
    assert_eq!(book.active_page().unwrap().info.id, new);
    assert_eq!(book.load_page(first.info.id).unwrap().document, edited);
}

#[test]
fn failed_switch_rolls_back_outgoing_edits_and_reads_only_target_artwork() {
    let case = Case::new();
    let book = Notebook::create(case.file(), PageLayout::default()).unwrap();
    let first = book.active_page().unwrap().info.id;
    let original = artwork("original", 4);
    let target = book
        .append_page(first, Some(&original), PageLayout::default())
        .unwrap()
        .info
        .id;
    book.switch_page(target, None, first).unwrap();
    let db = Connection::open(case.file()).unwrap();
    db.execute(
        "UPDATE notebook_page SET payload=X'00' WHERE id=?1",
        [target.get()],
    )
    .unwrap();
    assert_eq!(book.catalog().unwrap().pages.len(), 2);
    assert!(book
        .switch_page(first, Some(&artwork("unsaved", 6)), target)
        .is_err());
    let active = Notebook::open(case.file()).unwrap().active_page().unwrap();
    assert_eq!(active.info.id, first);
    assert_eq!(active.document, original);
}

#[test]
fn failed_upgrade_leaves_legacy_file_and_assets_intact() {
    let case = Case::new();
    let original = artwork("original", 4);
    save(case.file(), &original).unwrap();
    let db = Connection::open(case.file()).unwrap();
    db.execute_batch(
        "CREATE TRIGGER reject_upgrade BEFORE UPDATE OF version ON document
          WHEN NEW.version=3 BEGIN SELECT RAISE(ABORT,'test rollback'); END;",
    )
    .unwrap();
    let before = std::fs::read(case.file()).unwrap();
    let book = Notebook::open(case.file()).unwrap();
    assert!(book
        .append_page(
            PageId::FIRST,
            Some(&artwork("unsaved", 6)),
            PageLayout::default()
        )
        .is_err());
    assert_eq!(std::fs::read(case.file()).unwrap(), before);
    assert_eq!(load(case.file()).unwrap(), original);
    let tables: i64 = db
        .query_row(
            "SELECT COUNT(*) FROM sqlite_schema WHERE name LIKE 'notebook%'",
            [],
            |r| r.get(0),
        )
        .unwrap();
    assert_eq!(tables, 0);
}
