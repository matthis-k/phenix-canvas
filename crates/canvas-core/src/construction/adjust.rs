//! Moving handles, properties and whole shapes while their relations hold.
use super::*;

/// Generic edit description, independent of the plugin's semantic payload.
#[derive(Clone,Debug,Serialize,Deserialize)]
pub struct Adjustment{pub id:u64,pub transform:Transform,pub payload:Option<Value>}
#[derive(Clone,Debug,Default,Serialize,Deserialize)]
pub struct AdjustmentFeedback{pub guides:Vec<(Point,Point)>,pub snap:Option<SnapHit>}

impl AdjustmentFeedback{
    pub fn draw(&self,view:Viewport,out:&mut Vec<Primitive>){draw_alignment_guides(&self.guides,view,out);if let Some(hit)=self.snap{hit.draw(view,out);}}
}

/// Resolve the authority of an editable shape without redirecting ordinary
/// path consumers whose providers do not offer reverse editing.
pub(crate) fn geometry_edit_target(c:&Contributions,doc:&Document,mut id:u64)->Result<u64>{
    loop{
        let o=doc.editable_object(id).ok_or("object not editable")?;
        let Some(source_id)=o.path_source else{return Ok(id);};
        let source=doc.object(source_id).ok_or("missing appearance source")?;
        let provider=c.objects.get(&o.type_id).ok_or("missing appearance provider")?;
        if provider.0.edit_source_geometry(o.schema,&o.payload,&source.type_id,source.schema,&source.payload)?.is_none(){return Ok(id);}
        id=source_id;
    }
}

/// Switch editing coordinates without rewriting shape payloads or
/// detaching constraints. Linked appearances inherit source metadata.
pub fn set_geometry_editing_representation(ctx:&mut ToolContext<'_>,id:u64,mode:&str)->Result<()>{
    let (modes,_)=ctx.read().geometry_editing_representations(id)?;
    if !modes.iter().any(|m|m.id==mode){return Err("unknown editing representation".into());}
    let target=geometry_edit_target(ctx.contributions,ctx.document,id)?;
    let o=ctx.document.editable_object(target).ok_or("object not editable")?;
    let mut method=o.construction.clone().unwrap_or_else(||json!({}));
    method.as_object_mut().ok_or("invalid construction metadata")?.insert("editing_representation".into(),json!(mode));
    ctx.document.set_construction(target,method)?;
    ctx.selection.clear();ctx.selection.insert(id);Ok(())
}
pub(crate) fn has_attached_axis(object:&Object)->bool{
    object.geometry_bindings.contains_key(BASE_ORIGIN)&&object.geometry_bindings.contains_key(BASE_DIRECTION)
}
pub(crate) fn visible_binding_handles(object:&Object)->Vec<String>{
    let mut keys:Vec<_>=object.geometry_bindings.keys().filter(|key|
        !matches!(key.as_str(),BASE_ORIGIN|BASE_DIRECTION)).cloned().collect();
    if has_attached_axis(object){keys.push(BASE_HANDLE.to_owned());}
    keys
}

