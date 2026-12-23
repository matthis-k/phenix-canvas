//! From taps and strokes to the points that define a shape.
use super::*;
// Keylines keep transient capture marks legible on either light or dark paper.
pub(crate) fn draw_capture_cross(at:Point,view:Viewport,color:Color,radius:f64,diagonal:bool,out:&mut Vec<Primitive>){
    let r=radius/view.scale;
    let at=|x,y|Point::new(at.x+x*r,at.y+y*r);
    let commands=if diagonal{
        vec![PathCommand::Move(at(-1.,-1.)),PathCommand::Line(at(1.,1.)),PathCommand::Move(at(-1.,1.)),PathCommand::Line(at(1.,-1.))]
    }else{
        vec![PathCommand::Move(at(-1.,0.)),PathCommand::Line(at(1.,0.)),PathCommand::Move(at(0.,-1.)),PathCommand::Line(at(0.,1.))]
    };
    out.push(stroke(Color(255,255,255),4./view.scale,commands.clone()));
    out.push(stroke(color,2./view.scale,commands));
}
fn guides(points:&[Point],captures:&[Capture],view:Viewport,out:&mut Vec<Primitive>){
    let color=Color(115,115,125);
    let mut i=0;
    for capture in captures{
        let n=capture.arity();
        let end=(i+n).min(points.len());
        if i>=end{break;}
        for &p in &points[i..end]{out.push(dot(p,view,color));}
        if end-i==2{out.push(stroke(color,1./view.scale,vec![PathCommand::Move(points[i]),PathCommand::Line(points[i+1])]));}
        i=end;
    }
}

