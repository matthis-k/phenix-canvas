//! How the user works: view, precision, paper and the settings of each tool.
use super::*;

/// Immutable read context for asynchronous parameter illustration work.
/// Document clones retain persistent data, provider leases pin the exact
/// plugin revision, and all derived caches are private to the snapshot.
pub struct ParameterPreviewSnapshot{editor:Editor}

/// Outcome for hosts which can avoid rebuilding an unaffected scene.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub struct ParameterUpdate{pub changed:bool,pub refresh_scene:bool,pub document_changed:bool}

impl ParameterPreviewSnapshot{
    pub fn parameter_sweeps(&self,requests:&[SweepRequest])->Vec<Result<Option<ParameterSweep>>>{
        self.editor.parameter_sweeps(requests)
    }
    pub fn asset_bytes(&self,id:u64)->Option<&[u8]>{
        self.editor.document.asset(id).map(|a|a.bytes.as_ref())
    }
}

impl Editor {
    pub fn parameter_preview_snapshot(&self)->ParameterPreviewSnapshot{
        ParameterPreviewSnapshot{editor:Self{
            fallback_paper:self.fallback_paper,paper_grid:self.paper_grid, last_changes:None,spatial:spatial::SpatialCaches::default(),
            document_revision:self.document_revision,profile:self.profile,authoring_context:self.authoring_context,quick_draw:self.quick_draw,
            input_precision:self.input_precision,screen_extent:self.screen_extent,
            document:self.document.clone(),contributions:self.contributions.detached(),
            undo:vec![],redo:vec![],view:self.view,selection:self.selection.clone(),
            active_layer:self.active_layer,recent_scope_layers:self.recent_scope_layers.clone(),settings:self.settings.clone(),focus:self.focus.clone(),
            control_state:self.control_state.clone(),selection_pivot:self.selection_pivot.clone(),
            requested_tool:None,clipboard:self.clipboard.clone(),clipboard_owner:Arc::new(()),
        }}
    }
    pub fn view(&self) -> Viewport { self.view }
    pub fn quick_draw(&self)->bool{self.quick_draw}
    pub fn set_quick_draw(&mut self,enabled:bool){self.quick_draw=enabled;}
    pub fn interaction_profile(&self)->InteractionProfile{self.profile}
    /// Page changes replace an editor's document but keep the user's scope
    /// and authoring context for the current editing session.
    pub fn inherit_selection_preferences(&mut self,other:&Self){
        self.authoring_context=other.authoring_context;
        for tool in self.contributions.tools(){
            if tool.selection_editor(){
                let scope=other.settings.get(tool.id()).and_then(|s|s.get("scope")).cloned();
                if let Some(current)=self.settings.get_mut(tool.id()).and_then(Value::as_object_mut){
                    if let Some(scope)=scope{current.insert("scope".into(),scope);}else{current.remove("scope");}
                }else if let Some(scope)=scope{
                    self.settings.insert(tool.id().into(),serde_json::json!({"scope":scope}));
                }
            }
        }
    }
    pub fn input_precision(&self)->f64{self.input_precision}
    pub fn screen_extent(&self)->[f64;2]{self.screen_extent}
    /// Do not change capture policy in the middle of a multi-stage draft.
    /// No document revision, undo entry or tool setting is changed.
    pub fn set_interaction_profile(&mut self,profile:InteractionProfile)->Result<()>{
        if self.profile==profile{return Ok(());}
        for id in self.settings.keys(){
            if let Some(tool)=self.contributions.tools.get(id){
                if tool.0.interaction_status(&self.read(id))?.is_some_and(|status|status.pending){
                    return Err("finish or cancel the pending tool gesture before changing profile".into());
                }
            }
        }
        self.profile=profile;Ok(())
    }
    /// Screen-space control hit precision, not a change to geometry or ink.
    pub fn set_input_precision(&mut self,factor:f64)->Result<()>{
        if !factor.is_finite()||!(1. ..=2.).contains(&factor){return Err("invalid input precision factor".into());}
        self.input_precision=factor;Ok(())
    }
    /// Host-provided logical canvas size; presentation-only, not document state.
    pub fn set_screen_extent(&mut self,width:f64,height:f64)->Result<()>{
        if !width.is_finite()||!height.is_finite()||width<=0.||height<=0.{return Err("invalid screen extent".into());}
        self.screen_extent=[width,height];Ok(())
    }
    pub fn set_view(&mut self, view: Viewport) -> Result<()> { view.validate()?; self.view=view; Ok(()) }
    pub fn parameter_sweep(&self,id:&str,key:&str,values:&Value,viewport:SweepViewport)->Result<Option<ParameterSweep>>{
        viewport.validate()?;
        // Settings illustrations have their own reference camera, not the
        // document camera. Plugins still receive the requested widget extent.
        let mut context=self.read(id);
        context.view=Viewport::default();
        context.screen_extent=[viewport.width,viewport.height];
        self.contributions.tools.get(id).ok_or("unknown tool")?.0.parameter_sweep(&context,key,values,viewport)
    }
    /// Independent read-only requests share the editor revision. Bound
    /// worker count and preserve ordering; one unsupported property or
    /// failed plugin must not invalidate the other previews.
    pub fn parameter_sweeps(&self,requests:&[SweepRequest])->Vec<Result<Option<ParameterSweep>>>{
        let workers=std::thread::available_parallelism().map_or(1,|n|n.get()).min(4).min(requests.len());
        let run=|request:&SweepRequest|self.parameter_sweep(&request.tool,&request.key,&request.values,request.viewport);
        if workers<=1{return requests.iter().map(run).collect();}
        std::thread::scope(|scope|{
            let jobs:Vec<_>=requests.chunks(requests.len().div_ceil(workers)).map(|chunk|{
                (chunk.len(),scope.spawn(move ||chunk.iter().map(run).collect::<Vec<_>>()))
            }).collect();
            jobs.into_iter().flat_map(|(len,job)|job.join().unwrap_or_else(|_|(0..len).map(|_|Err("preview worker panicked".into())).collect())).collect()
        })
    }
    pub fn parameter_panel(&self,id:&str)->Result<Option<ParameterPanel>>{
        self.contributions.tools.get(id).ok_or("unknown tool")?.0.parameter_panel(&self.read(id))
    }
    pub fn radial_panel(&self,id:&str,panel:Option<&ParameterPanel>)->Result<Option<RadialPanel>>{
        let tool=&self.contributions.tools.get(id).ok_or("unknown tool")?.0;
        if !tool.surfaces().contains(&WHEEL_SURFACE) { return Ok(None); }
        match panel {
            Some(panel)=>tool.radial_layout(&self.read(id)).resolve(panel),
            None=>Ok(None),
        }
    }
    pub fn row_panel(&self,id:&str)->Result<Option<RowPanel>>{
        self.contributions.tools.get(id).ok_or("unknown tool")?.0.row_panel(&self.read(id))
    }
    /// Frontend paper preference used only to present non-authored overlays.
    /// The document's own paper takes precedence and is never mutated here.
    pub fn set_fallback_paper(&mut self,color:Color)->bool {
        if self.fallback_paper==color{return false;}
        self.fallback_paper=color;true
    }
    pub fn set_paper_grid(&mut self,grid:paper::PaperGrid){self.paper_grid=grid;}
    /// A page switch replaces the editor and clears transient gesture state.
    /// Keep a tool's chosen snap mode in this notebook session; the current
    /// sheet masks unsupported modes, without losing the choice on return.
    pub fn inherit_paper_snap_preferences(&mut self, from: &Self) {
        for (tool, settings) in &from.settings {
            if let Some(mode) = settings["style"]["snap_to_paper"].as_str() {
                self.settings.insert(tool.clone(), serde_json::json!({"style":{"snap_to_paper":mode}}));
            }
        }
    }
    pub fn update_parameter(&mut self,id:&str,key:&str,value:Value)->Result<ParameterUpdate>{
        let tool=self.contributions.tools.get(id).ok_or("unknown tool")?;
        let read=self.read(id);
        let panel=tool.0.parameter_panel(&read)?.ok_or("tool has no parameter panel")?;
        if !panel.values.as_object().is_some_and(|v|v.contains_key(key)){return Err("unknown tool parameter".into());}
        let mut edits=serde_json::Map::new();edits.insert(key.to_owned(),value);
        let patch=Value::Object(edits);
        if let Some(edit)=tool.0.parameter_settings_edit(&read,&patch)?{
            let changed=&edit.settings!=read.settings;
            if changed{
                if edit.settings.is_null(){self.settings.remove(id);}
                else{self.settings.insert(id.into(),edit.settings);}
            }
            return Ok(ParameterUpdate{changed,refresh_scene:changed&&edit.refresh_scene,document_changed:false});
        }
        let document_changed=self.apply(id,self.active_layer,serde_json::json!({"settings":patch}))?;
        Ok(ParameterUpdate{changed:true,refresh_scene:true,document_changed})
    }
}