/// Detach an incidence without losing the defining position. Shared or
/// constrained targets become new independent points where supported.
pub fn detach_geometry_handle(ctx:&mut ToolContext<'_>,id:u64,handle:&str)->Result<()>{
    let id=geometry_edit_target(ctx.contributions,ctx.document,id)?;
    let receiver=ctx.document.object(id).ok_or("missing receiver")?;
    if matches!(handle,BASE_HANDLE|BASE_ORIGIN|BASE_DIRECTION)&&has_attached_axis(receiver){
        let mut method=receiver.construction.clone().ok_or("missing base method")?;
        method.as_object_mut().ok_or("invalid base method")?.remove("attached_axis");
        ctx.document.unbind_geometry(id,BASE_ORIGIN)?;
        ctx.document.unbind_geometry(id,BASE_DIRECTION)?;
        ctx.document.set_construction(id,method)?;
        return Ok(());
    }
    if DirectionBinding::of(receiver)?.is_some_and(|direction|direction.source_key()==handle){
        let mut method=receiver.construction.clone().ok_or("missing direction method")?;
        method.as_object_mut().ok_or("invalid direction method")?.remove("attached_direction");
        ctx.document.unbind_geometry(id,handle)?;
        ctx.document.set_construction(id,method)?;
        return Ok(());
    }
    if DirectionBinding::of(receiver)?.is_some_and(|direction|direction.source.is_some()&&direction.from==handle){
        // The origin was independent before the snap. Unlock it without
        // replacing the point object or detaching the separate direction.
        ctx.document.unbind_geometry(id,handle)?;
        return Ok(());
    }
    let binding=receiver.geometry_bindings.get(handle).cloned().ok_or("missing geometry binding")?;
    let type_id=if let Some(provider)=ctx.contributions.objects.get(&receiver.type_id){
        if provider.0.reference_paths(receiver.schema,&receiver.payload)?.is_some(){
            provider.0.geometry().and_then(|g|g.defining_point_type())
        }else{None}
    }else{None};
    if let Some(type_id)=type_id{
        let world=ctx.read().resolve_geometry_anchor(&binding)?.ok_or("unavailable defining position")?;
        let layer=receiver.layer;
        // A sole, already independent defining point needs
        // no replacement. Shared or constrained targets do.
        let independent=independent_binding_target(ctx.contributions,ctx.document,&binding).is_some();
        let references=ctx.document.objects().iter().flat_map(|o|o.geometry_bindings.values()).filter(|b|b.object_id==binding.object_id).take(2).count();
        if independent&&references==1{return Ok(());}
        let target=insert_independent_point(ctx.contributions,ctx.document,layer,type_id,world)?;
        ctx.document.bind_geometry(id,handle,target)?;
    }else{ctx.document.unbind_geometry(id,handle)?;}
    Ok(())
}

