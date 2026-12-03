//! SQLite notebook storage. Only the selected document and its assets need decoding.
//! Keep these operations off the live input path.
use crate::{
    load_legacy_document,
    paper::{PaperGrid, PaperPattern, PaperSnap},
    save_legacy_document, Asset, Document, Result,
};
use rusqlite::{params, Connection, OpenFlags, Transaction, TransactionBehavior};
use serde::{Deserialize, Serialize};
use std::{
    path::{Path, PathBuf},
    sync::Arc,
};

const FORMAT: i64 = 3;
const MAX_PAYLOAD: usize = 64 * 1024 * 1024;
const MAX_LAYOUT: usize = 1024;
const MAX_PAGES: usize = 10_000;

/// Stable within a notebook. Transfer as decimal text through JS/QML.
#[derive(Clone, Copy, Debug, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub struct PageId(i64);

impl PageId {
    pub const FIRST: Self = Self(1);

    pub fn new(value: i64) -> Option<Self> {
        (value > 0).then_some(Self(value))
    }

    pub fn get(self) -> i64 {
        self.0
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum PageSize {
    #[default]
    Infinite,
    /// Physical paper dimensions, independent of document measurements.
    Fixed { width_mm: f64, height_mm: f64 },
}

impl PageSize {
    /// ISO 216 A0–A10. Orientation changes dimensions, not stored artwork.
    pub fn iso_a(number: usize, landscape: bool) -> Option<Self> {
        let &(width_mm, height_mm) = [
            (841., 1189.),
            (594., 841.),
            (420., 594.),
            (297., 420.),
            (210., 297.),
            (148., 210.),
            (105., 148.),
            (74., 105.),
            (52., 74.),
            (37., 52.),
            (26., 37.),
        ]
        .get(number)?;
        let (width_mm, height_mm) = if landscape {
            (height_mm, width_mm)
        } else {
            (width_mm, height_mm)
        };
        Some(Self::Fixed {
            width_mm,
            height_mm,
        })
    }

    fn validate(self) -> Result<()> {
        if let Self::Fixed {
            width_mm,
            height_mm,
        } = self
        {
            let valid = |mm: f64| mm.is_finite() && mm > 0.;
            if !valid(width_mm) || !valid(height_mm) {
                return Err("invalid paper dimensions".into());
            }
        }
        Ok(())
    }
}

/// Spacing uses the same canvas units and normalization as PaperGrid.
#[derive(Clone, Copy, Debug, PartialEq, Serialize, Deserialize)]
pub struct PagePaper {
    pattern: PaperPattern,
    spacing: [f64; 2],
    snap: PaperSnap,
}

impl Default for PagePaper {
    fn default() -> Self {
        Self::new(PaperGrid::default(), PaperSnap::Off)
    }
}

impl PagePaper {
    pub fn new(grid: PaperGrid, snap: PaperSnap) -> Self {
        Self {
            pattern: grid.pattern,
            spacing: grid.spacing(),
            snap: grid.pattern.available_snap(snap),
        }
    }

    pub fn grid(self) -> PaperGrid {
        PaperGrid::from_pattern(self.pattern, self.spacing[0], self.spacing[1]).unwrap_or_default()
    }

    pub fn snap(self) -> PaperSnap {
        self.snap
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct PageLayout {
    pub size: PageSize,
    pub paper: PagePaper,
}

impl PageLayout {
    fn validate(self) -> Result<()> {
        self.size.validate()?;
        if self.paper != PagePaper::new(self.paper.grid(), self.paper.snap) {
            return Err("invalid paper pattern, spacing or snap".into());
        }
        Ok(())
    }
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub struct PageInfo {
    pub id: PageId,
    pub layout: PageLayout,
}

#[derive(Clone, Debug, PartialEq)]
pub struct PageCatalog {
    pub active: PageId,
    pub pages: Vec<PageInfo>,
}

#[derive(Clone, Debug, PartialEq)]
pub struct Page {
    pub info: PageInfo,
    pub document: Document,
}

/// Lightweight path handle. Reads and writes have independent SQLite snapshots.
/// Callers still serialize local session changes with persistence operations.
#[derive(Clone, Debug)]
pub struct Notebook {
    path: PathBuf,
}

impl Notebook {
    /// Opens an existing notebook or a legacy document, without modifying it.
    pub fn open(path: impl AsRef<Path>) -> Result<Self> {
        let notebook = Self {
            path: path.as_ref().to_owned(),
        };
        version(&notebook.connect(false)?)?;
        Ok(notebook)
    }

    /// Creates a new notebook without overwriting an existing file.
    pub fn create(path: impl AsRef<Path>, layout: PageLayout) -> Result<Self> {
        layout.validate()?;
        let notebook = Self {
            path: path.as_ref().to_owned(),
        };
        std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&notebook.path)?;
        let result = notebook.write(|tx| {
            tx.execute_batch("CREATE TABLE document (id INTEGER PRIMARY KEY CHECK(id=1), version INTEGER NOT NULL, payload BLOB NOT NULL);")?;
            init_schema(tx)?;
            insert_page(tx, PageId::FIRST, layout, &Document::default())?;
            tx.execute("INSERT INTO notebook (id,active) VALUES (1,1)", [])?;
            tx.execute("INSERT INTO document VALUES (1,?1,X'7B7D')", [FORMAT])?;
            Ok(())
        });
        if let Err(error) = result {
            let _ = std::fs::remove_file(&notebook.path);
            return Err(error);
        }
        Ok(notebook)
    }

    pub fn catalog(&self) -> Result<PageCatalog> {
        let mut db = self.connect(false)?;
        let tx = db.transaction()?;
        let version = version(&tx)?;
        let active = active_id(&tx, version)?;
        let pages = if version < FORMAT {
            vec![legacy_info()]
        } else {
            let mut query = tx.prepare(
                "SELECT id, CASE WHEN length(layout) <= ?1 THEN layout END FROM notebook_page ORDER BY id LIMIT ?2",
            )?;
            let mut rows = query.query(params![MAX_LAYOUT, MAX_PAGES + 1])?;
            let mut pages = Vec::new();
            while let Some(row) = rows.next()? {
                if pages.len() == MAX_PAGES {
                    return Err("notebook page count exceeds limit".into());
                }
                pages.push(PageInfo {
                    id: checked_id(row.get(0)?)?,
                    layout: decode_layout(row.get(1)?)?,
                });
            }
            pages
        };
        if !pages.iter().any(|page| page.id == active) {
            return Err("active notebook page is missing".into());
        }
        Ok(PageCatalog { active, pages })
    }

    pub fn active_page(&self) -> Result<Page> {
        let mut db = self.connect(false)?;
        let tx = db.transaction()?;
        let version = version(&tx)?;
        read_page(&tx, version, active_id(&tx, version)?)
    }

    pub fn load_page(&self, id: PageId) -> Result<Page> {
        let mut db = self.connect(false)?;
        let tx = db.transaction()?;
        read_page(&tx, version(&tx)?, id)
    }

    /// Saves only the page the caller opened; refuses a stale active-page ID.
    /// A legacy file remains in its old format when only its drawing is saved.
    pub fn save_active(&self, expected: PageId, document: &Document) -> Result<()> {
        document.validate()?;
        self.write(|tx| save_page(tx, require_active(tx, expected)?, expected, document))
    }

    /// Persists outgoing edits, validates the requested page, and moves the active
    /// marker in one transaction. Any failure leaves the old page and marker intact.
    pub fn switch_page(
        &self,
        expected: PageId,
        outgoing: Option<&Document>,
        target: PageId,
    ) -> Result<Page> {
        if let Some(document) = outgoing {
            document.validate()?;
        }
        self.write(|tx| {
            let version = require_active(tx, expected)?;
            if let Some(document) = outgoing {
                save_page(tx, version, expected, document)?;
            }
            let page = read_page(tx, version, target)?;
            if version == FORMAT {
                set_active(tx, target)?;
            }
            Ok(page)
        })
    }

    /// Appends a blank page and selects it. An old document is promoted only
    /// inside the same transaction, after its legacy payload/assets validate.
    pub fn append_page(
        &self,
        expected: PageId,
        outgoing: Option<&Document>,
        layout: PageLayout,
    ) -> Result<Page> {
        layout.validate()?;
        if let Some(document) = outgoing {
            document.validate()?;
        }
        self.write(|tx| {
            let version = require_active(tx, expected)?;
            promote(tx, version)?;
            if let Some(document) = outgoing {
                save_page(tx, FORMAT, expected, document)?;
            }
            let (last, count): (i64, usize) =
                tx.query_row("SELECT MAX(id), COUNT(*) FROM notebook_page", [], |r| {
                    Ok((r.get(0)?, r.get(1)?))
                })?;
            if count >= MAX_PAGES {
                return Err("notebook page count exceeds limit".into());
            }
            let id = checked_id(last.checked_add(1).ok_or("notebook page IDs exhausted")?)?;
            let document = Document::default();
            insert_page(tx, id, layout, &document)?;
            set_active(tx, id)?;
            Ok(Page {
                info: PageInfo { id, layout },
                document,
            })
        })
    }

    pub fn set_active_layout(&self, expected: PageId, layout: PageLayout) -> Result<()> {
        let encoded = encode_layout(layout)?;
        self.write(|tx| {
            let version = require_active(tx, expected)?;
            if version < FORMAT && layout == PageLayout::default() {
                return Ok(());
            }
            promote(tx, version)?;
            let changed = tx.execute(
                "UPDATE notebook_page SET layout=?1 WHERE id=?2",
                params![encoded, expected.0],
            )?;
            if changed != 1 {
                return Err("notebook page is missing".into());
            }
            Ok(())
        })
    }

    fn connect(&self, write: bool) -> Result<Connection> {
        let flags = if write {
            OpenFlags::SQLITE_OPEN_READ_WRITE
        } else {
            OpenFlags::SQLITE_OPEN_READ_ONLY
        };
        let db = Connection::open_with_flags(&self.path, flags)?;
        db.pragma_update(None, "foreign_keys", true)?;
        Ok(db)
    }

    fn write<T>(&self, action: impl FnOnce(&Transaction<'_>) -> Result<T>) -> Result<T> {
        let mut db = self.connect(true)?;
        let tx = db.transaction_with_behavior(TransactionBehavior::Immediate)?;
        let result = action(&tx)?;
        tx.commit()?;
        Ok(result)
    }
}

fn checked_id(value: i64) -> Result<PageId> {
    PageId::new(value).ok_or_else(|| "invalid notebook page ID".into())
}

fn legacy_info() -> PageInfo {
    PageInfo {
        id: PageId::FIRST,
        layout: PageLayout::default(),
    }
}

fn version(db: &Connection) -> Result<i64> {
    let version = db.query_row("SELECT version FROM document WHERE id=1", [], |r| r.get(0))?;
    match version {
        1 | 2 | FORMAT => Ok(version),
        _ => Err("unsupported container version".into()),
    }
}

fn active_id(db: &Connection, version: i64) -> Result<PageId> {
    if version < FORMAT {
        return Ok(PageId::FIRST);
    }
    checked_id(db.query_row("SELECT active FROM notebook WHERE id=1", [], |r| r.get(0))?)
}

fn require_active(db: &Connection, id: PageId) -> Result<i64> {
    let version = version(db)?;
    if active_id(db, version)? != id {
        return Err("active notebook page changed".into());
    }
    Ok(version)
}

fn set_active(db: &Connection, id: PageId) -> Result<()> {
    db.execute("UPDATE notebook SET active=?1 WHERE id=1", [id.0])?;
    Ok(())
}

fn encode_layout(layout: PageLayout) -> Result<Vec<u8>> {
    layout.validate()?;
    Ok(serde_json::to_vec(&layout)?)
}

fn decode_layout(bytes: Vec<u8>) -> Result<PageLayout> {
    let layout: PageLayout = serde_json::from_slice(&bytes)?;
    layout.validate()?;
    Ok(layout)
}

fn init_schema(db: &Connection) -> Result<()> {
    db.execute_batch(
        "CREATE TABLE notebook_page (
            id INTEGER PRIMARY KEY CHECK(id>0),
            layout BLOB NOT NULL, payload BLOB NOT NULL
         );
         CREATE TABLE notebook (id INTEGER PRIMARY KEY CHECK(id=1),
            active INTEGER NOT NULL REFERENCES notebook_page(id));
         CREATE TABLE notebook_asset (
            page INTEGER NOT NULL REFERENCES notebook_page(id),
            id INTEGER NOT NULL, mime TEXT NOT NULL, data BLOB NOT NULL,
            PRIMARY KEY (page,id)
         ) WITHOUT ROWID;",
    )?;
    Ok(())
}

fn promote(db: &Connection, version: i64) -> Result<()> {
    if version == FORMAT {
        return Ok(());
    }
    load_legacy_document(db)?;
    init_schema(db)?;
    db.execute(
        "INSERT INTO notebook_page SELECT 1,?1,payload FROM document WHERE id=1",
        [encode_layout(PageLayout::default())?],
    )?;
    db.execute("INSERT INTO notebook VALUES (1,1)", [])?;
    if version == 2 {
        db.execute_batch(
            "INSERT INTO notebook_asset SELECT 1,id,mime,data FROM assets;
             DELETE FROM assets;",
        )?;
    }
    // The old writer checks this row before it touches artwork or asset tables.
    db.execute(
        "UPDATE document SET version=?1,payload=X'7B7D' WHERE id=1",
        [FORMAT],
    )?;
    Ok(())
}

fn payload(document: &Document) -> Result<Vec<u8>> {
    let bytes = serde_json::to_vec(document)?;
    if bytes.len() > MAX_PAYLOAD {
        return Err("document payload exceeds limit".into());
    }
    Ok(bytes)
}

fn insert_page(db: &Connection, id: PageId, layout: PageLayout, document: &Document) -> Result<()> {
    db.execute(
        "INSERT INTO notebook_page VALUES (?1,?2,?3)",
        params![id.0, encode_layout(layout)?, payload(document)?],
    )?;
    Ok(())
}

fn save_page(tx: &Transaction<'_>, version: i64, id: PageId, doc: &Document) -> Result<()> {
    if version < FORMAT {
        return save_legacy_document(tx, doc);
    }
    let affected = tx.execute(
        "UPDATE notebook_page SET payload=?1 WHERE id=?2",
        params![payload(doc)?, id.0],
    )?;
    if affected != 1 {
        return Err("notebook page is missing".into());
    }
    let stored = {
        let mut query = tx.prepare("SELECT id FROM notebook_asset WHERE page=?1")?;
        let rows = query.query_map([id.0], |r| r.get::<_, u64>(0))?;
        rows.collect::<rusqlite::Result<Vec<_>>>()?
    };
    for asset in stored {
        if doc.asset(asset).is_none() {
            tx.execute(
                "DELETE FROM notebook_asset WHERE page=?1 AND id=?2",
                params![id.0, asset],
            )?;
        }
    }
    for (asset_id, asset) in doc.assets() {
        tx.execute(
            "INSERT INTO notebook_asset VALUES (?1,?2,?3,?4)
             ON CONFLICT(page,id) DO UPDATE SET mime=excluded.mime,data=excluded.data
             WHERE notebook_asset.mime<>excluded.mime OR notebook_asset.data<>excluded.data",
            params![id.0, asset_id, asset.mime, asset.bytes.as_ref()],
        )?;
    }
    Ok(())
}

fn read_page(db: &Connection, version: i64, id: PageId) -> Result<Page> {
    if version < FORMAT {
        if id != PageId::FIRST {
            return Err("notebook page is missing".into());
        }
        return Ok(Page {
            info: legacy_info(),
            document: load_legacy_document(db)?,
        });
    }
    let (layout, bytes): (Vec<u8>, Vec<u8>) = db.query_row(
        "SELECT CASE WHEN length(layout) <= ?2 THEN layout END,
                CASE WHEN length(payload) BETWEEN 1 AND ?3 THEN payload END
         FROM notebook_page WHERE id=?1",
        params![id.0, MAX_LAYOUT, MAX_PAYLOAD],
        |r| Ok((r.get(0)?, r.get(1)?)),
    )?;
    let info = PageInfo {
        id,
        layout: decode_layout(layout)?,
    };
    let mut document: Document = serde_json::from_slice(&bytes)?;
    let (total, max): (u64, u64) = db.query_row(
        "SELECT COALESCE(SUM(length(data)),0),COALESCE(MAX(length(data)),0)
         FROM notebook_asset WHERE page=?1",
        [id.0],
        |r| Ok((r.get(0)?, r.get(1)?)),
    )?;
    if total > 256 * 1024 * 1024 || max > 128 * 1024 * 1024 {
        return Err("document asset budget exceeded".into());
    }
    let mut query = db.prepare("SELECT id,mime,data FROM notebook_asset WHERE page=?1")?;
    let mut rows = query.query([id.0])?;
    while let Some(row) = rows.next()? {
        Arc::make_mut(&mut document.assets).insert(
            row.get(0)?,
            Asset {
                mime: row.get(1)?,
                bytes: row.get::<_, Vec<u8>>(2)?.into(),
            },
        );
    }
    document.validate()?;
    Ok(Page { info, document })
}
