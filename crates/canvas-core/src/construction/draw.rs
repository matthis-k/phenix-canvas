//! How references, relations and an adjusted shape are shown.
use super::*;
// Reference selection uses its semantic shape, including view-clipped
// infinite curves. No shape-specific bounding-box or hit-test policy.
pub(crate) fn highlight_reference(ctx:&ToolRead<'_>,o:&Object,color:Color,width:f64,out:&mut Vec<Primitive>)->Result<bool>{
    if o.geometry_unavailable{return Ok(false);}
    let Some(provider)=provider(ctx,o)else{return Ok(false);};
    let ink=crate::construction_ink::ConstructionInk::from_document(ctx.document,ctx.fallback_paper);
    if provider.reference_only(){
        if let Some(at)=crate::geometry::point_reference(provider,o,o.transform)?{
            ink.point(at,ctx.view,o.intersection.is_some(),out);
            return Ok(true);
        }
    }
    let Some(mut paths)=reference_world_paths(provider,o.schema,&o.payload,o.transform,ctx.view,ctx.screen_extent,1.)?else{return Ok(false);};
    for path in &mut paths{
        if let Primitive::Path{stroke:Some(stroke),..}=path{
            stroke.color=color;stroke.width=width/ctx.view.scale;
        }
    }
    out.extend(paths);Ok(true)
}
fn draw_point_links(ctx:&ToolRead<'_>,point:&Object,out:&mut Vec<Primitive>)->Result<()> {
    let ink=crate::construction_ink::ConstructionInk::from_document(ctx.document,ctx.fallback_paper);
    let color=ink.linked;
    let visible=|id|ctx.document.object(id).filter(|o|!o.geometry_unavailable&&
        ctx.document.layers().iter().any(|l|l.id==o.layer&&l.visible));
    let mut featured=BTreeSet::new();
    if let Some(intersection)=&point.intersection{
        for source in &intersection.curves{
            if visible(source.object_id).is_some()&&featured.insert((source.object_id,source.feature.as_str())){
                crate::geometry::draw_constraint_locus(ctx,source.object_id,&source.feature,color,out)?;
            }
        }
    }
    for source in point.geometry_bindings.values().filter(|source|!source.feature.coordinate.is_null()){
        if visible(source.object_id).is_some()&&featured.insert((source.object_id,source.feature.feature.as_str())){
            crate::geometry::draw_constraint_locus(ctx,source.object_id,&source.feature.feature,color,out)?;
        }
    }

    let mut ids:BTreeSet<_>=point.geometry_sources().collect();
    if let Some(caches)=ctx.spatial{
        ids.extend(caches.geometry_dependents.of(ctx.document,point.id));
    }else{
        ids.extend(ctx.document.objects().iter().filter(|o|o.geometry_sources().any(|id|id==point.id)).map(|o|o.id));
    }
    for id in ids{
        if featured.iter().any(|(source,_)|*source==id){continue;}
        let Some(object)=visible(id) else { continue; };
        let Some(provider)=provider(ctx,object) else { continue; };
        if let Some(p)=crate::geometry::point_reference(provider,object,object.transform)?{
            ink.link_ring(p,ctx.view,out);
        }else if let Some(paths)=crate::geometry::reference_object_paths(provider,object,object.transform,ctx.view,
            ctx.screen_extent,0.82,ink)?{
            out.extend(paths.into_iter().map(|mut path|{
                if let Primitive::Path{stroke:Some(stroke),..}=&mut path{
                    stroke.color=color;stroke.width=2.5/ctx.view.scale;
                }
                path
            }));
        }
    }
    Ok(())
}

impl ToolRead<'_> {
    /// Inspect a saved point without changing the selection or snap state.
    /// The caller decides when construction geometry is visible.
    pub fn draw_point_link_hover(&self,at:Point,out:&mut Vec<Primitive>)->Result<bool>{
        let r=self.control_tolerance(8.);
        let mut nearest=None;
        for object in self.semantic_candidates([at.x-r,at.y-r,at.x+r,at.y+r]){
            let Some(provider)=provider(self,object).filter(|p|p.reference_only()) else {continue;};
            let Some(p)=crate::geometry::point_reference(provider,object,object.transform)? else {continue;};
            let d=dist(at,p);
            if d<=r&&nearest.as_ref().is_none_or(|(old,previous,_):&(f64,&Object,Point)|
                d<*old||(d==*old&&object.id<previous.id)){
                nearest=Some((d,object,p));
            }
        }
        let Some((_,object,p))=nearest else {return Ok(false);};
        // An explicitly selected point stays the focus. Mixing its links
        // with another point's hover links would make the amber ambiguous.
        if self.selection.len()==1&&self.selection.iter().any(|id|
            self.document.editable_object(*id).and_then(|o|provider(self,o))
                .and_then(|p|p.geometry()).and_then(|g|g.independent_point_handle()).is_some()){
            return Ok(true);
        }
        draw_point_links(self,object,out)?;
        let ink=crate::construction_ink::ConstructionInk::from_document(self.document,self.fallback_paper);
        ink.point(p,self.view,object.intersection.is_some(),out);
        ink.selection_ring(p,self.view,out);
        Ok(true)
    }
}