impl ToolRead<'_>{
    /// Only a context action receives the generous selection halo. Normal
    /// hit testing, drag initiation, and other objects keep their tolerances.
    pub fn selected_context_hit(&self,at:Point,pixels:f64)->Result<bool>{
        if self.selection.is_empty()||!finite(at)||!pixels.is_finite()||pixels<=0.{return Ok(false);}
        let tolerance=pixels/self.view.scale;
        if self.selection.len()>1{
            let Some(frame)=group_frame(self)?else{return Ok(false);};
            let Some(inverse)=frame.transform.inverse()else{return Ok(false);};
            let local=inverse.apply(at);
            let [l,t,r,b]=frame.bounds;
            let closest=frame.transform.apply(Point::new(local.x.clamp(l,r),local.y.clamp(t,b)));
            return Ok(dist(at,closest)<=tolerance);
        }
        let id=*self.selection.first().unwrap();
        let Some(o)=self.document.editable_object(id)else{return Ok(false);};
        let Some(p)=provider(self,o)else{return Ok(false);};
        if let Some(g)=p.geometry(){
            for curve in g.curves(o.schema,&o.payload)?{
                if curve.project(at,o.transform).is_some_and(|h|h.distance<=tolerance){return Ok(true);}
            }
            if g.anchors(o.schema,&o.payload)?.iter().any(|q|dist(at,o.transform.apply(*q))<=tolerance){return Ok(true);}
        }
        if p.reference_only(){
            if let Some(paths)=reference_world_paths(p,o.schema,&o.payload,o.transform,self.view,self.screen_extent,1.)?{
                return Ok(crate::interaction::reference_path_distance(&paths,Transform::default(),at).is_some_and(|d|d<=tolerance));
            }
        }
        Ok(self.hits_along_where(&[at],tolerance,|o|o.id==id)?.contains(&id))
    }
    pub fn geometry_editing_representations(&self,id:u64)->Result<(Vec<EditingRepresentation>,Option<String>)>{
        let target=geometry_edit_target(self.contributions,self.document,id)?;
        let o=self.document.editable_object(target).ok_or("object not editable")?;
        let Some(editing)=provider(self,o).and_then(|p|p.editing())else{return Ok((vec![],None));};
        let modes=editing.editing_representations();
        let active=editing.active_editing_representation(o.schema,&o.payload,o.construction.as_ref()).map(str::to_owned);
        Ok((modes,active))
    }
    pub fn geometry_binding_handles(&self,id:u64)->Result<Vec<String>>{
        let id=geometry_edit_target(self.contributions,self.document,id)?;
        Ok(visible_binding_handles(self.document.object(id).ok_or("missing geometry target")?))
    }
    fn property_subject(&self,id:u64)->Result<(PropertySubject<'_>,&dyn PayloadEditing)>{
        let id=geometry_edit_target(self.contributions,self.document,id)?;
        let object=self.document.editable_object(id).ok_or("object not editable")?;
        let p=provider(self,object).ok_or("missing object provider")?;
        let editing=p.editing().ok_or("object has no geometric editing capability")?;
        let handles=editing.handles(object.schema,&object.payload)?;
        let mut movable=BTreeSet::new();
        if object.intersection.is_none()&&object.attachment.is_none(){
            let through=DirectionBinding::of(object)?.filter(|d|d.through_point);
            for h in &handles{
                let free=match object.geometry_bindings.get(&h.key){
                    None=>true,
                    Some(binding)=>p.reference_only()&&independent_binding_target(self.contributions,self.document,binding).is_some(),
                };
                if free||through.as_ref().is_some_and(|d|d.source.is_none()&&d.from==h.key){movable.insert(h.key.clone());}
            }
        }
        let origin=handles.first().map_or_else(||object.transform.apply(Point::new(0.,0.)),|h|object.transform.apply(h.position));
        let format=self.measurement_format_at(origin,false)?;
        Ok((PropertySubject{object,format,movable},editing))
    }
    pub fn geometry_properties(&self,id:u64)->Result<Vec<GeometryProperty>>{
        let (subject,editing)=self.property_subject(id)?;
        editing.properties(&subject)
    }
    /// Read-only metadata is available for any object, including providers
    /// that do not yet contribute a geometric property catalog.
    pub fn object_property_panel(&self,id:u64)->Result<Value>{
        let object=self.document.object(id).ok_or("object no longer exists")?;
        let source=geometry_edit_target(self.contributions,self.document,id);
        let (fields,reason)=match self.geometry_properties(id){
            Ok(fields)=>(fields,None),
            Err(e)=>(vec![],Some(e.to_string())),
        };
        Ok(json!({"object":id.to_string(),"type":object.type_id,
            "source":source.ok().map(|id|id.to_string()),"fields":fields,"reason":reason}))
    }
    pub fn geometry_property_adjustment(&self,id:u64,change:&PropertyChange)->Result<Adjustment>{
        if !change.value.is_finite(){return Err("invalid property value".into());}
        let (subject,editing)=self.property_subject(id)?;
        let o=subject.object;
        let fields=editing.properties(&subject)?;
        let field=fields.iter().find(|f|f.key==change.key).ok_or("unknown property")?;
        if let Some(reason)=field.read_only_reason{return Err(reason.into());}
        if !field.choices.is_empty()&&!field.choices.iter().any(|choice|choice.value==change.value){
            return Err("unsupported property choice".into());
        }
        let payload=editing.edit_property(&subject,change)?;
        provider(self,o).ok_or("missing property provider")?.validate(o.schema,&payload)?;
        // Do not trust a provider to respect a constrained handle merely
        // because the property was declared editable.
        let before=editing.handles(o.schema,&o.payload)?;
        let after=editing.handles(o.schema,&payload)?;
        for h in before.iter().filter(|h|!subject.can_move(&h.key)){
            let new=after.iter().find(|a|a.key==h.key).ok_or("property edit removed a constrained handle")?;
            if dist(o.transform.apply(h.position),o.transform.apply(new.position))>1e-8{
                return Err("property edit would move a constrained handle".into());
            }
        }
        Ok(Adjustment{id:o.id,transform:o.transform,payload:Some(payload)})
    }
}

