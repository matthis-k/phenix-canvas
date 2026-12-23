//! Single-page files. Notebooks have their own format, see `notebook`.
use super::*;
use std::path::Path;

/// Prototype container. Snapshot blob is intentionally not a final normalized schema.
/// No plugin-specific serialization layout leaks into the container.
pub fn save(path: impl AsRef<Path>, document: &Document) -> Result<()> {
    document.validate()?;
    let payload = encode_document_payload(document)?;
    write_legacy_file(rusqlite::Connection::open(path)?,document,payload)
}

/// First save only: claim a previously unused path without overwriting a
/// file created there after the editor opened.
pub fn save_new(path:impl AsRef<Path>,document:&Document)->Result<()> {
    document.validate()?;
    let payload=encode_document_payload(document)?;
    let path=path.as_ref();
    std::fs::OpenOptions::new().write(true).create_new(true).open(path)?;
    let result=(||write_legacy_file(rusqlite::Connection::open_with_flags(
        path,rusqlite::OpenFlags::SQLITE_OPEN_READ_WRITE)?,document,payload))();
    if result.is_err(){let _=std::fs::remove_file(path);}
    result
}
fn write_legacy_file(mut db:rusqlite::Connection,document:&Document,payload:Vec<u8>)->Result<()> {
    let tx = db.transaction()?;
    initialize_legacy_document(&tx,document,payload)?;
    tx.commit()?; Ok(())
}
pub(crate) fn initialize_legacy_document(tx:&rusqlite::Transaction<'_>,document:&Document,payload:Vec<u8>) -> Result<()> {
    tx.execute_batch("CREATE TABLE IF NOT EXISTS document (id INTEGER PRIMARY KEY CHECK(id=1), version INTEGER NOT NULL, payload BLOB NOT NULL); CREATE TABLE IF NOT EXISTS assets (id INTEGER PRIMARY KEY,mime TEXT NOT NULL,data BLOB NOT NULL);")?;
    write_legacy_document(tx, document, payload)
}
pub(crate) const MAX_DOCUMENT_PAYLOAD: usize = 64 * 1024 * 1024;
pub(crate) fn encode_document_payload(document: &Document) -> Result<Vec<u8>> {
    struct BoundedPayload(Vec<u8>);
    impl std::io::Write for BoundedPayload {
        fn write(&mut self, bytes: &[u8]) -> std::io::Result<usize> {
            if bytes.len() > MAX_DOCUMENT_PAYLOAD - self.0.len() {
                return Err(std::io::Error::other("document payload exceeds limit"));
            }
            self.0.extend_from_slice(bytes);
            Ok(bytes.len())
        }

        fn flush(&mut self) -> std::io::Result<()> { Ok(()) }
    }
    let mut buffer = BoundedPayload(Vec::new());
    serde_json::to_writer(&mut buffer, document)?;
    Ok(buffer.0)
}
pub(crate) fn save_legacy_document(tx: &rusqlite::Transaction<'_>, document: &Document) -> Result<()> {
    write_legacy_document(tx, document, encode_document_payload(document)?)
}
fn write_legacy_document(tx: &rusqlite::Transaction<'_>, document: &Document, payload: Vec<u8>) -> Result<()> {
    let previous: Option<i64> = { use rusqlite::OptionalExtension; tx.query_row("SELECT version FROM document WHERE id=1", [], |r| r.get(0)).optional()? };
    if previous.is_some_and(|v| v != 1 && v != 2) { return Err("unsupported container version".into()); }
    // Asset IDs are local to a document. Avoid rewriting unchanged bytes,
    // but replace collisions when saving a different document to this path.
    let old_ids:Vec<u64> = {
        let mut stmt=tx.prepare("SELECT id FROM assets")?;
        let rows=stmt.query_map([],|r|r.get(0))?;
        rows.collect::<std::result::Result<Vec<_>,_>>()?
    };
    for id in old_ids {
        if !document.assets.contains_key(&id) {tx.execute("DELETE FROM assets WHERE id=?1",[id])?;}
    }
    for (id,asset) in document.assets.iter() {
        tx.execute("INSERT INTO assets(id,mime,data) VALUES (?1,?2,?3) ON CONFLICT(id) DO UPDATE SET mime=excluded.mime,data=excluded.data WHERE assets.mime<>excluded.mime OR assets.data<>excluded.data",rusqlite::params![id,asset.mime,asset.bytes.as_ref()])?;
    }
    tx.execute("INSERT INTO document (id,version,payload) VALUES (1,2,?1) ON CONFLICT(id) DO UPDATE SET version=excluded.version,payload=excluded.payload", [payload])?;
    Ok(())
}
pub fn load(path: impl AsRef<Path>) -> Result<Document> {
    let db = rusqlite::Connection::open_with_flags(path, rusqlite::OpenFlags::SQLITE_OPEN_READ_ONLY)?;
    load_legacy_document(&db)
}
pub(crate) fn load_legacy_document(db: &rusqlite::Connection) -> Result<Document> {
    let payload_len:i64=db.query_row("SELECT length(payload) FROM document WHERE id=1",[],|r|r.get(0))?;
    if !(1..=MAX_DOCUMENT_PAYLOAD as i64).contains(&payload_len){return Err("document payload exceeds limit".into());}
    let (version, payload): (i64, Vec<u8>) = db.query_row("SELECT version,payload FROM document WHERE id=1", [], |r| Ok((r.get(0)?,r.get(1)?)))?;
    if version != 1 && version != 2 { return Err("unsupported container version".into()); }
    let mut doc: Document = serde_json::from_slice(&payload)?;
    if version==2 {
        let (total,max):(i64,i64)=db.query_row("SELECT COALESCE(SUM(length(data)),0),COALESCE(MAX(length(data)),0) FROM assets",[],|r|Ok((r.get(0)?,r.get(1)?)))?;
        if total>256*1024*1024 || max>128*1024*1024 {return Err("document asset budget exceeded".into());}
        let mut stmt=db.prepare("SELECT id,mime,data FROM assets")?;
        let rows=stmt.query_map([],|r|Ok((r.get::<_,u64>(0)?,r.get::<_,String>(1)?,r.get::<_,Vec<u8>>(2)?)))?;
        for row in rows {let (id,mime,bytes)=row?;Arc::make_mut(&mut doc.assets).insert(id,Asset{mime,bytes:bytes.into()});}
    }
    doc.validate()?; Ok(doc)
}
