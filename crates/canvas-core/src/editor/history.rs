//! Undo and redo, also across a suspended page.
use super::*;

/// Bound retained reversible edits; the current document stays authoritative.
pub(crate) const HISTORY_LIMIT:usize=64;

/// The reversible edits of a suspended editor. Restore only against the
/// unchanged page snapshot; edit deltas must never run on another document.
pub struct HistoryCheckpoint {
    document:Document,
    undo:Vec<Arc<DocumentChanges>>,
    redo:Vec<Arc<DocumentChanges>>,
}

impl HistoryCheckpoint {
    pub fn edit_count(&self)->usize{self.undo.len()+self.redo.len()}
    pub fn asset_bytes(&self)->usize{
        self.document.assets().map(|(_,a)|a.bytes.len())
            .chain(self.undo.iter().chain(&self.redo).map(|d|d.history_asset_bytes()))
            .fold(0,usize::saturating_add)
    }
}

impl Editor {
    pub fn can_undo(&self)->bool{!self.undo.is_empty()}
    pub fn can_redo(&self)->bool{!self.redo.is_empty()}
    pub fn take_history(&mut self)->Option<HistoryCheckpoint>{
        if !self.can_undo()&&!self.can_redo(){return None;}
        Some(HistoryCheckpoint{document:self.document.clone(),undo:std::mem::take(&mut self.undo),redo:std::mem::take(&mut self.redo)})
    }
    /// A changed file or reuse of the wrong page ID invalidates the history.
    pub fn restore_history(&mut self, checkpoint:HistoryCheckpoint)->bool{
        if self.can_undo()||self.can_redo(){return false;}
        if !self.document.same_snapshot(&checkpoint.document){
            // The compact JSON parser can round a persisted coordinate by
            // one ULP. Compare the saved projection, not a fuzzy geometry
            // tolerance, before restoring deltas to their exact snapshot.
            let round_trip=serde_json::to_vec(&checkpoint.document).ok()
                .and_then(|bytes|serde_json::from_slice::<Document>(&bytes).ok());
            if !round_trip.is_some_and(|mut saved|{
                saved.assets=checkpoint.document.assets.clone();
                self.document.same_snapshot(&saved)
            }){return false;}
        }
        self.document=checkpoint.document;
        self.undo=checkpoint.undo;
        self.redo=checkpoint.redo;
        true
    }
    pub fn undo(&mut self)->bool{
        let Some(change)=self.undo.pop()else{return false;};
        let reverse=std::sync::Arc::new(change.rebased(self.document_revision,true));
        reverse.apply(&mut self.document);
        self.record_changes(reverse);self.redo.push(change);
        self.selection.clear();self.selection_pivot=None;self.focus=None;self.control_state.clear();self.reconcile_layer();true
    }
    pub fn redo(&mut self)->bool{
        let Some(change)=self.redo.pop()else{return false;};
        let forward=std::sync::Arc::new(change.rebased(self.document_revision,false));
        forward.apply(&mut self.document);
        self.record_changes(forward);self.undo.push(change);
        self.selection.clear();self.selection_pivot=None;self.focus=None;self.control_state.clear();self.reconcile_layer();true
    }
}