/// Capture records are transient until the enclosing construction
/// commits. An intersection has two native curve locations, not a
/// single anchor and not merely the position observed during a gesture.
#[derive(Clone,Debug,Serialize,Deserialize)]
#[serde(untagged)]
pub(crate) enum CapturedTarget{
    Anchor(GeometryAnchor),
    Crossing{relation:CurveIntersection,point:Point},
    Baseline{direction_source:GeometryAnchor},
}
type CapturedAnchors=Vec<(usize,CapturedTarget)>;
pub(crate) fn borrowed_baseline(anchors:&CapturedAnchors)->Option<&GeometryAnchor>{
    anchors.iter().find_map(|(_,item)|match item{
        CapturedTarget::Baseline{direction_source}=>Some(direction_source),_=>None,
    })
}
pub(crate) fn draw_borrowed_baseline(ctx:&ToolRead<'_>,anchors:&CapturedAnchors,out:&mut Vec<Primitive>)->Result<()>{
    if let Some(target)=borrowed_baseline(anchors){
        if ctx.resolve_geometry_anchor(target)?.is_some(){
            crate::geometry::draw_constraint_locus(ctx,target.object_id,&target.feature.feature,ctx.construction_accent(),out)?;
        }
    }
    Ok(())
}
pub(crate) fn draw_direction_source(ctx:&ToolRead<'_>,anchors:&CapturedAnchors,out:&mut Vec<Primitive>)->Result<()>{
    if let Some((_,CapturedTarget::Anchor(target)))=anchors.iter().find(|(slot,_)|*slot==0){
        if ctx.resolve_geometry_anchor(target)?.is_some(){
            crate::geometry::draw_constraint_locus(ctx,target.object_id,&target.feature.feature,ctx.construction_accent(),out)?;
        }
    }
    Ok(())
}
pub(crate) fn captured_anchors(settings:&Value)->Result<CapturedAnchors>{
    match settings.get("anchors"){Some(v)=>Ok(serde_json::from_value(v.clone())?),None=>Ok(Vec::new())}
}
pub(crate) fn capture_match(ctx:&ToolRead<'_>,at:Point,tolerance:f64,paper:paper::PaperSnap,lock:bool)->Result<Option<SnapMatch>> {
    let semantic=if lock{ctx.snap_match(at,tolerance)?}
        else{ctx.snap_hit(at,tolerance)?.map(|hit|SnapMatch{hit,target:None,intersection:None})};
    // Paper only supplies coordinates, never a document anchor or intersection.
    Ok(semantic.or_else(||{
        if paper==paper::PaperSnap::Off||!ctx.paper_grid.visible_in(ctx.view,ctx.screen_extent){return None;}
        ctx.paper_grid.nearby(at,tolerance,ctx.view.scale,paper)
            .map(|hit|SnapMatch{hit,target:None,intersection:None})
    }))
}
// Classify the whole stream: a stroke that loops back is not a tap.
pub(crate) fn is_tap(samples:&[PointerSample],radius:f64)->bool{
    samples.first().is_some_and(|first|samples.iter().all(|s|dist(first.position,s.position)<=radius))
}
fn collect(tolerance:f64,paper:paper::PaperSnap,captures:&[Capture],mut points:Vec<Point>,mut anchors:CapturedAnchors,lock_slot:impl Fn(usize)->bool,samples:&[PointerSample],ctx:&ToolRead<'_>,constraint:impl Fn(usize,&[Point],Point)->Result<Point>,tangent:impl Fn(usize,Point,Point,Option<&GeometryAnchor>)->Result<Point>)->Result<(Vec<Point>,Option<SnapHit>,CapturedAnchors)>{
    let a=ctx.view.to_document(samples.first().ok_or("empty gesture")?.position);
    let b=ctx.view.to_document(samples.last().ok_or("empty gesture")?.position);
    if !finite(a)||!finite(b){return Err("invalid pointer".into());}
    let tap=is_tap(samples,3.);
    let mut feedback=None;
    let mut snap=|p,index,prior:&[Point],need_target:bool|->Result<(Point,Option<GeometryAnchor>)>{
        if tolerance<=0.{feedback=None;return Ok((constraint(index,prior,p)?,None));}
        let lock=lock_slot(index);
        let target=if lock||need_target{
            let hit=capture_match(ctx,p,tolerance,paper,true)?;
            feedback=hit.as_ref().map(|h|h.hit);
            let target=hit.as_ref().and_then(|h|h.target.clone());
            if lock{
                anchors.retain(|(i,_)|*i!=index);
                if let Some(target)=&target{
                    anchors.push((index,CapturedTarget::Anchor(target.clone())));
                }else if let Some(h)=hit{
                    if let Some(relation)=h.intersection{
                        anchors.push((index,CapturedTarget::Crossing{relation,point:h.hit.point}));
                    }
                }
            }
            target
        }else{feedback=capture_match(ctx,p,tolerance,paper,false)?.map(|m|m.hit);None};
        Ok((if let Some(hit)=feedback{hit.point}else{constraint(index,prior,p)?},target))
    };
    let mut start=0;
    for c in captures{
        let end=start+c.arity();
        if points.len()<end{
            match c{
                Capture::Point=>{let index=points.len();let (point,_)=snap(b,index,&points,false)?;points.push(point);},
                Capture::Endpoints=>{
                    let has_start=points.len()>start;
                    if !has_start{let index=points.len();let (point,_)=snap(a,index,&points,false)?;points.push(point); }
                    // A tap supplies only the first endpoint; a following tap
                    // or drag supplies the second one.
                    if has_start||!tap{let index=points.len();let (point,_)=snap(b,index,&points,false)?;points.push(point); }
                }
                Capture::Tangent=>{
                    let index=points.len();
                    let (anchor,target)=snap(a,index,&points,true)?;
                    points.push(anchor);
                    points.push(tangent(index,anchor,Point::new(anchor.x+b.x-a.x,anchor.y+b.y-a.y),target.as_ref())?);
                }
            }
            return Ok((points,feedback,anchors));
        }
        start=end;
    }
    Err("construction already complete".into())
}
#[derive(Clone,Debug,Serialize,Deserialize)]
#[serde(tag="kind",rename_all="snake_case")]
pub(crate) enum Command { Capture{points:Vec<Point>,#[serde(default)] snap:Option<SnapHit>,#[serde(default)] anchors:CapturedAnchors,#[serde(default,skip_serializing_if="Option::is_none")] intersection:Option<CurveIntersection>}, ReusePoint{id:u64,#[serde(default,skip_serializing_if="Option::is_none")] snap:Option<SnapHit>}, Unlock{id:u64,handle:String}, DetachIntersection{id:u64}, RotateDraft{transform:Transform}, Convert{id:u64,method:Value}, Adjust{edit:Adjustment,#[serde(default)] feedback:AdjustmentFeedback}, Select{id:u64}, Remove{id:u64}, Back, PositionOnly, Accept, Cancel, Confirm, ConfirmAndAccept }

pub struct ConstructionTool<S:Construction>(pub S);

impl<S:Construction> ConstructionTool<S>{
    fn offers_paper_snap(&self)->bool{self.0.shows_references()||self.0.paper_snap_opt_in()}
    pub(crate) fn paper_mode(&self,settings:&Value)->paper::PaperSnap{
        if self.offers_paper_snap(){paper::PaperSnap::from_key(settings["snap_to_paper"].as_str().unwrap_or("off"))}
        else{paper::PaperSnap::Off}
    }
    pub(crate) fn panel_spec(&self,ctx:&ToolRead<'_>)->(Vec<Parameter>,Value){
        let mut parameters=self.parameters_for(ctx.profile);
        let mut style=ctx.settings.get("style").cloned().unwrap_or(Value::Null);
        if let Some(parameter)=parameters.iter_mut().find(|p|p.key=="snap_to_paper"){
            let pattern=ctx.paper_grid.pattern;
            if let ParameterKind::Choice{choices}=&mut parameter.kind{
                choices.retain(|(_,key)| pattern.available_snaps()
                    .contains(&paper::PaperSnap::from_key(key.as_str().unwrap_or("off"))));
            }
            if let Some(mode)=style.get("snap_to_paper").and_then(Value::as_str){
                style["snap_to_paper"]=json!(pattern.available_snap(paper::PaperSnap::from_key(mode)).key());
            }
        }
        // A curve-relative capture has exactly one angle control. Its
        // direction does not use free-placement property or paper snapping.
        if self.settings_for(ctx.settings,ctx.profile).is_ok_and(|settings|{
            let flow=self.0.capture_flow(&settings);
            flow.curve_direction.is_some()&&flow.steps()==[Capture::Endpoints]
        }){
            parameters.retain(|p|!matches!(p.key,"snap_property"|"snap_to_paper")&&
                p.visible_when.as_ref().is_none_or(|(key,_)|*key!="snap_property"));
            if let Some(style)=style.as_object_mut(){
                style.retain(|key,_|parameters.iter().any(|p|p.key==key));
            }
        }
        (parameters,style)
    }

