//! The open page together with everything that is not saved: selection, tool
//! settings, history and view. Every edit passes through here.
use super::*;
mod history;
mod settings;
mod menus;
mod gesture;
mod overlay;
mod placements;
pub use history::HistoryCheckpoint;
pub(crate) use history::HISTORY_LIMIT;
pub use settings::{ParameterPreviewSnapshot,ParameterUpdate};

pub struct Editor { fallback_paper:Color, pub(crate) paper_grid:paper::PaperGrid, last_changes:Option<std::sync::Arc<DocumentChanges>>, spatial:spatial::SpatialCaches, document_revision:u64, pub(crate) profile:InteractionProfile, pub(crate) authoring_context:AuthoringContext, pub(crate) quick_draw:bool, pub(crate) input_precision:f64, pub(crate) screen_extent:[f64;2], pub(crate) document: Document, pub(crate) contributions: Contributions, pub(crate) undo: Vec<std::sync::Arc<DocumentChanges>>, pub(crate) redo: Vec<std::sync::Arc<DocumentChanges>>, pub(crate) view: Viewport, pub(crate) selection: BTreeSet<u64>, pub(crate) active_layer:u64, recent_scope_layers:BTreeMap<Option<u64>,u64>, pub(crate) settings:BTreeMap<String,Value>, pub(crate) focus:Option<Attachment>, pub(crate) control_state:BTreeMap<u64,Value>, pub(crate) selection_pivot:Option<SelectionPivot>, requested_tool:Option<String>,pub(crate) clipboard:Option<ClipboardFragment>,clipboard_owner:Arc<()> }

