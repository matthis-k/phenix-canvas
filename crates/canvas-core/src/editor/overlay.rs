//! What is drawn on top of the page while a tool is active.
use super::*;

impl Editor {
    pub fn interaction_prompt(&self,id:&str)->Result<Option<InlineTextPrompt>>{
        match self.contributions.tools.get(id){Some(t)=>t.0.interaction_prompt(&self.read(id)),None=>Ok(None)}
    }
    pub fn interaction_status(&self,id:&str)->Result<Option<InteractionStatus>>{
        match self.contributions.tools.get(id){Some(t)=>t.0.interaction_status(&self.read(id)),None=>Ok(None)}
    }
    pub fn overlay(&self, id: &str) -> Result<Vec<Primitive>> {
        self.overlay_for(id,&self.read(id))
    }
    pub(crate) fn overlay_for(&self,id:&str,read:&ToolRead<'_>)->Result<Vec<Primitive>>{
        let mut out = vec![];
        if let Some(tool) = self.contributions.tools.get(id) {
            if tool.0.selection_reference_overlay()&&read.selection_references_visible(tool.0.selection_scope(read))?{
                read.reference_overlay(&mut out)?;
            }
            tool.0.overlay(read, &mut out)?;
        }
        if self.controls_enabled(id){draw_controls(read,&mut out)?;}
        if let Some(frame)=read.document.layer_scope(read.active_layer).and_then(|id|read.document.object(id)){
            if let Some(provider)=self.contributions.objects.get(&frame.type_id){
                if let Some([l,t,r,b])=provider.0.paint_bounds(frame.schema,&frame.payload)?{
                    let mut points=[Point::new(l,t),Point::new(r,t),Point::new(r,b),Point::new(l,b)]
                        .into_iter().map(|p|frame.transform.apply(p));
                    let mut path=vec![PathCommand::Move(points.next().unwrap())];
                    path.extend(points.map(PathCommand::Line));path.push(PathCommand::Close);
                    out.push(Primitive::Path{commands:path,fill:None,stroke:Some(Stroke{color:Color(97,153,232),
                        width:2./read.view.scale,opacity:0.91})});
                }
            }
        }
        Ok(out)
    }
    pub(crate) fn pivot_drag(&self,id:&str,a:Point,b:Point)->Result<Option<SelectionPivot>>{
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(None);};
        let read=self.read(id);
        let Some(frame)=tool.0.selection_pivot_frame(&read)?else{return Ok(None);};
        let pivot=selection_pivot_drag(&read,frame,a,b)?;
        // A visible semantic handle takes precedence over a coincident pivot ring.
        if pivot.is_some()&&(construction::selection_handle_hit(&read,a)?||self.control_at(id,a)?.is_some()){
            return Ok(None);
        }
        Ok(pivot)
    }
    fn controls_enabled(&self,id:&str)->bool{
        self.contributions.tools.get(id).is_some_and(|t|t.0.object_controls())
    }
    pub(crate) fn control_at(&self,id:&str,at:Point)->Result<Option<ControlHit>>{
        if !self.controls_enabled(id){return Ok(None);}
        control_at(&self.read(id),at)
    }
    /// Pointer coordinates are screen-space, just like gesture samples.
    pub fn control_hit(&self,id:&str,screen:Point)->Result<bool>{
        let at=self.view.to_document(screen);
        Ok(self.pivot_drag(id,at,at)?.is_some()||self.control_at(id,at)?.is_some())
    }
    /// A host may route finger contact to an explicit editing affordance or
    /// tool-defined interaction region instead of the navigation gesture.
    pub fn touch_target(&self,id:&str,screen:Point)->Result<bool>{
        if self.control_hit(id,screen)?{return Ok(true);}
        match self.contributions.tools.get(id){
            Some(t)=>t.0.touch_target(&self.read(id),self.view.to_document(screen)),
            None=>Ok(false),
        }
    }
    /// Hover is presentation-only. No document snapshot, undo or tool state.
    pub fn hover_overlay(&self,id:&str,screen:Point)->Result<Vec<Primitive>>{
        self.hover_sample(id,PointerSample::new(screen,0.))
    }
    pub fn hover_sample(&self,id:&str,sample:PointerSample)->Result<Vec<Primitive>>{
        sample.validate()?;
        let sample=self.view.document_sample(sample);
        let mut out=vec![];
        if self.controls_enabled(id){draw_hover(&self.read(id),sample.position,&mut out)?;}
        if let Some(tool)=self.contributions.tools.get(id){tool.0.pointer_hover(&self.read(id),sample,&mut out)?;}
        Ok(out)
    }
}