    // The gallery fixture must really be outside the mathematical shape,
    // including unbounded curves. Never use an arbitrary AABB corner.
    pub(crate) fn scenario_acceptance_point(&self,shape:&ObjectDraft)->Result<Option<Point>>{
        let Some(g)=self.0.object().geometry()else{return Ok(None);};
        let curves=g.curves(1,&shape.payload)?;
        let anchors=g.anchors(1,&shape.payload)?;
        Ok([Point::new(220.,150.),Point::new(20.,155.),Point::new(220.,20.),Point::new(155.,190.)].into_iter().find(|p|
            anchors.iter().all(|a|dist(*p,shape.transform.apply(*a))>24.)&&
            curves.iter().all(|c|c.project(*p,shape.transform).is_some_and(|q|q.distance>24.))))
    }
    pub(crate) fn places_point(&self)->bool{
        self.0.shows_references()&&self.0.object().geometry().and_then(|g|g.independent_point_handle()).is_some()
    }
    /// The reference tool that placed (or explicitly selected) the object
    /// owns its pending adjustment. A different tool's selected geometry is
    /// still available as a capture source, but must not consume a gesture.
    pub(crate) fn pending_reference<'a>(&self,ctx:&'a ToolRead<'_>)->Result<Option<&'a Object>>{
        if !self.0.shows_references()||ctx.selection.len()!=1{return Ok(None);}
        let Some(o)=ctx.selection.first().and_then(|id|editable(ctx,*id))else{return Ok(None);};
        let owned=(!ctx.quick_draw&&ctx.settings["adjust_reference"].as_u64()==Some(o.id))
            ||ctx.settings["edit_reference"].as_u64()==Some(o.id);
        Ok((owned&&self.editable_target(ctx,o)?).then_some(o))
    }
    pub(crate) fn direction_capture(&self,ctx:&ToolRead<'_>,samples:&[PointerSample],prior:&[Point],settings:&Value,pointer:CurvePointer,hover:bool)->Result<Option<Command>>{
        let (a,b)=gesture_points(samples,ctx)?;
        let snap_distance=settings["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance());
        let tolerance=snap_distance.max(5.)/ctx.view.scale;
        let (target,at,tangent)=if prior.is_empty(){
            let Some(found)=ctx.capture_curve_direction(a,tolerance,pointer.through_point())?else{return Ok(None);};
            found
        }else{
            let anchors=captured_anchors(ctx.settings)?;
            let Some((_,CapturedTarget::Anchor(target)))=anchors.into_iter().find(|(slot,_)|*slot==0)else{return Ok(None);};
            let Some((at,tangent))=crate::geometry::resolve_curve_direction(ctx.contributions,ctx.document,&target)?else{return Ok(None);};
            (target,at,tangent)
        };
        let hit=SnapHit{point:at,distance:dist(a,at),kind:SnapKind::Curve};
        let direction=curve_axis(tangent,pointer.degrees);
        if pointer.through_point(){
            let mut anchors=vec![(0,CapturedTarget::Anchor(target.clone()))];
            let (points,snap)=if prior.is_empty(){(vec![at],Some(hit))}else{
                // This gesture positions the start; its displacement only
                // sets the signed length. Use the same point during hover,
                // drag preview and commit, without snapping the drag tip.
                let lock=settings["lock_snaps"]==true;
                let snap=if snap_distance>0.{
                    capture_match(ctx,a,snap_distance/ctx.view.scale,paper::PaperSnap::Off,lock)?
                        .filter(|m|m.hit.kind!=SnapKind::Curve)
                }else{None};
                if let Some(m)=snap.as_ref().filter(|_|lock){
                    if let Some(point)=&m.target{
                        anchors.push((1,CapturedTarget::Anchor(point.clone())));
                    }else if let Some(relation)=&m.intersection{
                        anchors.push((1,CapturedTarget::Crossing{relation:relation.clone(),point:m.hit.point}));
                    }
                }
                let origin=snap.as_ref().map_or(a,|m|m.hit.point);
                let projected=(b-a).dot(direction);
                let length=if projected.abs()*ctx.view.scale>=2.{projected}else{
                    crate::geometry::straight_reference_length(ctx,&target)?.filter(|n|n*ctx.view.scale>=2.).unwrap_or(76./ctx.view.scale)
                };
                (vec![origin,origin+direction*length],snap.map(|m|m.hit))
            };
            return Ok(Some(Command::Capture{points,snap,anchors,intersection:None}));
        }
        let anchors=vec![(0,CapturedTarget::Anchor(target))];
        let mut points=vec![at];
        if !prior.is_empty()||(!hover&&!is_tap(samples,3.)){
            // Use relative motion for a drag that started within the capture
            // halo. A second tap instead projects its absolute position.
            let origin=if prior.is_empty(){a}else{at};
            let raw=b-origin;
            let length=raw.dot(direction);
            if length.abs()*ctx.view.scale<2.{
                if !prior.is_empty(){return Ok(None);}
            }else{
                points.push(at+direction*length);
            }
        }
        Ok(Some(Command::Capture{points,snap:Some(hit),anchors,intersection:None}))
    }

    pub(crate) fn capture(&self,ctx:&ToolRead<'_>,samples:&[PointerSample],prior:Vec<Point>)->Result<Command>{
        let settings=self.settings_for(ctx.settings,ctx.profile)?;
        let lock=settings["lock_snaps"].as_bool().unwrap_or(false);
        let tolerance=settings["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance())/ctx.view.scale;
        if prior.is_empty()&&self.places_point()&&tolerance>0.{
            let (_,at)=gesture_points(samples,ctx)?;
            if let Some(m)=ctx.snap_match(at,tolerance)?{
                if let Some(target)=&m.target{
                    let target=canonical_point_target(ctx.contributions,ctx.document,target)?;
                    if target.feature.coordinate.is_null()&&ctx.document.editable_object(target.object_id).is_some_and(|o|o.type_id==self.0.object().id()){
                        return Ok(Command::ReusePoint{id:target.object_id,snap:Some(m.hit)});
                    }
                }
                if lock&&m.hit.kind==SnapKind::Intersection{
                    let relation=m.intersection.ok_or("intersection curve has no persistent feature identity")?;
                    return Ok(Command::Capture{points:vec![m.hit.point],snap:Some(m.hit),anchors:Vec::new(),intersection:Some(relation)});
                }
            }
        }
        let flow=self.0.capture_flow(&settings);
        flow.validate()?;
        let handles=if lock{flow.bindings()}else{&[]};
        // Position only keeps snapping as a placement aid without binding
        // the independent first arm back to the guide.
        let lock_slot=|index|!(ctx.settings["position_only"]==true&&index==1)
            &&handles.iter().any(|(slot,_)|*slot==index);
        let anchors=captured_anchors(ctx.settings)?;
        if ctx.settings["position_only"]!=true&&tolerance>0.&&is_tap(samples,3.){
            if let Some(reuse)=flow.baseline_mode().filter(|mode|
                prior.is_empty()||(*mode==BaselineReuse::Direction&&prior.len()==1)){
                let (at,_)=gesture_points(samples,ctx)?;
                if let Some(m)=ctx.snap_match(at,tolerance)?{
                    // Named points and intersections take precedence. Angle
                    // can subsequently pick a line through the chosen point.
                    if let (SnapKind::Curve,Some(source))=(m.hit.kind,m.target){
                        let pair=match reuse{
                            BaselineReuse::Direction=>{
                                let vertex=prior.first().copied().unwrap_or(m.hit.point);
                                let side=(!prior.is_empty()).then_some(m.hit.point);
                                crate::geometry::affine_baseline(ctx,&source,vertex,side)?
                                    .map(|(binding,end)|[(source,vertex),(binding,end)])
                            }
                            BaselineReuse::Segment|BaselineReuse::CenteredSegment=>
                                crate::geometry::affine_segment(ctx,&source,reuse==BaselineReuse::CenteredSegment)?,
                        };
                        if let Some([(position_source,vertex),(direction_source,first)])=pair{
                            let mut anchors=anchors;
                            // The picked source is draft input. The setting
                            // at commit decides whether it becomes a relation.
                            if prior.is_empty(){anchors.push((0,CapturedTarget::Anchor(position_source)));}
                            anchors.push((1,CapturedTarget::Baseline{direction_source}));
                            return Ok(Command::Capture{points:vec![vertex,first],snap:Some(m.hit),anchors,intersection:None});
                        }
                    }
                }
            }
        }
        let (points,snap,anchors)=collect(tolerance,self.paper_mode(&settings),flow.steps(),prior,anchors,lock_slot,samples,ctx,|index,prior,raw|{
            if settings["snap_property"].as_str().is_none_or(|p|p=="off"){return Ok(raw);}
            let format=ctx.measurement_format_at(prior.first().copied().unwrap_or(raw),false)?;
            Ok(self.0.capture_mapping(index,prior,&settings,format).map_or(raw,|mapping|mapping.apply(raw,&settings)))
        },|index,anchor,raw,target|self.0.constrain_tangent(index,anchor,raw,target,samples,ctx,&settings))?;
        Ok(Command::Capture{points,snap,anchors,intersection:None})
    }
    pub(crate) fn selected_adjustment_accepts(&self,ctx:&ToolRead<'_>,samples:&[PointerSample])->Result<bool>{
        let (a,_)=gesture_points(samples,ctx)?;
        if !is_tap(samples,8.*ctx.input_precision){return Ok(false);}
        let mut selected=false;
        for &id in ctx.selection{
            let Some(o)=editable(ctx,id)else{continue;};
            if !self.editable_target(ctx,o)?{continue;}
            selected=true;
            let tolerance=ctx.control_tolerance(8.);
            if handle_positions(ctx,o)?.iter().any(|h|h.contact_with_precision(o.transform,a,ctx.view,ctx.input_precision).is_some()){
                return Ok(false);
            }
            if let Some(g)=provider(ctx,o).and_then(|p|p.geometry()){
                if g.anchors(o.schema,&o.payload)?.iter().any(|p|dist(a,o.transform.apply(*p))<=tolerance)||
                   g.curves(o.schema,&o.payload)?.iter().any(|c|c.project(a,o.transform).is_some_and(|p|p.distance<=tolerance)){
                    return Ok(false);
                }
            }else{return Ok(false);}
        }
        Ok(selected)
    }
    pub(crate) fn scenario_variants(&self)->Result<Vec<(ScenarioMethod,Value,Vec<u8>)>>{
        let mut methods=self.0.representations();
        if methods.is_empty(){methods.push(("Default",json!({})));}
        let default=resolve_parameters(&self.0.construction_parameters(),&Value::Null)?;
        if !methods.iter().any(|(_,s)|resolve_parameters(&self.0.construction_parameters(),s).ok().as_ref()==Some(&default)){
            methods.insert(0,("Default",default));
        }
        let mut out=vec![];
        for (label,settings) in methods{
            let settings=resolve_parameters(&self.0.construction_parameters(),&settings)?;
            let full=resolve_parameters(&self.parameters_for(InteractionProfile::Normal),&settings)?;
            let captures=self.0.capture_flow(&full).steps();
            let mut combinations=vec![Vec::new()];
            for capture in captures{
                let modes:&[u8]=if *capture==Capture::Endpoints{&[0,1,2]}else{&[0]};
                combinations=combinations.into_iter().flat_map(|prior|modes.iter().map(move|mode|{let mut p=prior.clone();p.push(*mode);p})).collect();
            }
            for modes in combinations{
                let gestures=captures.iter().zip(&modes).map(|(c,m)|match(c,m){
                    (Capture::Point,_)=>"point-tap",
                    (Capture::Tangent,_)=>"tangent-drag",
                    (Capture::Endpoints,0)=>"endpoint-drag",
                    (Capture::Endpoints,1)=>"endpoint-taps",
                    _=>"endpoint-tap-drag",
                }).collect::<Vec<_>>().join("+");
                let method=ScenarioMethod::pointer(format!("{label}/{gestures}{}",if self.0.confirm_required(&full){"+confirm"}else{""}));
                out.push((method,settings.clone(),modes));
            }
        }
        Ok(out)
    }
    pub(crate) fn can_attach(&self,settings:&Value)->bool{
        self.0.capture_flow(settings).can_attach()
    }
    fn parameters(&self)->Vec<Parameter>{let mut p=self.0.construction_parameters();p.extend(self.0.capture_parameters());if self.offers_paper_snap(){p.push(Parameter::choice("snap_to_paper","Snap to paper",json!("off"),vec![
        ("Off",json!("off")),("Lines",json!("lines")),("Points",json!("points")),("Both",json!("both"))
    ]).describe("Use nearby paper marks when no construction or artwork target is available. Paper does not create links."));}if self.can_attach(&Value::Null)||self.0.representations().iter().any(|(_,method)|self.can_attach(method)){p.push(Parameter::toggle("lock_snaps","Stay attached",false).describe("Keep snapped points and shapes attached when the geometry they snapped to moves."));}p.extend(self.0.outline_parameters());if self.0.offers_solid_fill()&&!self.0.shows_references(){
        // Same active color and opacity, no second object or Fill transaction.
        if let Some(width)=p.iter_mut().find(|p|p.key=="width"){*width=width.clone().visible_when("solid_fill",json!(false));}
        p.push(Parameter::toggle("solid_fill","Solid fill",false).describe("Paint the whole shape with the current color instead of drawing an outline.")
            .quick("M 5 5 H 19 V 19 H 5 Z"));
    }if self.0.shows_references(){p.push(Parameter::toggle("angle_radians","Angles in radians",false));}p}
    pub(crate) fn profile(&self,profile:InteractionProfile)->InteractionProfile{
        // Choosing an explicit reference tool is itself construction intent.
        if self.0.shows_references(){InteractionProfile::Construction}else{profile}
    }
    pub(crate) fn parameters_for(&self,profile:InteractionProfile)->Vec<Parameter>{
        let profile=self.profile(profile);
        let mut p=self.parameters();
        for parameter in &mut p{
            match parameter.key{
                "snap_property"=>{
                    let choices=match &parameter.kind{ParameterKind::Choice{choices}|ParameterKind::IconChoice{choices,..}=>choices,_=>continue};
                    let value=if profile.is_construction()&&choices.iter().any(|(_,v)|v=="angle"){"angle"}else{"off"};
                    if choices.iter().any(|(_,v)|v==value){parameter.default=json!(value);}
                }
                "lock_snaps"=>parameter.default=json!(profile.is_construction()),
                "rotation_step"=>parameter.default=json!(profile.angle_step()),
                "rotation_guide_angle"=>parameter.default=json!(profile.alignment_angle()),
                _=>{}
            }
        }
        self.0.interaction_defaults(profile,&mut p);
        p.push(alignment_parameter(profile));
        p.push(Parameter::number("geometry_snap_distance","Geometry capture distance (px)",profile.snap_distance(),0.,32.,&[0.,3.,5.,8.,12.,20.]).advanced());
        p
    }
    pub(crate) fn editable_target(&self,ctx:&ToolRead<'_>,o:&Object)->Result<bool>{
        if o.type_id==self.0.object().id(){return Ok(true);}
        // A selected shape from a previous tool must remain available as
        // a snap target, not hijack the first stroke of the new tool.
        // Cross-tool edits require selection by this tool explicitly.
        Ok(self.0.shows_references()&&ctx.settings["edit_reference"].as_u64()==Some(o.id)&&is_editable_reference(ctx,o)?)
    }
    pub(crate) fn settings_for(&self,s:&Value,profile:InteractionProfile)->Result<Value>{resolve_parameters(&self.parameters_for(profile),s.get("style").unwrap_or(&Value::Null))}
    pub(crate) fn radians(&self,s:&Value)->bool{s["style"]["angle_radians"].as_bool().unwrap_or(false)}
    pub(crate) fn captures(&self,s:&Value,profile:InteractionProfile)->Result<&'static [Capture]>{Ok(self.0.capture_flow(&self.settings_for(s,profile)?).steps())}
    pub(crate) fn outline(&self,settings:&Value,profile:InteractionProfile)->Result<Option<OutlineStyle>>{
        if self.0.outline_color().is_none(){return Ok(None);}
        // Resolve the complete tool schema; outline decoding ignores the
        // construction-specific keys rather than treating them as invalid.
        Ok(Some(OutlineStyle::from_settings(self.settings_for(settings,profile)?)?))
    }
    pub(crate) fn needs_confirm(&self,s:&Value,profile:InteractionProfile)->Result<bool>{Ok(self.0.confirm_required(&self.settings_for(s,profile)?))}
    pub(crate) fn draft_transform(&self,s:&Value)->Transform{serde_json::from_value(s["draft_transform"].clone()).unwrap_or_default()}
    pub(crate) fn rotation_frame(&self,p:&[Point],ctx:&ToolRead<'_>,t:Transform)->Result<Option<SelectionFrame>>{Ok(self.0.draft_rotation_bounds(p,&self.settings_for(ctx.settings,ctx.profile)?).map(|bounds|SelectionFrame{bounds,transform:t}))}
    pub(crate) fn draft_controls(&self,p:&[Point],ctx:&ToolRead<'_>,t:Transform)->Result<Vec<CanvasControl>>{
        let mut controls=self.0.draft_controls(p,&self.settings_for(ctx.settings,ctx.profile)?,ctx.view);
        for c in &mut controls{c.radius*=ctx.input_precision;c.position=t.apply(c.position);if let ControlTarget::Segment{end}=c.target{c.target=ControlTarget::Segment{end:t.apply(end)};}if let ControlGesture::DragAlong{axis}=c.gesture{c.gesture=ControlGesture::DragAlong{axis:delta(t.apply(Point::new(0.,0.)),t.apply(axis))};}}
        Ok(controls)
    }
    pub(crate) fn draw_capture_guides(&self,p:&[Point],ctx:&ToolRead<'_>,out:&mut Vec<Primitive>)->Result<()>{
        if let Some(paths)=self.0.capture_guides(p,&self.settings_for(ctx.settings,ctx.profile)?,ctx.view){out.extend(paths);}else{guides(p,self.captures(ctx.settings,ctx.profile)?,ctx.view,out);}
        Ok(())
    }
    pub(crate) fn count(&self,s:&Value,profile:InteractionProfile)->Result<usize>{Ok(self.captures(s,profile)?.iter().map(|c|c.arity()).sum())}
    pub(crate) fn shape(&self,points:&[Point],s:&Value,profile:InteractionProfile)->Result<ObjectDraft>{
        let mut shape=self.0.build(points,&self.settings_for(s,profile)?)?;
        shape.transform=shape.transform.then(self.draft_transform(s));
        self.0.object().validate(1,&shape.payload)?;
        if !shape.transform.0.iter().all(|v|v.is_finite()){return Err("invalid shape transform".into());}
        Ok(shape)
    }
    pub(crate) fn insert(&self,ctx:&mut ToolContext<'_>,mut shape:ObjectDraft,captured:bool,select:bool,anchors:CapturedAnchors,intersection:Option<CurveIntersection>)->Result<()>{
        let settings=self.settings_for(ctx.settings,ctx.profile)?;
        let flow=self.0.capture_flow(&settings);
        flow.validate()?;
        if captured&&settings["lock_snaps"]==true&&borrowed_baseline(&anchors).is_some(){
            self.0.finish_attached_baseline(&mut shape)?;
        }
        self.0.object().validate(1,&shape.payload)?;
        let reference_type=if captured&&!self.0.shows_references(){self.0.linked_reference_type()}else{None};
        let mut bindings=Vec::new();
        let mut attached_axis=None;
        let mut attached_direction=None;
        if captured{
            let lock=settings["lock_snaps"].as_bool().unwrap_or(false);
            let handles=flow.bindings();
            if lock{
                if let Some((pointer,from,to))=flow.curve_direction{
                    let Some((_,CapturedTarget::Anchor(target)))=anchors.iter().find(|(i,_)|*i==0)
                        else{return Err("missing direction source".into());};
                    let (at,tangent)=crate::geometry::resolve_curve_direction(ctx.contributions,ctx.document,target)?
                        .ok_or("direction source is unavailable")?;
                    let editing=self.0.object().editing().ok_or("missing direction editing")?;
                    let controls=editing.handles(1,&shape.payload)?;
                    let end=controls.iter().find(|h|h.key==to).ok_or("missing direction endpoint")?;
                    let origin=if pointer.through_point(){
                        shape.transform.apply(controls.iter().find(|h|h.key==from).ok_or("missing direction origin")?.position)
                    }else{at};
                    let delta=shape.transform.apply(end.position)-origin;
                    let degrees=pointer.degrees;
                    let length=delta.dot(curve_axis(tangent,degrees));
                    if !length.is_finite()||length==0.{return Err("invalid direction length".into());}
                    let position=if pointer.through_point(){
                        match anchors.iter().find(|(slot,_)|*slot==1).map(|(_,target)|target){
                            Some(CapturedTarget::Anchor(anchor))=>Some(canonical_point_target(ctx.contributions,ctx.document,anchor)?),
                            Some(CapturedTarget::Crossing{relation,point})=>{
                                if let Some(type_id)=flow.crossing_type(){
                                    let anchor=insert_independent_point(ctx.contributions,ctx.document,ctx.layer,type_id,*point)?;
                                    ctx.document.bind_intersection(anchor.object_id,relation.clone())?;
                                    Some(anchor)
                                }else{None}
                            }
                            _=>None,
                        }
                    }else{None};
                    let source=position.map(|position|{
                        bindings.push((from,position));
                        DIRECTION_SOURCE.to_owned()
                    });
                    bindings.push((if source.is_some(){DIRECTION_SOURCE}else{from},target.clone()));
                    attached_direction=Some(DirectionBinding{from:from.into(),to:to.into(),degrees,length,through_point:pointer.through_point(),source});
                }
                if let Some(origin)=flow.attached_axis_origin(){
                    if let (Some((_,CapturedTarget::Anchor(start))),Some(end))=
                        (anchors.iter().find(|(i,_)|*i==0),borrowed_baseline(&anchors)){
                        bindings.push((BASE_ORIGIN,start.clone()));
                        bindings.push((BASE_DIRECTION,end.clone()));
                        attached_axis=Some(origin);
                    }
                }
            }
            let factory=if self.0.shows_references()||reference_type.is_some(){flow.defining_point}else{None};
            let controls=if factory.is_some(){
                self.0.object().editing().ok_or("defining points require editable handles")?.handles(1,&shape.payload)?
            }else{vec![]};
            for &(index,handle) in handles{
                let captured=anchors.iter().find(|(i,_)|lock&&*i==index).map(|(_,target)|target);
                let mut bound=false;
                match captured{
                    Some(CapturedTarget::Anchor(target))=>{
                        let target=if self.0.shows_references()||reference_type.is_some(){canonical_point_target(ctx.contributions,ctx.document,target)?}else{target.clone()};
                        bindings.push((handle,target));bound=true;
                    }
                    Some(CapturedTarget::Baseline{direction_source})=>{
                        bindings.push((handle,direction_source.clone()));bound=true;
                    }
                    Some(CapturedTarget::Crossing{relation,point})=>{
                        if let Some(type_id)=flow.crossing_type(){
                            let target=insert_independent_point(ctx.contributions,ctx.document,ctx.layer,type_id,*point)?;
                            ctx.document.bind_intersection(target.object_id,relation.clone())?;
                            bindings.push((handle,target));bound=true;
                        }
                    }
                    None=>{}
                }
                if !bound{if let Some(type_id)=factory{
                    let control=controls.iter().find(|c|c.key==handle).ok_or("missing defining point control")?;
                    let world=shape.transform.apply(control.position);
                    // Insert dependencies first, keeping the constructed
                    // shape last in stacking and scenario expectations.
                    let target=insert_independent_point(ctx.contributions,ctx.document,ctx.layer,type_id,world)?;
                    ctx.document.set_object_lifetime(target.object_id,crate::ObjectLifetime::OwnedByGeometryUsers)?;
                    bindings.push((handle,target));
                }}
            }
        }
        let source=if let Some(type_id)=reference_type{
            let provider=ctx.contributions.objects.get(type_id).ok_or("missing paired reference provider")?;
            provider.0.validate(1,&shape.payload)?;
            if self.0.object().apply_source_geometry(1,&shape.payload,type_id,1,&shape.payload)?.is_none(){
                return Err("appearance does not consume paired geometry".into());
            }
            let source=ctx.document.insert(ctx.layer,type_id,1,shape.payload.clone())?;
            ctx.document.set_transform(source,shape.transform)?;
            Some(source)
        }else{None};
        let id=ctx.document.insert(ctx.layer,self.0.object().id(),1,shape.payload)?;
        ctx.document.set_transform(id,shape.transform)?;
        if captured{
            let mut method:serde_json::Map<String,Value>=self.0.construction_parameters().into_iter().map(|p|(p.key.to_string(),settings[p.key].clone())).collect();
            if let Some(binding)=attached_direction{method.insert("attached_direction".into(),serde_json::to_value(binding)?);}
            if let Some(origin)=attached_axis{method.insert("attached_axis".into(),serde_json::to_value(origin)?);}
            ctx.document.set_construction(id,Value::Object(method.clone()))?;
            if let Some(source)=source{
                ctx.document.set_construction(source,Value::Object(method))?;
                ctx.document.bind_path_source(id,source)?;
            }
            for (handle,target) in bindings{ctx.document.bind_geometry(source.unwrap_or(id),handle,target)?;}
        }
        if let Some(relation)=intersection{
            if !self.0.shows_references()||self.0.object().geometry().and_then(|g|g.independent_point_handle()).is_none(){
                return Err("intersection requires a construction point receiver".into());
            }
            ctx.document.bind_intersection(id,relation)?;
        }
        if let Some(style)=self.outline(ctx.settings,ctx.profile)?{ctx.document.set_outline(id,style)?;}
        if let Some(settings)=ctx.settings.as_object_mut(){settings.remove("points");settings.remove("draft_transform");settings.remove("anchors");settings.remove("position_only");}
        if captured {
            ctx.selection.clear();
            if select {ctx.selection.insert(id);}
            if let Some(s)=ctx.settings.as_object_mut(){s.remove("edit_reference");s.remove("adjust_reference");}
            if select&&self.0.shows_references(){
                if ctx.settings.is_null(){*ctx.settings=json!({});}
                ctx.settings["adjust_reference"]=json!(id);
            }
        }
        Ok(())
    }
}