impl Editor {
    pub fn new(mut document: Document, contributions: Contributions) -> Result<Self> {
        document.objects.finish();
        contributions.validate_known(&document)?;
        let active_layer=document.scoped_layers(None).rev().find(|l|l.visible&&!l.locked).or_else(||document.scoped_layers(None).next()).ok_or("missing page layer")?.id;
        Ok(Self { fallback_paper:Color(255,255,255),paper_grid:paper::PaperGrid::default(), last_changes:None,spatial:spatial::SpatialCaches::default(),document_revision:0, profile:InteractionProfile::default(), authoring_context:AuthoringContext::default(), quick_draw:false, input_precision:1., screen_extent:[1280.,800.], document, contributions, undo: vec![], redo: vec![], view: Viewport::default(), selection: BTreeSet::new(), active_layer,recent_scope_layers:BTreeMap::new(),settings:BTreeMap::new(),focus:None,control_state:BTreeMap::new(),selection_pivot:None,requested_tool:None,clipboard:None,clipboard_owner:Arc::new(()) })
    }
    pub fn document(&self) -> &Document { &self.document }
    pub fn set_paint_catalog(&mut self,catalog:PaintCatalog)->Result<bool>{
        if *self.document.paint_catalog()==catalog{return Ok(false);}
        let mut next=self.document.clone();
        next.set_paint_catalog(catalog)?;
        self.commit_document(next);
        Ok(true)
    }
    pub fn set_named_palette(&mut self,palette:NamedPalette)->Result<bool>{
        if self.document.named_palette.same_slots(&palette){return Ok(false);}
        let mut next=self.document.clone();
        next.set_named_palette(palette)?;
        self.commit_document(next);
        Ok(true)
    }
    fn commit_document(&mut self,next:Document){
        let changes=DocumentChanges::between(&self.document,&next,self.document_revision,self.document_revision.wrapping_add(1));
        self.publish_document(next,changes);
    }
    fn publish_document(&mut self,mut next:Document,changes:DocumentChanges){
        let changes=Arc::new(changes);
        // Validation and history capture are complete. Release this owner so an
        // append can reuse the allocation when no external snapshot refers to it.
        self.document.objects=ObjectList::default();
        next.objects.finish();
        self.document=next;
        self.record_changes(changes.clone());
        self.undo.push(changes);
        if self.undo.len()>HISTORY_LIMIT {self.undo.remove(0);}
        self.redo.clear();
    }
    /// Runtime-only revision; changes on every successful document mutation,
    /// including undo/redo, but not on view, selection or tool settings.
    pub fn document_revision(&self)->u64{self.document_revision}
    pub fn last_changes(&self)->Option<&DocumentChanges>{self.last_changes.as_deref()}
    fn record_changes(&mut self,changes:std::sync::Arc<DocumentChanges>){
        self.document_revision=changes.to_revision;
        self.contributions.invalidate_changes(&changes);
        self.spatial.update(&self.document,&self.contributions,&changes);
        self.last_changes=Some(changes);
    }
    pub fn contributions(&self) -> &Contributions { &self.contributions }
    /// Explicit tool activation, not a document operation or an undo entry.
    pub fn activate_tool(&mut self,id:&str)->Result<bool>{
        let tool=self.contributions.tools.get(id).ok_or("unknown tool")?.0.as_ref();
        let before=self.authoring_context;
        if let Some(context)=tool.authoring_context(){self.authoring_context=context;}
        let scope=tool.selection_scope(&self.read(id));
        if let Some(scope)=scope{
            let read=self.read(id);
            let selected:BTreeSet<_>=self.selection.iter().copied().filter(|id|scope.accepts(&read,*id)).collect();
            if selected!=self.selection{
                self.selection=selected;
                self.selection_pivot=None;
                self.focus=self.focus.take().filter(|f|self.selection.contains(&f.parent));
                self.control_state.retain(|id,_|self.selection.contains(id));
                return Ok(true);
            }
        }
        Ok(self.authoring_context!=before)
    }
    pub fn selection(&self) -> &BTreeSet<u64> { &self.selection }
    pub fn active_layer(&self)->u64 {self.active_layer}
    fn set_layer_focus(&mut self,layer:u64){
        if self.document.layer_scope(self.active_layer)!=self.document.layer_scope(layer){
            self.recent_scope_layers.insert(self.document.layer_scope(self.active_layer),self.active_layer);
            self.selection.clear();self.selection_pivot=None;self.focus=None;self.control_state.clear();
        }
        self.active_layer=layer;
    }
    pub fn focus_frame_layers(&mut self,scope:Option<u64>)->Result<()>{
        if scope.is_some_and(|id|self.document.editable_object(id).is_none()||!self.document.is_layer_scope(id)){
            return Err("frame is not editable".into());
        }
        let d=&self.document;
        let layer=self.recent_scope_layers.get(&scope).copied()
            .filter(|&id|d.layer_scope(id)==scope&&d.layer_access(id,true))
            .or_else(||d.scoped_layers(scope).rev().find(|l|d.layer_access(l.id,true)).map(|l|l.id))
            .or_else(||d.scoped_layers(scope).next().map(|l|l.id)).ok_or("missing frame layers")?;
        self.set_layer_focus(layer);
        Ok(())
    }
    /// Read-only tool context, also available for host queries and diagnostics.
    pub fn read(&self,id:&str) -> ToolRead<'_> { ToolRead { fallback_paper:self.fallback_paper,paper_grid:self.paper_grid,profile:self.profile,authoring_context:self.authoring_context,quick_draw:self.quick_draw,spatial:Some(&self.spatial),input_precision:self.input_precision,screen_extent:self.screen_extent, document: &self.document, contributions: &self.contributions, view: self.view, selection: &self.selection, active_layer:self.active_layer,settings:self.settings.get(id).unwrap_or(&Value::Null),focus:self.focus.as_ref(),control_state:&self.control_state,selection_pivot:self.selection_pivot.as_ref(),clipboard:self.clipboard.as_ref(),clipboard_owner:Some(&self.clipboard_owner) } }
    pub fn take_requested_tool(&mut self)->Option<String>{self.requested_tool.take()}
    pub fn clipboard(&self)->Option<&ClipboardFragment>{self.clipboard.as_ref()}
    pub fn set_clipboard(&mut self,value:Option<ClipboardFragment>){self.clipboard=value;}
    pub fn print_regions(&self)->Result<Vec<[f64;4]>>{
        let mut regions=vec![];
        for layer in self.document.visible_layers(){
            for object in self.document.objects().iter().filter(|o|o.layer==layer.id){
                if let Some(provider)=self.contributions.objects.get(object.type_id.as_str()){
                    if let Some([x,y,w,h])=provider.0.print_region(object.schema,&object.payload)?{
                        let corners=[Point::new(x,y),Point::new(x+w,y),Point::new(x,y+h),Point::new(x+w,y+h)].map(|p|object.transform.apply(p));
                        let minx=corners.iter().map(|p|p.x).fold(f64::INFINITY,f64::min);
                        let miny=corners.iter().map(|p|p.y).fold(f64::INFINITY,f64::min);
                        let maxx=corners.iter().map(|p|p.x).fold(f64::NEG_INFINITY,f64::max);
                        let maxy=corners.iter().map(|p|p.y).fold(f64::NEG_INFINITY,f64::max);
                        let rect=[minx,miny,maxx-minx,maxy-miny];
                        if rect.iter().all(|v|v.is_finite())&&rect[2]>0.&&rect[3]>0.{regions.push(rect);}
                    }
                }
            }
        }
        Ok(regions)
    }
    fn reconcile_layer(&mut self) {
        let scope=self.document.layer_scope(self.active_layer);
        if self.document.layer(self.active_layer).is_none(){
            if let Some(&root)=self.recent_scope_layers.get(&None).filter(|&&id|self.document.layer_access(id,true)){
                self.active_layer=root;return;
            }
        }
        if !self.document.layer_access(self.active_layer,true){
            if let Some(l)=self.document.scoped_layers(scope).rev().find(|l|self.document.layer_access(l.id,true))
                .or_else(||self.document.scoped_layers(scope).next()){self.active_layer=l.id;}
        }
    }
    pub fn render(&self) -> Result<Scene> {render_document(&self.document,&self.contributions)}
    pub fn render_subset(&self,ids:&BTreeSet<u64>)->Result<Scene>{
        if ids.is_empty(){return Ok(Scene::default());}
        // Most frontend deltas touch one placement. Preserve stable
        // document paint order without rescanning all offscreen objects.
        if ids.len()<=16&&self.document.objects.len()>ids.len()*8{
            let d=&self.document;
            let order:BTreeMap<_,_>=d.visible_layers().enumerate().map(|(rank,l)|(l.id,rank)).collect();
            let mut selected=ids.iter().filter_map(|&id|{
                let index=d.object_position(id)?;
                let o=&d.objects[index];
                let rank=*order.get(&o.layer)?;
                (!o.geometry_unavailable).then_some((rank,index,o))
            }).collect::<Vec<_>>();
            selected.sort_unstable_by_key(|&(rank,index,_)|(rank,index));
            let mut scene=Scene::default();
            for (_,_,o) in selected{append_rendered_object(d,&self.contributions,o,&mut scene)?;}
            return Ok(scene);
        }
        render_filtered(&self.document,&self.contributions,Some(ids))
    }
    pub fn visible_objects(&self)->impl Iterator<Item=&Object>{
        self.document.visible_layers().flat_map(|l|self.document.objects().iter().filter(move|o|o.layer==l.id&&!o.geometry_unavailable))
    }
}
