use super::*;
use std::fs::File;
use std::sync::Mutex;

// On Unix, opening and closing an extra descriptor for the database can release
// SQLite's POSIX locks. Use stat to identify the path during the transaction.
#[cfg(unix)]
#[derive(Debug, PartialEq, Eq)]
struct Identity(u64, u64);
#[cfg(unix)]
impl Identity {
    fn of(meta: std::fs::Metadata) -> Self {
        use std::os::unix::fs::MetadataExt;
        Self(meta.dev(), meta.ino())
    }
    fn from_path(path: &Path) -> std::io::Result<Self> { Ok(Self::of(path.metadata()?)) }
    fn from_file(file: File) -> std::io::Result<Self> { Ok(Self::of(file.metadata()?)) }
}
#[cfg(not(unix))]
use same_file::Handle as Identity;

#[derive(Debug)]
pub(super) struct EditorFile {
    db: Connection,
    identity: Identity,
    version: i64,
}
fn data_version(db: &Connection) -> Result<i64> {
    Ok(db.pragma_query_value(None, "data_version", |r| r.get(0))?)
}
impl EditorFile {
    fn open(book: &Notebook, identity: Identity) -> Result<Self> {
        let db = book.connect(true).or_else(|_| book.connect(false))?;
        let file = Self { version: data_version(&db)?, db, identity };
        file.check_path(&book.path)?;
        Ok(file)
    }
    fn check_path(&self, path: &Path) -> Result<()> {
        if self.identity != Identity::from_path(path)? {
            return Err("the notebook file was replaced; save a separate copy".into());
        }
        Ok(())
    }
    pub(super) fn write<T>(&mut self, path: &Path, action: impl FnOnce(&Transaction<'_>) -> Result<T>) -> Result<T> {
        self.check_path(path)?;
        let tx = self.db.transaction_with_behavior(TransactionBehavior::Immediate)?;
        // data_version detects other connections' commits, never our own. Check it
        // only after acquiring the write transaction on the original connection.
        if data_version(&tx)? != self.version {return Err("another writer changed this notebook; save a separate copy".into());}
        let value = action(&tx)?;
        if self.identity != Identity::from_path(path)? {return Err("the notebook moved during save".into());}
        tx.commit()?;
        Ok(value)
    }
}
impl Notebook {
    pub fn open_editor(path: &Path) -> Result<(Self, Page)> {
        let mut book = Self { path: path.into(), editor: None };
        let mut file = EditorFile::open(&book, Identity::from_path(path)?)?;
        let tx = file.db.transaction()?;
        let format = version(&tx)?;
        let page = read_page(&tx, format, active_id(&tx, format)?)?;
        file.version = data_version(&tx)?;
        tx.commit()?;
        book.editor = Some(Arc::new(Mutex::new(file)));
        Ok((book, page))
    }
    pub fn first_editor_save(path: &Path, doc: &Document) -> Result<Self> {
        doc.validate()?;
        let payload = encode_document_payload(doc)?;
        let mut book = Self {path:path.into(),editor:None};
        let claimed = Identity::from_file(std::fs::OpenOptions::new().write(true).create_new(true).open(path)?)?;
        let result = (|| {
            let mut file = EditorFile::open(&book, Identity::from_path(path)?)?;
            if file.identity != claimed {return Err("new notebook was replaced".into());}
            file.write(path, |tx| crate::initialize_legacy_document(tx, doc, payload))?;
            Ok(file)
        })();
        match result {
            Ok(file) => {book.editor=Some(Arc::new(Mutex::new(file)));Ok(book)}
            Err(error) => {if Identity::from_path(path).is_ok_and(|id| id==claimed) {let _=std::fs::remove_file(path);}Err(error)}
        }
    }
    /// Copy the originally opened file, including inactive pages. Overlay the
    /// pending page on the copy, even if the primary moved or a peer changed it.
    pub fn recovery_copy(&self, path: &Path, page: PageId, doc: &Document) -> Result<()> {
        let file = self.editor.as_ref().ok_or("missing editor file")?.lock().map_err(|_| "notebook lock poisoned")?;
        Self::copy_database(&file.db, path, |copy| copy.write(|tx| {
            let format=version(tx)?;
            read_page(tx,format,page)?;
            save_page(tx,format,page,doc)?;
            if format==FORMAT {set_active(tx,page)?;}
            Ok(())
        }))
    }
}
/// A shared read revision. Under rollback journaling detach to temporary disk on
/// the rendering worker before decoding the first inactive page. WAL readers can
/// continue streaming the original pinned revision while another writer commits.
pub struct NotebookReadSnapshot { db: Connection, format: i64, detach: bool }
impl Notebook {
    pub fn read_snapshot(&self) -> Result<NotebookReadSnapshot> {
        let db=self.connect(false)?;
        db.execute_batch("BEGIN DEFERRED")?;
        let format=version(&db)?;
        if let Some(editor)=&self.editor {editor.lock().map_err(|_| "notebook lock poisoned")?.check_path(&self.path)?;}
        let mode:String=db.pragma_query_value(None,"journal_mode",|r|r.get(0))?;
        Ok(NotebookReadSnapshot {db,format,detach:mode!="wal"})
    }
}
impl NotebookReadSnapshot {
    pub fn page(&mut self, id: PageId) -> Result<Page> {
        if self.detach {
            let mut temp=Connection::open("")?;
            if !matches!(Backup::new(&self.db,&mut temp)?.step(-1)?,StepResult::Done){return Err("could not freeze source pages".into());}
            self.db=temp;self.detach=false;
        }
        read_page(&self.db,self.format,id)
    }
}
