//! One gesture of a tool, as a preview or as an atomic edit.
use super::*;

impl Editor {
    fn scope_tap(&mut self,id:&str,at:Point)->Result<bool>{
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(false);};
        if !tool.0.selection_editor()||tool.0.interaction_status(&self.read(id))?.is_some_and(|s|s.pending){
            return Ok(false);
        }
        let d=&self.document;
        if !d.layers.iter().any(|l|l.frame.is_some()){return Ok(false);}
        let scope=d.layer_scope(self.active_layer);
        let mut target=None;
        'scope_hit: for layer in d.scoped_layers(scope).rev().filter(|l|d.layer_access(l.id,true)){
            for o in d.objects().iter().rev().filter(|o|o.layer==layer.id&&d.is_layer_scope(o.id)){
                let Some(provider)=self.contributions.objects.get(&o.type_id)else{continue;};
                let Some([l,t,r,b])=provider.0.paint_bounds(o.schema,&o.payload)?else{continue;};
                let Some(inv)=o.transform.inverse()else{continue;};
                let p=inv.apply(at);let tol=7./self.view.scale;
                if p.x>=l-tol&&p.x<=r+tol&&p.y>=t-tol&&p.y<=b+tol
                    &&[p.x-l,r-p.x,p.y-t,b-p.y].into_iter().any(|v|v.abs()<=tol){
                    target=Some(o.id);
                    break 'scope_hit;
                }
            }
        }
        if let Some(id)=target{
            self.focus_frame_layers(Some(id))?;
            return Ok(true);
        }
        if let Some(o)=scope.and_then(|scope|d.object(scope)){
            if let Some(provider)=self.contributions.objects.get(&o.type_id){
                if let (Some([l,t,r,b]),Some(inv))=(provider.0.paint_bounds(o.schema,&o.payload)?,o.transform.inverse()){
                    let p=inv.apply(at);
                    if p.x<l||p.x>r||p.y<t||p.y>b{
                        // Tap outside leaves the editing context, never moves
                        // or selects artwork on the same input.
                        self.focus_frame_layers(None)?;
                        return Ok(true);
                    }
                }
            }
        }
        Ok(false)
    }
    pub fn apply(&mut self, id: &str, layer: u64, input: Value) -> Result<bool> {
        let edit_selection=self.contributions.tools.get(id).is_some_and(|t|t.0.edit_selection_after_action());
        let before_selection=edit_selection.then(||self.selection.clone());
        let changed=self.apply_transaction(id,layer,None,|tool,ctx|tool.apply(ctx,input))?;
        if edit_selection&&!self.selection.is_empty()&&(changed||before_selection.as_ref().is_some_and(|before|before!=&self.selection)){
            self.requested_tool=self.contributions.tools().find(|t|t.selection_editor()&&t.gesture().is_some()).map(|t|t.id().to_owned());
        }
        Ok(changed)
    }
    fn apply_transaction(&mut self,id:&str,layer:u64,origin:Option<Point>,edit:impl FnOnce(&dyn Tool,&mut ToolContext<'_>)->Result<()>)->Result<bool>{
        let tool = self.contributions.tools.get(id).ok_or("unknown tool")?;
        let mut next = self.document.clone();
        next.objects.begin();
        let mut view = self.view;
        let mut selection = self.selection.clone();
        let mut active_layer=self.active_layer;
        let mut settings=self.settings.get(id).cloned().unwrap_or(Value::Null);
        let mut focus=self.focus.clone();
        let mut control_state=self.control_state.clone();
        let mut clipboard=self.clipboard.clone();
        edit(tool.0.as_ref(),&mut ToolContext { initial_spatial:Some(&self.spatial),gesture_origin:origin, fallback_paper:self.fallback_paper,paper_grid:self.paper_grid,profile:self.profile,authoring_context:self.authoring_context,quick_draw:self.quick_draw,input_precision:self.input_precision,screen_extent:self.screen_extent, document: &mut next, contributions: &self.contributions, layer, view: &mut view, selection: &mut selection, active_layer:&mut active_layer,settings:&mut settings,focus:&mut focus,control_state:&mut control_state,selection_pivot:self.selection_pivot.as_ref(),clipboard:&mut clipboard,clipboard_owner:Some(&self.clipboard_owner) })?;
        // Pure viewport/selection/settings operations do not change the
        // already-validated document. Avoid attachment scans, envelope
        // validation and provider lookups in these frequent transactions.
        let document_changed=!next.same_snapshot(&self.document);
        let append=if document_changed{
            let independent=self.document.independent_append_start(&next);
            if let Some(start)=independent.filter(|&start|{
                // A gesture starting inside a container can attach this
                // suffix and resize other members, so use general reconciliation.
                !next.objects.suffix(start).iter().any(|o|o.layer==layer)||
                    origin.is_none()
            }){
                Some(start)
            }else if let (Some(start),Some(at))=(independent,origin){
                (self.spatial.containers.slot_at(&self.contributions,&self.document,at,layer)?.is_none()).then_some(start)
            }else{None}
        }else{None};
        if let Some(start)=append{
            let scope=self.document.layer_scope(self.active_layer);
            for o in next.objects.suffix(start){
                if next.layer_scope(o.layer)!=scope{return Err("creation targets a different frame".into());}
                // Prior object, layer and resource IDs are all below old
                // next_id; the sequential suffix proves new IDs unique.
                next.validate_object_envelope(o,next.layer(o.layer).is_some(),true)?;
                if let Some(provider)=self.contributions.objects.get(&o.type_id){provider.0.validate(o.schema,&o.payload)?;}
            }
        }else if document_changed{
            self.document.validate_scoped_edit(&next,self.document.layer_scope(self.active_layer))?;
            reconcile_layout(&self.contributions,&self.document,&mut next,origin,layer)?;
            reconcile_geometry_bindings(&self.contributions,&self.document,&mut next)?;
            self.contributions.validate_changes(&next,Some(&self.document))?;
        }
        view.validate()?;
        let edit_scope=next.layer_scope(active_layer);
        if edit_scope!=self.document.layer_scope(self.active_layer)&&next.layer(active_layer).is_some(){
            if let Some(&remembered)=self.recent_scope_layers.get(&edit_scope)
                .filter(|&&id|next.layer_scope(id)==edit_scope&&next.layer_access(id,true)){
                active_layer=remembered;
            }
        }
        selection.retain(|id|next.editable_object(*id).is_some_and(|o|next.layer_scope(o.layer)==edit_scope));
        let changed = document_changed && !next.same_snapshot(&self.document);
        let previous_scope=self.document.layer_scope(self.active_layer);
        let previous_layer=self.active_layer;
        if let Some(start)=append{
            let changes=DocumentChanges::appended(&next,start,self.document_revision,self.document_revision.wrapping_add(1));
            self.publish_document(next,changes);
        }else if changed {self.commit_document(next);}
        if previous_scope!=edit_scope{self.recent_scope_layers.insert(previous_scope,previous_layer);}
        self.view = view;
        if self.selection!=selection{self.selection_pivot=None;}
        self.selection = selection;
        self.focus=focus.filter(|f|self.selection.contains(&f.parent)&&self.document.object(f.parent).is_some());
        control_state.retain(|id,_|self.selection.contains(id));
        self.control_state=control_state;
        self.clipboard=clipboard;
        self.active_layer=active_layer;
        if settings.is_null(){self.settings.remove(id);}else{self.settings.insert(id.into(),settings);}
        self.reconcile_layer();
        Ok(changed)
    }
    pub fn validate_gesture_settings(&self,id:&str,patch:&Value)->Result<()>{
        if patch.is_null(){return Ok(());}
        if !patch.is_object(){return Err("invalid temporary gesture settings".into());}
        let tool=self.contributions.tools.get(id).ok_or("unknown tool")?;
        tool.0.validate_gesture_settings(&self.read(id),patch)
    }
    /// Scope invocation parameters across preview or commit, restoring the
    /// original values even on error or unwind. Unrelated tool state changes
    /// survive; a gesture cannot persist edits to the overridden keys.
    pub fn with_gesture_settings<T>(&mut self,id:&str,patch:&Value,run:impl FnOnce(&mut Self)->Result<T>)->Result<T>{
        if patch.is_null(){return run(self);}
        self.validate_gesture_settings(id,patch)?;
        let patch=patch.as_object().ok_or("invalid temporary gesture settings")?;
        if patch.is_empty(){return run(self);}
        let original=self.settings.get(id).cloned();
        if original.as_ref().is_some_and(|v|!v.is_object()){return Err("temporary settings require a flat object".into());}
        let mut effective=original.as_ref().and_then(Value::as_object).cloned().unwrap_or_default();
        effective.extend(patch.clone());
        self.settings.insert(id.into(),Value::Object(effective));
        let result=std::panic::catch_unwind(std::panic::AssertUnwindSafe(||run(self)));
        let mut after=self.settings.remove(id).and_then(|v|v.as_object().cloned()).unwrap_or_default();
        for key in patch.keys(){
            if let Some(value)=original.as_ref().and_then(|v|v.get(key)){after.insert(key.clone(),value.clone());}
            else{after.remove(key);}
        }
        if !after.is_empty()||original.is_some(){self.settings.insert(id.into(),Value::Object(after));}
        match result{Ok(r)=>r,Err(p)=>std::panic::resume_unwind(p)}
    }
    pub fn apply_gesture(&mut self,id:&str,layer:u64,samples:&[PointerSample])->Result<bool>{self.apply_gesture_incremental(id,layer,samples,None)}
    /// Previous preview state is valid only for the exact prefix of the
    /// current gesture and an unchanged document/viewport.
    pub fn apply_gesture_incremental(&mut self,id:&str,layer:u64,samples:&[PointerSample],previous:Option<&PreviewHistory>)->Result<bool>{
        let (a,b)=gesture_points(samples,&self.read(id))?;
        if let Some(pivot)=self.pivot_drag(id,a,b)?{
            self.selection_pivot=Some(pivot);
            return Ok(false);
        }
        if let Some(hit)=self.control_at(id,a)?{
            let command=hit.command(a,b,self.view);
            if let Some(command)=command{
                return self.apply_transaction(id,layer,None,|_,ctx|apply_control(ctx,&hit,command));
            }
            return Ok(false);
        }
        if (b.x-a.x).hypot(b.y-a.y)*self.view.scale<=3.&&self.scope_tap(id,a)?{return Ok(false);}
        let Some(input) = self.contributions.gesture(id).ok_or("unknown gesture tool")?.commit_input(samples,&self.read(id),previous)? else{return Ok(false);};
        self.apply_transaction(id,layer,Some(a),|tool,ctx|tool.apply(ctx,input))
    }
    pub fn contact_preview(&self,id:&str,samples:&[PointerSample],previous:Option<&PreviewHistory>)->Result<Option<GesturePreview>>{
        let (a,_)=gesture_points(samples,&self.read(id))?;
        if self.pivot_drag(id,a,a)?.is_some()||self.control_at(id,a)?.is_some(){return Ok(None);}
        let read=self.read(id);
        let mut result=self.contributions.gesture(id).ok_or("unknown gesture tool")?.contact_preview(&read,samples,previous)?;
        if let Some(preview)=result.as_mut(){
            self.restore_preview_references(id,&read,preview)?;
        }
        Ok(result)
    }
    fn restore_preview_references(&self,id:&str,read:&ToolRead<'_>,preview:&mut GesturePreview)->Result<()>{
        if !preview.replace_overlay{return Ok(());}
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(());};
        if !tool.0.selection_reference_overlay()||!read.selection_references_visible(tool.0.selection_scope(read))?{
            return Ok(());
        }
        // Both preview backends replace the overlay. Keep surviving guides,
        // but do not paint old paths for erased or explicitly redrawn references.
        let mut excluded=preview.hidden_objects.clone();
        excluded.extend(preview.reference_overrides.iter().copied());
        let mut refs=vec![];
        read.reference_overlay_transformed(&mut refs,&excluded,&preview.object_transforms)?;
        refs.append(&mut preview.paths);
        preview.paths=refs;
        Ok(())
    }
    pub fn preview(&self,id:&str,samples:&[PointerSample])->Result<GesturePreview>{self.preview_incremental(id,samples,None)}
    pub fn preview_incremental(&self,id:&str,samples:&[PointerSample],previous:Option<&PreviewHistory>)->Result<GesturePreview>{
        let (a,b)=gesture_points(samples,&self.read(id))?;
        if let Some(pivot)=self.pivot_drag(id,a,b)?{
            let mut read=self.read(id);read.selection_pivot=Some(&pivot);
            let mut p=GesturePreview::new(self.view);p.replace_overlay=true;
            p.paths=self.overlay_for(id,&read)?;
            return Ok(p);
        }
        let read=self.read(id);
        if let Some(hit)=self.control_at(id,a)?{
            let mut result=GesturePreview::new(self.view);
            if hit.previews() {
              if let Some(command)=hit.command(a,b,self.view){
                let mut next=self.document.clone();let mut view=self.view;let mut selection=self.selection.clone();
                let mut active_layer=self.active_layer;let mut settings=self.settings.get(id).cloned().unwrap_or(Value::Null);let mut focus=self.focus.clone();let mut control_state=self.control_state.clone();let mut clipboard=self.clipboard.clone();
                if apply_control(&mut ToolContext{initial_spatial:None,gesture_origin:None,fallback_paper:self.fallback_paper,paper_grid:self.paper_grid,profile:self.profile,authoring_context:self.authoring_context,quick_draw:self.quick_draw,input_precision:self.input_precision,screen_extent:self.screen_extent,document:&mut next,contributions:&self.contributions,layer:self.active_layer,view:&mut view,selection:&mut selection,active_layer:&mut active_layer,settings:&mut settings,focus:&mut focus,control_state:&mut control_state,selection_pivot:self.selection_pivot.as_ref(),clipboard:&mut clipboard,clipboard_owner:Some(&self.clipboard_owner)},&hit,command).is_ok()
                    && reconcile_layout(&self.contributions,&self.document,&mut next,None,self.active_layer).is_ok()
                    && reconcile_geometry_bindings(&self.contributions,&self.document,&mut next).is_ok(){
                    // Render only changed groups. Unchanged objects stay in
                    // the host's retained scene throughout the control drag.
                    let changes=DocumentChanges::between(&self.document,&next,0,0);
                    let changed=changes.render_ids();
                    result.hidden_objects.extend(changes.objects.iter().filter(|(_,c)|c.before.is_some()&&c.render_changed()).map(|(id,_)|*id));
                    let scene=render_filtered(&next,&self.contributions,Some(&changed))?;
                    result.groups=scene.groups.into_iter().map(|(t,p,_)|(t,p)).collect();
                    result.replace_overlay=true;
                    let read=ToolRead{fallback_paper:self.fallback_paper,paper_grid:self.paper_grid,profile:self.profile,authoring_context:self.authoring_context,quick_draw:self.quick_draw,spatial:None,input_precision:self.input_precision,screen_extent:self.screen_extent,document:&next,contributions:&self.contributions,view,selection:&selection,active_layer,settings:&settings,focus:focus.as_ref(),control_state:&control_state,selection_pivot:self.selection_pivot.as_ref(),clipboard:clipboard.as_ref(),clipboard_owner:Some(&self.clipboard_owner)};
                    // Tool overlays may include geometry-relative affordances
                    // (for example ports on the resized container).
                    result.paths=self.overlay_for(id,&read)?;
                    draw_hover(&read,b,&mut result.paths)?;
                }
              }
            }
            return Ok(result);
        }
        let gesture = self.contributions.gesture(id).ok_or("unknown gesture tool")?;
        let mut result=gesture.preview_samples(&self.read(id),samples,previous)?;
        let scope_moves=result.object_transforms.iter().filter(|(id,_)|self.document.is_layer_scope(**id))
            .map(|(&id,&t)|(id,t)).collect::<Vec<_>>();
        for (frame,transform) in scope_moves{
            if let Some(base)=self.document.object(frame).and_then(|o|o.transform.inverse()){
                for id in self.document.frame_descendants(frame){
                    if let Some(o)=self.document.object(id){
                        result.object_transforms.insert(id,o.transform.then(base).then(transform));
                    }
                }
            }
        }
        // Moving a container previews the same transform for its descendants.
        if !result.object_transforms.is_empty(){for o in self.document.objects(){
            if let Some(a)=&o.attachment{
                if let Some(t)=result.object_transforms.get(&a.parent).copied(){
                    if let Some(parent)=self.document.object(a.parent){
                        if let Some(inv)=parent.transform.inverse(){result.object_transforms.insert(o.id,o.transform.then(inv).then(t));}
                    }
                }
            }
        }
        }
        preview_geometry_transforms(&self.contributions,&self.document,&mut result,self.screen_extent,self.fallback_paper)?;
        self.restore_preview_references(id,&read,&mut result)?;
        result.view.validate()?;
        Ok(result)
    }
}
