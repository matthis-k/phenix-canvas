//! Which menu opens for a pointer, a pen, a touch or a key.
use super::*;

impl Editor {
    pub fn context_menu(&self,id:&str,screen:Point)->Result<Option<ToolMenu>>{
        if !screen.x.is_finite()||!screen.y.is_finite(){return Err("invalid context point".into());}
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(None);};
        if self.control_at(id,self.view.to_document(screen))?.is_some(){return Ok(None);}
        tool.0.context_menu(&self.read(id),self.view.to_document(screen))
    }
    /// Resolve a hold to its contributing tool, independently of the
    /// active tool. Local menus have precedence; global providers opt in.
    pub fn routed_context_menu(&self,id:&str,screen:Point,global:bool)->Result<Option<RoutedMenu>>{
        if !screen.x.is_finite()||!screen.y.is_finite(){return Err("invalid context point".into());}
        if self.control_hit(id,screen)?{return Ok(None);}
        if let Some(menu)=self.context_menu(id,screen)?.filter(|m|!m.choices.is_empty()){
            let mut sections=vec![ContextSection{tool:id.into(),menu,open_settings:None}];
            self.append_selection_context(id,self.view.to_document(screen),&mut sections)?;
            return Ok(Some(RoutedMenu{sections}));
        }
        let mut sections=vec![];
        if global{
            for tool in self.contributions.tools().filter(|t|t.id()!=id&&t.global_context_menu()){
                if let Some(menu)=self.context_menu(tool.id(),screen)?.filter(|m|!m.choices.is_empty()){
                    sections.push(ContextSection{tool:tool.id().into(),menu,open_settings:None});
                }
            }
        }
        Ok((!sections.is_empty()).then_some(RoutedMenu{sections}))
    }
    pub fn hold_settings(&self,id:&str,screen:Point)->Result<Option<RoutedMenu>>{
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(None);};
        if !screen.x.is_finite()||!screen.y.is_finite(){return Err("invalid hold point".into());}
        let at=self.view.to_document(screen);
        Ok(tool.0.hold_settings(&self.read(id),at)?.map(|command|RoutedMenu{sections:vec![ContextSection{
            tool:id.into(),menu:ToolMenu{title:tool.0.label().into(),choices:vec![]},open_settings:Some(command),
        }]}))
    }
    /// Pen holds may target explicit settings, or invoke the active
    /// selection editor. Never divert an ordinary drawing stroke.
    pub fn pen_context_menu(&self,id:&str,screen:Point)->Result<Option<RoutedMenu>>{
        if let Some(settings)=self.hold_settings(id,screen)?{return Ok(Some(settings));}
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(None);};
        if !tool.0.selection_editor(){return Ok(None);}
        if !screen.x.is_finite()||!screen.y.is_finite(){return Err("invalid context point".into());}
        if construction::selection_handle_hit(&self.read(id),self.view.to_document(screen))?{return Ok(None);}
        self.routed_context_menu(id,screen,false)
    }
    pub fn keyboard_selection_context(&self,id:&str)->Result<Option<(Point,RoutedMenu)>>{
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(None);};
        if !tool.0.selection_editor()||self.selection.is_empty(){return Ok(None);}
        let at=group_frame(&self.read(id))?.map(|frame|self.view.to_screen(frame.pivot())).unwrap_or_else(||
            Point::new(self.screen_extent[0]/2.,self.screen_extent[1]/2.));
        Ok(self.explicit_selection_context(id,at)?.map(|menu|(at,menu)))
    }
    /// Context holds distinguish an actual handle from a tool merely
    /// declaring that it accepts finger input anywhere on the canvas.
    pub fn touch_context_menu(&self,id:&str,screen:Point)->Result<(bool,Option<RoutedMenu>)>{
        if !screen.x.is_finite()||!screen.y.is_finite(){return Err("invalid context point".into());}
        if self.control_hit(id,screen)?{
            // A stationary finger can hold on a selection handle, but a
            // drag still edits it. Other tools keep their control precedence.
            let menu=self.explicit_selection_context(id,screen)?;
            return Ok((menu.is_none(),menu));
        }
        Ok((false,self.routed_context_menu(id,screen,true)?))
    }
    fn explicit_selection_context(&self,id:&str,screen:Point)->Result<Option<RoutedMenu>>{
        if !screen.x.is_finite()||!screen.y.is_finite(){return Err("invalid context point".into());}
        let Some(tool)=self.contributions.tools.get(id)else{return Ok(None);};
        if !tool.0.selection_editor()||self.selection.is_empty(){return Ok(None);}
        let ctx=self.read(id);
        let Some(menu)=tool.0.selection_context_menu(&ctx,self.view.to_document(screen))?.filter(|m|!m.choices.is_empty())else{return Ok(None);};
        let mut sections=vec![ContextSection{tool:id.into(),menu,open_settings:None}];
        self.append_selection_context(id,self.view.to_document(screen),&mut sections)?;
        Ok(Some(RoutedMenu{sections}))
    }
    /// Add declared tools' selection-specific actions without displacing
    /// the editor's local menu or admitting unrelated global context.
    fn append_selection_context(&self,id:&str,at:Point,sections:&mut Vec<ContextSection>)->Result<()> {
        if self.selection.is_empty()||!self.contributions.tools.get(id).is_some_and(|t|t.0.selection_editor()){
            return Ok(());
        }
        for tool in self.contributions.tools().filter(|t|t.id()!=id&&!t.selection_editor()&&t.global_context_menu()){
            if let Some(menu)=tool.selection_context_menu(&self.read(tool.id()),at)?.filter(|m|!m.choices.is_empty()){
                sections.push(ContextSection{tool:tool.id().into(),menu,open_settings:None});
            }
        }
        Ok(())
    }
    pub fn menu(&self,id:&str)->Result<Option<ToolMenu>>{
        self.contributions.tools.get(id).ok_or("unknown tool")?.0.menu(&self.read(id))
    }
}