/// Draw provisional selection membership using the same semantic shape
/// as the committed single-object adjustment overlay. Artwork keeps its
/// selected frame; construction references use their actual visible path.
pub fn draw_selection_outline(ctx:&ToolRead<'_>,o:&Object,out:&mut Vec<Primitive>)->Result<()>{
    if let Some(provider)=provider(ctx,o).filter(|p|p.reference_only()){
        if let Some(p)=crate::geometry::point_reference(provider,o,o.transform)?{
            draw_point_links(ctx,o,out)?;
            let ink=crate::construction_ink::ConstructionInk::from_document(ctx.document,ctx.fallback_paper);
            ink.point(p,ctx.view,o.intersection.is_some(),out);
            ink.selection_ring(p,ctx.view,out);
            return Ok(());
        }
    }
    if !highlight_reference(ctx,o,ctx.construction_accent(),3.,out)?{
        if let Some(frame)=object_frame(ctx,o)?{frame.draw_outline(ctx.view,out);}
    }
    Ok(())
}
fn draw_adjustment(ctx:&ToolRead<'_>,o:&Object,frame:SelectionFrame,out:&mut Vec<Primitive>)->Result<()>{
    let ink=crate::construction_ink::ConstructionInk::from_document(ctx.document,ctx.fallback_paper);
    let blue=ink.blue;
    if let Some(provider)=provider(ctx,o){
        if let Some(at)=crate::geometry::point_reference(provider,o,o.transform)? {
            draw_point_links(ctx,o,out)?;
            let label=if o.intersection.is_some() {
                ink.selection_ring(at,ctx.view,out);
                None
            } else if let Some(binding)=provider.geometry().and_then(|g|g.independent_point_handle())
                        .and_then(|key|o.geometry_bindings.get(key)) {
                ink.selection_ring(at,ctx.view,out);
                if binding.feature.coordinate.is_null(){
                    Some("Follows an anchor")
                }else {
                    if let Some(tangent)=crate::geometry::binding_tangent(ctx,binding,at)?{
                        ink.slide(at,tangent,ctx.view,out);
                    }
                    Some("Move along guide")
                }
            }else{
                // Free points have a position handle, not a rotation frame.
                for h in handle_positions(ctx,o)?{crate::layout::draw_control_at(&h,o.transform.apply(h.position),ctx.view,out);}
                None
            };
            ink.point(at,ctx.view,o.intersection.is_some(),out);
            if let Some(text)=label{
                let p=ctx.view.to_screen(at);
                // Host labels are centered; leave room for the point and the pen.
                let half=(text.len() as f64)*3.1+4.;
                let offset=half+15.;
                let side=if p.x+offset+half>ctx.screen_extent[0]{-1.}else{1.};
                let center=(p.x+side*offset).max(half).min((ctx.screen_extent[0]-half).max(half));
                let position=ctx.view.to_document(Point::new(center,(p.y-14.).max(9.)));
                // OverlayLabel hosts already supply a light badge, even on dark paper.
                out.push(Primitive::OverlayLabel{position,text:text.into(),size:11./ctx.view.scale,color:Color(29,65,123)});
            }
            return Ok(());
        }
    }
    if !highlight_reference(ctx,o,blue,3.,out)?{
        frame.draw(ctx.view,out);
        draw_selection_pivot(rotation_pivot_for(ctx,frame,Some(o)),ctx.view,out);
    }else{
        // Keep the existing rotation affordance until dedicated rotation
        // tool routing is introduced, but omit the rectangle.
        let rotate=frame.rotation_handle(ctx.view);
        out.push(dot(rotate,ctx.view,Color(223,153,68)));
        draw_selection_pivot(rotation_pivot_for(ctx,frame,Some(o)),ctx.view,out);
    }
    if let Some(edit)=provider(ctx,o).and_then(|p|p.editing()){
        for (a,b) in edit.method_guides(o.schema,&o.payload,o.construction.as_ref())?{
            let a=o.transform.apply(a);let b=o.transform.apply(b);let len=dist(a,b);
            let dash=5./ctx.view.scale;
            let count=(len/dash).ceil().min(2048.) as usize;
            if len>0.&&count>0{
                let mut commands=vec![];
                for i in (0..count).step_by(2){
                    let at=|t:f64|Point::new(a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t);
                    commands.push(PathCommand::Move(at(i as f64/count as f64)));
                    commands.push(PathCommand::Line(at((i+1).min(count) as f64/count as f64)));
                }
                out.push(stroke(blue,1./ctx.view.scale,commands));
            }
        }
    }
    for h in handle_positions(ctx,o)?{crate::layout::draw_control_at(&h,o.transform.apply(h.position),ctx.view,out);}
    Ok(())
}
pub fn adjustment_overlay(ctx:&ToolRead<'_>,id:u64,out:&mut Vec<Primitive>)->Result<()>{
    if let Some(o)=editable(ctx,id){if let Some(frame)=object_frame(ctx,o)?{draw_adjustment(ctx,o,frame,out)?;}}
    Ok(())
}
pub fn preview_adjustment(ctx:&ToolRead<'_>,edit:&Adjustment)->Result<GesturePreview>{
    preview_adjustment_with_references(ctx,edit,false)
}
pub(crate) fn preview_adjustment_with_references(ctx:&ToolRead<'_>,edit:&Adjustment,show_references:bool)->Result<GesturePreview>{
    let mut p=GesturePreview::new(ctx.view);p.replace_overlay=true;
    if geometry_edit_relevant(ctx.document,&BTreeSet::from([edit.id])){
        let mut next=ctx.document.clone();
        apply_geometry_adjustment(ctx.contributions,&mut next,edit)?;
        reconcile_layout(ctx.contributions,ctx.document,&mut next,None,ctx.active_layer)?;
        reconcile_geometry_bindings(ctx.contributions,ctx.document,&mut next)?;
        preview_geometry_delta(ctx.contributions,ctx.document,&next,&mut p,true,ctx.screen_extent,ctx.fallback_paper)?;
        let read=ToolRead{fallback_paper:ctx.fallback_paper,paper_grid:ctx.paper_grid,profile:ctx.profile,authoring_context:ctx.authoring_context,quick_draw:ctx.quick_draw,spatial:None,input_precision:ctx.input_precision,screen_extent:ctx.screen_extent,document:&next,contributions:ctx.contributions,view:ctx.view,selection:ctx.selection,active_layer:ctx.active_layer,settings:ctx.settings,focus:ctx.focus,control_state:ctx.control_state,selection_pivot:ctx.selection_pivot,clipboard:ctx.clipboard,clipboard_owner:ctx.clipboard_owner};
        if show_references{
            // The delta already includes the proposed paths of hidden
            // (replaced) objects; use the reconciled document for the rest.
            let mut retained=vec![];
            read.reference_overlay_except(&mut retained,&p.hidden_objects)?;
            retained.append(&mut p.paths);p.paths=retained;
        }
        if let Some(o)=next.object(edit.id){if let Some(frame)=object_frame(&read,o)?{draw_adjustment(&read,o,frame,&mut p.paths)?;}}
        return Ok(p);
    }
    let mut o=editable(ctx,edit.id).ok_or("object not editable")?.clone();
    o.transform=edit.transform;
    if let Some(payload)=&edit.payload{
        o.payload=std::sync::Arc::new(payload.clone());
        let provider=provider(ctx,&o).ok_or("missing provider")?;
        let mut paths=vec![];render_object(provider,&o,&mut paths)?;
        p.hidden_objects.insert(o.id);
        p.groups.push((o.transform,paths));
    }else{p.object_transforms.insert(o.id,o.transform);}
    if show_references{
        ctx.reference_overlay_except(&mut p.paths,&BTreeSet::from([edit.id]))?;
    }
    // Bounds of edited payload must be computed from the same proposed object.
    if let Some(provider)=provider(ctx,&o){
        if let Some(paths)=crate::geometry::reference_object_paths(provider,&o,o.transform,ctx.view,ctx.screen_extent,0.42,crate::construction_ink::ConstructionInk::from_document(ctx.document,ctx.fallback_paper))?{p.reference_overrides.insert(o.id);p.paths.extend(paths);}
    }
    if let Some(frame)=object_frame(ctx,&o)?{draw_adjustment(ctx,&o,frame,&mut p.paths)?;}
    Ok(p)
}