/// Plan a transform against the original snapshot. A source-owned
/// appearance redirects to its geometry; shared free defining points
/// are included exactly once, even when both guides and points are selected.
pub fn geometry_transform_plan(ctx:&ToolRead<'_>,ids:&BTreeSet<u64>,change:Transform)->Result<BTreeMap<u64,Transform>>{
    let mut targets=BTreeSet::new();
    for id in ctx.selection_roots(ids){
        let id=geometry_edit_target(ctx.contributions,ctx.document,id)?;
        let o=ctx.document.editable_object(id).ok_or("object not editable")?;
        // A derived intersection is never independently transformed.
        if o.intersection.is_some(){continue;}
        targets.insert(id);
        if !o.geometry_bindings.is_empty(){
            if let Some(provider)=ctx.contributions.objects.get(&o.type_id){
                if provider.0.reference_paths(o.schema,&o.payload)?.is_some(){
                    targets.extend(o.geometry_bindings.values().filter_map(|binding|independent_binding_target(ctx.contributions,ctx.document,binding)));
                }
            }
        }
    }
    targets.into_iter().map(|id|{
        let o=ctx.document.editable_object(id).ok_or("transform target not editable")?;
        Ok((id,o.transform.then(change)))
    }).collect()
}
pub fn apply_group_adjustment(ctx:&mut ToolContext<'_>,change:Transform)->Result<()>{
    let plan=geometry_transform_plan(&ctx.read(),ctx.selection,change)?;
    for (id,transform) in plan{ctx.document.set_transform(id,transform)?;}
    Ok(())
}
pub fn preview_group_adjustment(ctx:&ToolRead<'_>,mut frame:SelectionFrame,change:Transform)->Result<GesturePreview>{
    let mut p=GesturePreview::new(ctx.view);p.replace_overlay=true;
    p.object_transforms=geometry_transform_plan(ctx,ctx.selection,change)?;
    let pivot=change.apply(selection_rotation_pivot(ctx,frame));
    if frame_mode(ctx)=="axis"{
        let objects:Vec<_>=ctx.selection_roots(ctx.selection).iter().filter_map(|id|editable(ctx,*id).cloned()).map(|mut o|{o.transform=o.transform.then(change);o}).collect();
        if let Some(next)=hull_frame(ctx,&objects,true)?{frame=next;}
    }else{frame.transform=frame.transform.then(change);}
    frame.draw(ctx.view,&mut p.paths);draw_selection_pivot(pivot,ctx.view,&mut p.paths);Ok(p)
}
pub(crate) fn handle_positions(ctx:&ToolRead<'_>,o:&Object)->Result<Vec<CanvasControl>>{
    match provider(ctx,o).and_then(|p|p.editing()){
        Some(e)=>{let mut handles=e.representation_handles(o.schema,&o.payload,o.construction.as_ref(),o.transform)?;for h in &mut handles{h.radius*=ctx.input_precision;}Ok(handles)},None=>Ok(vec![])
    }
}
pub(crate) fn nearest_geometry_handle<'a>(ctx:&ToolRead<'_>,o:&Object,handles:&'a [CanvasControl],at:Point)->Option<(&'a CanvasControl,Point)>{
    handles.iter().filter_map(|h|h.contact_with_precision(o.transform,at,ctx.view,ctx.input_precision).map(|(s,p)|(s,h,p)))
        .min_by(|a,b|a.0.total_cmp(&b.0)).map(|(_,h,p)|(h,p))
}

/// Visible adjustment handles have priority over a stationary context hold.
/// The selected interior is not a handle: it can still open group actions.
pub(crate) fn selection_handle_hit(ctx:&ToolRead<'_>,at:Point)->Result<bool>{
    if ctx.selection.len()>1{
        return Ok(group_frame(ctx)?.is_some_and(|frame|rotation_control_hit(ctx,frame,at,8.)));
    }
    let Some(o)=ctx.selection.first().and_then(|id|editable(ctx,*id))else{return Ok(false);};
    if o.intersection.is_some(){return Ok(false);}
    let Some(frame)=object_frame(ctx,o)?else{return Ok(false);};
    let point=provider(ctx,o).and_then(|p|p.geometry()).and_then(|g|g.independent_point_handle()).is_some();
    Ok((!point&&rotation_control_hit(ctx,frame,at,6.))||
       nearest_geometry_handle(ctx,o,&handle_positions(ctx,o)?,at).is_some())
}

/// Hit precedence: rotation, semantic handles, selected interior, then the
/// caller may interpret a gesture as new construction or ordinary selection.
pub fn adjustment_at(ctx:&ToolRead<'_>,a:Point,b:Point,only_type:Option<&str>)->Result<Option<Adjustment>>{Ok(adjustment_with_feedback(ctx,a,b,only_type)?.map(|(edit,_)|edit))}
pub fn adjustment_with_feedback(ctx:&ToolRead<'_>,a:Point,b:Point,only_type:Option<&str>)->Result<Option<(Adjustment,AdjustmentFeedback)>>{
    adjustment_with_feedback_mode(ctx,a,b,only_type,false,0.)
}

/// Resolve rigid translation against every contributed anchor, not just
/// the pointer or a hard-coded pair of line endpoints. Existing binding
/// constraints remain authoritative; do not promise a snap they may undo.
pub fn anchor_translation(ctx:&ToolRead<'_>,o:&Object,raw:Point,tolerance:f64)->Result<Option<(Point,SnapHit)>>{
    if tolerance<=0.{return Ok(None);}
    let Some(geometry)=provider(ctx,o).and_then(|p|p.geometry())else{return Ok(None);};
    let mut excluded=BTreeSet::from([o.id]);
    // Free defining points move with the guide. Do not snap against them
    // or other consumers of those same moving points.
    let mut moving_points=BTreeSet::new();
    for binding in o.geometry_bindings.values(){
        let Some(point)=independent_binding_target(ctx.contributions,ctx.document,binding)else{return Ok(None);};
        moving_points.insert(point);
    }
    excluded.extend(moving_points.iter().copied());
    if !moving_points.is_empty(){
        for dependent in ctx.document.objects(){
            if dependent.geometry_bindings.values().any(|b|moving_points.contains(&b.object_id)){excluded.insert(dependent.id);}
        }
    }
    let mut best:Option<(Point,SnapHit)>=None;
    for anchor in geometry.anchors(o.schema,&o.payload)?{
        let at=o.transform.then(Transform::translation(raw)).apply(anchor);
        if let Some(hit)=ctx.snap_hit_excluding(at,tolerance,&excluded)?{
            if best.as_ref().is_none_or(|(_,old)|hit.distance<old.distance){
                best=Some((Point::new(raw.x+hit.point.x-at.x,raw.y+hit.point.y-at.y),hit));
            }
        }
    }
    Ok(best)
}
pub(crate) fn adjustment_with_feedback_mode(ctx:&ToolRead<'_>,a:Point,b:Point,only_type:Option<&str>,snap_anchors:bool,anchor_pixels:f64)->Result<Option<(Adjustment,AdjustmentFeedback)>>{
    if !finite(a)||!finite(b){return Err("invalid adjustment points".into());}
    for &id in ctx.selection{
        let Some(o)=editable(ctx,id)else{continue;};
        if only_type.is_some_and(|ty|ty!=o.type_id){continue;}
        if snap_anchors&&only_type.is_none()&&!is_editable_reference(ctx,o)?{continue;}
        let reference=is_editable_reference(ctx,o)?;
        let snap_anchors=snap_anchors||reference;
        let anchor_pixels=if reference&&only_type.is_none(){ctx.settings["alignment_distance"].as_f64().unwrap_or(ctx.profile.snap_distance())}else{anchor_pixels};
        let Some(frame)=object_frame(ctx,o)?else{continue;};
        if o.intersection.is_some(){
            if let Some(g)=provider(ctx,o).and_then(|p|p.geometry()){
                if g.anchors(o.schema,&o.payload)?.iter().any(|p|dist(a,o.transform.apply(*p))<=ctx.control_tolerance(8.)){
                    return Ok(Some((Adjustment{id,transform:o.transform,payload:None},AdjustmentFeedback::default())));
                }
            }
            continue;
        }
        let pivot=selection_rotation_pivot(ctx,frame);
        let tolerance=ctx.control_tolerance(6.);
        let mut edit=Adjustment{id,transform:o.transform,payload:None};
        let mut feedback=AdjustmentFeedback::default();
        let moving=dist(a,b)*ctx.view.scale>3.;
        if rotation_control_hit(ctx,frame,a,6.){
            if moving{edit.transform=o.transform.then(Transform::rotation_about(pivot,snapped_rotation_about(ctx,frame,pivot,a,b,Some(id),ctx.settings.get("style").unwrap_or(ctx.settings))?));}
            return Ok(Some((edit,feedback)));
        }
        let handles=handle_positions(ctx,o)?;
        if let Some((h,anchor))=nearest_geometry_handle(ctx,o,&handles,a){
            if let Some(d)=h.command(o.transform,anchor,a,b,ctx.view){
                let inverse=o.transform.inverse().ok_or("noninvertible transform")?;
                let target=inverse.apply(anchor);
                // Payload editing consumes absolute local positions; the same
                // gesture resolver supplies the local displacement.
                let local=Point::new(target.x+d.x,target.y+d.y);
                let p=provider(ctx,o).ok_or("missing provider")?;
                let editing=p.editing().ok_or("missing editing capability")?;
                let mode=o.construction.as_ref();
                let edit_payload=|position|->Result<Value>{
                    let payload=editing.edit_in_representation(o.schema,&o.payload,mode,o.transform,&h.key,position)?;
                    if editing.validates_representation_constraints(mode){
                        let (subject,source_editing)=ctx.property_subject(o.id)?;
                        let source=subject.object;
                        let before=source_editing.handles(source.schema,&source.payload)?;
                        let after=editing.handles(o.schema,&payload)?;
                        for old in before.iter().filter(|h|!subject.can_move(&h.key)){
                            let new=after.iter().find(|h|h.key==old.key).ok_or("edit removed a constrained handle")?;
                            if dist(source.transform.apply(old.position),o.transform.apply(new.position))>1e-8{
                                return Err("editing representation would move constrained geometry".into());
                            }
                        }
                    }
                    Ok(payload)
                };
                let mut payload=edit_payload(local)?;
                // A provider may project a handle onto a shape-specific axis.
                // Accept a snap only when the resulting handle actually meets
                // the target; invalid or unattainable snaps fall back to raw.
                let distance=ctx.settings["style"]["geometry_snap_distance"].as_f64()
                    .or_else(||ctx.settings["alignment_distance"].as_f64()).unwrap_or(ctx.profile.snap_distance());
                if distance>0.&&matches!(h.target,ControlTarget::Point)&&!o.geometry_bindings.contains_key(&h.key){
                    // Evaluate the real unconstrained handle location first:
                    // semantic edits may clamp or otherwise project the pointer.
                    let raw_handle=editing.representation_handles(o.schema,&payload,mode,o.transform)?.into_iter().find(|control|control.key==h.key);
                    if let Some(raw_handle)=raw_handle{
                        let world=o.transform.apply(raw_handle.position);
                        let exclude=BTreeSet::from([id]);
                        let tolerance=distance/ctx.view.scale;
                        let candidate=match h.gesture{
                            ControlGesture::Drag=>ctx.snap_hit_excluding(world,tolerance,&exclude)?.map(|hit|(hit.point,hit.point,Some(hit))),
                            ControlGesture::DragAlong{axis}=>{
                                let axis=delta(o.transform.apply(Point::new(0.,0.)),o.transform.apply(axis));
                                ctx.snap_axis_alignment(world,axis,tolerance,&exclude)?.map(|(projected,reference)|(projected,reference,None))
                            }
                            _=>None
                        };
                        if let Some((target,reference,hit))=candidate{
                            if let Ok(proposed)=edit_payload(inverse.apply(target)){
                                if p.validate(o.schema,&proposed).is_ok(){
                                    let resolved=editing.representation_handles(o.schema,&proposed,mode,o.transform)?.into_iter().find(|control|control.key==h.key);
                                    if resolved.is_some_and(|control|dist(o.transform.apply(control.position),target)<=1e-6/ctx.view.scale){
                                        payload=proposed;feedback.snap=hit;
                                        if hit.is_none(){
                                            if dist(target,reference)>1e-6/ctx.view.scale{feedback.guides.push((target,reference));}
                                            else{feedback.snap=Some(SnapHit{point:target,distance:dist(world,target),kind:SnapKind::Anchor});}
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
                p.validate(o.schema,&payload)?;
                if payload!=*o.payload{edit.payload=Some(payload);}
            }
            return Ok(Some((edit,feedback)));
        }
        // A reference's axis-aligned frame can contain vast empty regions
        // (e.g. a diagonal line). Only its actual curve or defining point
        // is a translation target. Ordinary selection retains frame hits.
        let body_hit=if snap_anchors{
            if let Some(g)=provider(ctx,o).and_then(|p|p.geometry()){
                g.curves(o.schema,&o.payload)?.iter().any(|c|c.project(a,o.transform).is_some_and(|p|p.distance<=tolerance))
                ||g.anchors(o.schema,&o.payload)?.iter().any(|p|dist(a,o.transform.apply(*p))<=tolerance)
            }else{frame.contains(a)}
        }else{frame.contains(a)};
        if body_hit{
            if moving{
                let raw=delta(a,b);
                if let Some((shift,hit))=if snap_anchors{anchor_translation(ctx,o,raw,anchor_pixels/ctx.view.scale)?}else{None}{
                    feedback.snap=Some(hit);edit.transform=o.transform.then(Transform::translation(shift));
                }else{
                    let aligned=ctx.translation_alignment(&BTreeSet::from([id]),raw)?;
                    feedback.guides=aligned.guides;edit.transform=o.transform.then(Transform::translation(aligned.delta));
                }
            }
            return Ok(Some((edit,feedback)));
        }
    }
    Ok(None)
}
fn move_shared_point(c:&Contributions,doc:&mut Document,id:u64,world:Point)->Result<()>{
    let point=doc.object(id).ok_or("missing shared point")?;
    let p=c.objects.get(&point.type_id).ok_or("missing point provider")?;
    let key=p.0.geometry().and_then(|g|g.independent_point_handle()).ok_or("missing point handle")?;
    let inverse=point.transform.inverse().ok_or("invalid point transform")?;
    let payload=p.0.editing().ok_or("point not editable")?.edit(point.schema,&point.payload,key,inverse.apply(world))?;
    p.0.validate(point.schema,&payload)?;
    doc.set_payload(id,payload)
}

/// Route edits of reference handles to independent point identities.
/// Other bindings (curve coordinates, derived or locked points) retain
/// their existing constraint semantics. Preview and commit use the same
/// path, with the editor transaction owning reconciliation and rollback.
pub(crate) fn apply_geometry_adjustment(c:&Contributions,doc:&mut Document,edit:&Adjustment)->Result<()>{
    let receiver=doc.editable_object(edit.id).ok_or("object not editable")?.clone();
    if receiver.intersection.is_some(){
        if edit.transform!=receiver.transform||edit.payload.as_ref().is_some_and(|p|p!=receiver.payload.as_ref()){
            return Err("intersection position is derived; edit its parents or detach".into());
        }
        return Ok(());
    }
    // A selected point on a named curve has one degree of freedom.
    // Reparameterize its original binding, then let reconciliation update
    // all dependent shapes. Never move or detach its source implicitly.
    if receiver.geometry_bindings.len()==1&&receiver.attachment.is_none()&&receiver.path_source.is_none(){
        if let Some(provider)=c.objects.get(&receiver.type_id){
            if let Some(key)=provider.0.geometry().and_then(|g|g.independent_point_handle()){
                if let Some(binding)=receiver.geometry_bindings.get(key){
                    let editing=provider.0.editing().ok_or("point not editable")?;
                    let handles=editing.handles(receiver.schema,edit.payload.as_ref().unwrap_or(&receiver.payload))?;
                    let position=handles.iter().find(|h|h.key==key).ok_or("missing point handle")?.position;
                    let world=edit.transform.apply(position);
                    if let Some(next)=crate::geometry::project_binding_coordinate(c,doc,binding,world)?{
                        if &next!=binding{doc.bind_geometry(receiver.id,key,next)?;}
                        return Ok(());
                    }
                }
            }
        }
    }
    if let Some(source_id)=receiver.path_source{
        let source=doc.object(source_id).ok_or("missing appearance source")?;
        let p=c.objects.get(&receiver.type_id).ok_or("missing appearance provider")?;
        let edited=edit.payload.as_ref().unwrap_or(&receiver.payload);
        if let Some(payload)=p.0.edit_source_geometry(receiver.schema,edited,&source.type_id,source.schema,&source.payload)?{
            let transform=edit.transform;
            let source_edit=Adjustment{id:source_id,transform,payload:Some(payload)};
            return apply_geometry_adjustment(c,doc,&source_edit);
        }
    }
    if let Some(mut direction)=DirectionBinding::of(&receiver)?{
        let binding=&receiver.geometry_bindings[direction.source_key()];
        let editing=c.objects.get(&receiver.type_id).and_then(|p|p.0.editing()).ok_or("direction receiver not editable")?;
        let endpoints=|payload:&Value,transform:Transform|->Result<[Point;2]>{
            let handles=editing.handles(receiver.schema,payload)?;
            let at=|key:&str|handles.iter().find(|h|h.key==key).map(|h|transform.apply(h.position)).ok_or("missing direction handle");
            Ok([at(&direction.from)?,at(&direction.to)?])
        };
        let [a,b]=endpoints(&receiver.payload,receiver.transform)?;
        let [start,end]=endpoints(edit.payload.as_ref().unwrap_or(&receiver.payload),edit.transform)?;
        if edit.transform==receiver.transform&&a==start&&b==end{
            // A payload-only edit (for example changing arrowheads)
            // doesn't change the constrained handles or borrowed direction.
            if let Some(payload)=&edit.payload{doc.set_payload(edit.id,payload.clone())?;}
            return Ok(());
        }
        if dist(a,start)>1e-8{
            if direction.through_point{
                // Move a materialized shared point rather than replacing
                // its identity. A derived/locked origin requires detaching.
                if direction.source.is_some(){
                    if let Some(target)=receiver.geometry_bindings.get(&direction.from){
                        let Some(id)=independent_binding_target(c,doc,target)else{return Ok(());};
                        return move_shared_point(c,doc,id,start);
                    }
                }
                // Otherwise the origin is a free document position.
                let Some((_,tangent))=crate::geometry::resolve_curve_direction(c,doc,binding)?else{return Ok(());};
                let inv=edit.transform.inverse().ok_or("invalid direction transform")?;
                let points=BTreeMap::from([(direction.from.clone(),inv.apply(start)),
                    (direction.to.clone(),inv.apply(start+direction.axis(tangent)*direction.length))]);
                let payload=editing.apply_geometry_points(receiver.schema,&receiver.payload,&points)?.ok_or("cannot move through point")?;
                doc.set_payload(receiver.id,payload)?;
                doc.set_transform(receiver.id,edit.transform)?;
                return Ok(());
            }
            if let Some(next)=crate::geometry::project_binding_coordinate(c,doc,binding,start)?{
                if crate::geometry::resolve_curve_direction(c,doc,&next)?.is_some()&& &next!=binding{
                    doc.bind_geometry(receiver.id,direction.source_key(),next)?;
                }
            }
        }else if dist(b,end)>1e-8{
            let Some((at,tangent))=crate::geometry::resolve_curve_direction(c,doc,binding)?else{return Ok(());};
            let origin=if direction.through_point{a}else{at};
            let length=(end-origin).dot(direction.axis(tangent));
            if length.is_finite()&&length.abs()>1e-8{
                direction.length=length;
                let mut method=receiver.construction.clone().ok_or("missing direction method")?;
                method["attached_direction"]=serde_json::to_value(direction)?;
                doc.set_construction(receiver.id,method)?;
            }
        }
        return Ok(());
    }
    let mut moves=BTreeMap::<u64,Point>::new();
    if !receiver.geometry_bindings.is_empty(){
        let provider=c.objects.get(&receiver.type_id).ok_or("missing receiver provider")?;
        if provider.0.reference_paths(receiver.schema,&receiver.payload)?.is_some(){
            if let Some(editing)=provider.0.editing(){
                let before=editing.handles(receiver.schema,&receiver.payload)?;
                let after=if let Some(payload)=&edit.payload{editing.handles(receiver.schema,payload)?}else{before.clone()};
                for (handle,binding) in &receiver.geometry_bindings{
                    let Some(point)=independent_binding_target(c,doc,binding)else{continue;};
                    let Some(old)=before.iter().find(|h|h.key==*handle)else{continue;};
                    let Some(new)=after.iter().find(|h|h.key==*handle)else{continue;};
                    let old=receiver.transform.apply(old.position);
                    let new=edit.transform.apply(new.position);
                    if dist(old,new)<=1e-9{continue;}
                    if let Some(prior)=moves.insert(point,new){
                        if dist(prior,new)>1e-8{return Err("conflicting edits to shared point".into());}
                    }
                }
            }
        }
    }
    for (id,world) in moves{move_shared_point(c,doc,id,world)?;}
    if let Some(payload)=&edit.payload{doc.set_payload(edit.id,payload.clone())?;}
    doc.set_transform(edit.id,edit.transform)
}
pub fn apply_adjustment(ctx:&mut ToolContext<'_>,edit:&Adjustment)->Result<()>{
    apply_geometry_adjustment(ctx.contributions,ctx.document,edit)?;
    ctx.selection.clear();ctx.selection.insert(edit.id);Ok(())
}
