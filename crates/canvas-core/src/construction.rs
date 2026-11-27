//! Optional construction adapter. Plugins define geometry, not pointer lifecycles.
use super::*;
use serde_json::json;

/// Closed input vocabulary, not a list of shapes. Endpoint strokes may also
/// be entered with two taps; tangent strokes preserve the raw direction.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum Capture { Point, Endpoints, Tangent }
impl Capture { fn arity(self)->usize {if self==Self::Point{1}else{2}} }

#[derive(Clone,Debug,Serialize,Deserialize)]
pub struct ObjectDraft {pub payload:Value,pub transform:Transform}
impl ObjectDraft {
    pub fn local(payload:Value)->Self{Self{payload,transform:Transform::default()}}

}
/// Open behavior. No shape registry or privileged builtin implementation.
pub trait Construction: Send + Sync {
    fn object(&self)->&dyn ObjectType;
    /// A draft may remain editable after its initial capture. Controls use the
    /// same point/segment vocabulary as ordinary object editing.
    fn confirm_required(&self,_settings:&Value)->bool{false}
    /// Optional local frame for rotation of a complete, uncommitted draft.
    /// Providers that do not want a rotation control return None.
    fn draft_rotation_bounds(&self,_points:&[Point],_settings:&Value)->Option<[f64;4]>{None}
    fn draft_controls(&self,_points:&[Point],_settings:&Value,_view:Viewport)->Vec<CanvasControl>{vec![]}
    fn edit_draft(&self,_points:&[Point],_key:&str,_delta:Point,_settings:&Value)->Result<Vec<Point>>{Err("unknown draft control".into())}
    fn construction_parameters(&self)->Vec<Parameter>{vec![]}
    fn tool_id(&self)->&'static str;
    fn label(&self)->&'static str;
    fn icon(&self)->Option<&'static str>{None}
    fn group(&self)->Option<ToolGroup>{None}
    fn captures(&self,settings:&Value)->&'static [Capture];
    /// Optional semantic instruction per capture; generic wording is the fallback.
    fn capture_hint(&self,_step:usize,_settings:&Value)->Option<&'static str>{None}
    fn build(&self,points:&[Point],settings:&Value)->Result<ObjectDraft>;
    /// Optional outline controls, not a requirement for arbitrary objects.
    fn outline_color(&self)->Option<[u8;3]>{None}
    fn shows_references(&self)->bool{false}
}
/// Reusable adapter: an ordinary shape definition can instead be placed
/// as a reference, with its own contribution IDs and no visible paint.
pub struct ReferenceConstruction<S>{
    pub shape:S,pub object_id:&'static str,pub tool_id:&'static str,pub label:&'static str,
}
impl<S:Construction> ObjectType for ReferenceConstruction<S>{
    fn id(&self)->&'static str{self.object_id}
    fn validate(&self,s:u32,v:&Value)->Result<()>{self.shape.object().validate(s,v)}
    fn render(&self,_:u32,_:&Value,_:&mut Vec<Primitive>)->Result<()>{Ok(())}
    fn geometry(&self)->Option<&dyn GeometryProvider>{self.shape.object().geometry()}
    fn editing(&self)->Option<&dyn PayloadEditing>{self.shape.object().editing()}
    fn present(&self,s:PresentationSubject<'_>,out:&mut Presentation)->Result<()>{self.shape.object().present(s,out)}
    fn reference_paths(&self,s:u32,v:&Value)->Result<Option<Vec<Primitive>>>{
        let mut paths=vec![];self.shape.object().render(s,v,&mut paths)?;Ok(Some(paths))
    }
}
impl<S:Construction> Construction for ReferenceConstruction<S>{
    fn object(&self)->&dyn ObjectType{self}
    fn confirm_required(&self,s:&Value)->bool{self.shape.confirm_required(s)}
    fn draft_rotation_bounds(&self,p:&[Point],s:&Value)->Option<[f64;4]>{self.shape.draft_rotation_bounds(p,s)}
    fn draft_controls(&self,p:&[Point],s:&Value,v:Viewport)->Vec<CanvasControl>{self.shape.draft_controls(p,s,v)}
    fn edit_draft(&self,p:&[Point],k:&str,d:Point,s:&Value)->Result<Vec<Point>>{self.shape.edit_draft(p,k,d,s)}
    fn construction_parameters(&self)->Vec<Parameter>{self.shape.construction_parameters()}
    fn captures(&self,s:&Value)->&'static [Capture]{self.shape.captures(s)}
    fn capture_hint(&self,step:usize,s:&Value)->Option<&'static str>{self.shape.capture_hint(step,s)}
    fn build(&self,p:&[Point],s:&Value)->Result<ObjectDraft>{self.shape.build(p,s)}
    fn tool_id(&self)->&'static str{self.tool_id}
    fn label(&self)->&'static str{self.label}
    fn icon(&self)->Option<&'static str>{self.shape.icon()}
    fn group(&self)->Option<ToolGroup>{Some(ToolGroup{id:"canvas.construction.references",label:"Construction guides"})}
    fn shows_references(&self)->bool{true}
}
/// Contributions use the same registry as all other object and tool types.
pub fn register_reference<S:Construction+'static>(r:&mut phenix_plugin::Registrar,make:impl Fn()->S,object_id:&'static str,tool_id:&'static str,label:&'static str)->std::result::Result<(),phenix_plugin::Failure>{
    r.add(ObjectContribution(Box::new(ReferenceConstruction{shape:make(),object_id,tool_id,label})))?;
    r.add(ToolContribution(Box::new(ConstructionTool(ReferenceConstruction{shape:make(),object_id,tool_id,label}))))
}
/// Pure payload editing. Unlike document-context actions, a control here
/// computes a replacement payload from an absolute object-local position.
/// Both use the same presentation and hit-test vocabulary.
pub trait PayloadEditing:Send+Sync{
    fn handles(&self,schema:u32,payload:&Value)->Result<Vec<CanvasControl>>;
    fn edit(&self,schema:u32,payload:&Value,key:&str,position:Point)->Result<Value>;
    /// Optional local construction lines, visible only during editing.
    fn guide_lines(&self,_schema:u32,_payload:&Value)->Result<Vec<(Point,Point)>>{Ok(vec![])}
    /// Providers own the semantics and presentation of their editing guides.
    fn present_guides(&self,s:PresentationSubject<'_>,view:Viewport,out:&mut Vec<Primitive>)->Result<()>{
        for (a,b) in self.guide_lines(s.schema,s.payload)?{
            let a=s.transform.apply(a);let b=s.transform.apply(b);let len=dist(a,b);
            let count=(len/(5./view.scale)).ceil().min(2048.) as usize;
            if len>0.&&count>0{
                let mut commands=vec![];
                for i in (0..count).step_by(2){
                    let at=|t:f64|Point::new(a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t);
                    commands.push(PathCommand::Move(at(i as f64/count as f64)));
                    commands.push(PathCommand::Line(at((i+1).min(count) as f64/count as f64)));
                }
                out.push(stroke(Color(70,140,230),1./view.scale,commands));
            }
        }
        Ok(())
    }
    /// Same-type representation changes. A provider decides whether a
    /// conversion exists, how it changes geometry and whether it loses data.
    fn conversions(&self,_s:PresentationSubject<'_>)->Result<Vec<RepresentationConversion>>{Ok(vec![])}
}

#[derive(Clone,Debug)]
pub struct RepresentationConversion{
    pub key:String,
    pub label:String,
    pub draft:ObjectDraft,
    pub warning:Option<String>,
}
pub fn conversion_choices(ctx:&ToolRead<'_>,id:u64)->Result<Vec<MenuChoice>>{
    let Some(o)=editable(ctx,id)else{return Ok(vec![]);};
    let Some(editing)=provider(ctx,o).and_then(|p|p.editing())else{return Ok(vec![]);};
    Ok(editing.conversions(PresentationSubject{schema:o.schema,payload:&o.payload,transform:o.transform})?.into_iter().map(|c|{
        let label=if let Some(w)=&c.warning{format!("{} — WARNING: {w}",c.label)}else{c.label};
        MenuChoice{label,input:json!({"convert":{"id":id,"key":c.key,"accept_loss":c.warning.is_some()}})}
    }).collect())
}
/// Re-resolve the proposal against the current object. The caller must
/// explicitly accept loss; the plugin never trusts caller-supplied geometry.
pub fn apply_conversion(ctx:&mut ToolContext<'_>,input:&Value,only_type:Option<&str>)->Result<()>{
    let id=input["id"].as_u64().ok_or("missing conversion object")?;
    let key=input["key"].as_str().ok_or("missing conversion key")?;
    let read=ctx.read();
    let o=editable(&read,id).ok_or("object not editable")?;
    if only_type.is_some_and(|t|t!=o.type_id){return Err("wrong conversion type".into());}
    let p=provider(&read,o).ok_or("missing provider")?;
    let c=p.editing().ok_or("object has no editing capability")?.conversions(PresentationSubject{schema:o.schema,payload:&o.payload,transform:o.transform})?.into_iter().find(|c|c.key==key).ok_or("conversion unavailable")?;
    if c.warning.is_some()&&input["accept_loss"].as_bool()!=Some(true){return Err(c.warning.unwrap().into());}
    p.validate(o.schema,&c.draft.payload)?;
    apply_adjustment(ctx,&Adjustment{id,transform:c.draft.transform,payload:Some(c.draft.payload)})

}

fn dist(a:Point,b:Point)->f64{(a.x-b.x).hypot(a.y-b.y)}
fn delta(a:Point,b:Point)->Point{Point::new(b.x-a.x,b.y-a.y)}
fn finite(p:Point)->bool{p.x.is_finite()&&p.y.is_finite()}
fn points(ctx:&ToolRead<'_>)->Result<Vec<Point>>{
    if let Some(p)=ctx.settings.get("points"){Ok(serde_json::from_value(p.clone())?)}else{Ok(vec![])}
}
fn stroke(color:Color,width:f64,commands:Vec<PathCommand>)->Primitive{
    Primitive::Path{commands,fill:None,stroke:Some(Stroke{color,width,opacity:1.})}
}
fn dot(p:Point,view:Viewport,color:Color)->Primitive{
    stroke(color,8./view.scale,vec![PathCommand::Move(p),PathCommand::Line(Point::new(p.x+0.001/view.scale,p.y))])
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
fn collect(captures:&[Capture],mut points:Vec<Point>,samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<(Vec<Point>,Option<SnapHit>)>{
    let a=ctx.view.to_document(samples.first().ok_or("empty gesture")?.position);
    let b=ctx.view.to_document(samples.last().ok_or("empty gesture")?.position);
    if !finite(a)||!finite(b){return Err("invalid pointer".into());}
    let tap=dist(a,b)*ctx.view.scale<=3.;
    let mut feedback=None;
    let mut snap=|p|->Result<Point>{feedback=ctx.snap_hit(p,8./ctx.view.scale)?;Ok(feedback.map_or(p,|h|h.point))};
    let mut start=0;
    for c in captures{
        let end=start+c.arity();
        if points.len()<end{
            match c{
                Capture::Point=>points.push(snap(b)?),
                Capture::Endpoints=>{
                    let has_start=points.len()>start;
                    if !has_start{points.push(snap(a)?);}
                    // A tap supplies only the first endpoint; a following tap
                    // or drag supplies the second one.
                    if has_start||!tap{points.push(snap(b)?);}
                }
                Capture::Tangent=>{
                    let anchor=snap(a)?;
                    points.push(anchor);
                    points.push(Point::new(anchor.x+b.x-a.x,anchor.y+b.y-a.y));
                }
            }
            return Ok((points,feedback));
        }
        start=end;
    }
    Err("construction already complete".into())
}
#[derive(Clone,Debug,Serialize,Deserialize)]
#[serde(tag="kind",rename_all="snake_case")]
enum Command { Capture{points:Vec<Point>,#[serde(default)] snap:Option<SnapHit>,#[serde(default)] frame:Option<Transform>}, Adjust{edit:Adjustment}, Select{id:u64}, Remove{id:u64}, Back, Cancel, Confirm }

pub struct ConstructionTool<S:Construction>(pub S);
impl<S:Construction> ConstructionTool<S>{
    fn parameters(&self)->Vec<Parameter>{let mut p=self.0.construction_parameters();if let Some(c)=self.0.outline_color(){p.extend(OutlineStyle::parameters(c));}if self.0.shows_references(){p.push(Parameter::toggle("angle_radians","Angles in radians",false));}p}
    fn radians(&self,s:&Value)->bool{s["style"]["angle_radians"].as_bool().unwrap_or(false)}
    fn settings(&self,s:&Value)->Result<Value>{resolve_parameters(&self.parameters(),s.get("style").unwrap_or(&Value::Null))}
    fn captures(&self,s:&Value)->Result<&'static [Capture]>{Ok(self.0.captures(&self.settings(s)?))}
    fn outline(&self,settings:&Value)->Result<Option<OutlineStyle>>{
        if self.0.outline_color().is_none(){return Ok(None);}
        // Resolve the complete tool schema; outline decoding ignores the
        // construction-specific keys rather than treating them as invalid.
        Ok(Some(serde_json::from_value(self.settings(settings)?)?))
    }
    fn needs_confirm(&self,s:&Value)->Result<bool>{Ok(self.0.confirm_required(&self.settings(s)?))}
    fn draft_controls(&self,p:&[Point],ctx:&ToolRead<'_>)->Result<Vec<CanvasControl>>{Ok(self.0.draft_controls(p,&self.settings(ctx.settings)?,ctx.view))}
    fn count(&self,s:&Value)->Result<usize>{Ok(self.captures(s)?.iter().map(|c|c.arity()).sum())}
    fn draft_transform(&self,s:&Value)->Result<Transform>{
        Ok(s.get("draft_frame").map(|v|serde_json::from_value(v.clone())).transpose()?.unwrap_or_default())
    }
    fn rotation_frame(&self,p:&[Point],settings:&Value,t:Transform)->Result<Option<SelectionFrame>>{
        if !self.needs_confirm(settings)?||p.len()!=self.count(settings)?{return Ok(None);}
        Ok(self.0.draft_rotation_bounds(p,&self.settings(settings)?).map(|bounds|SelectionFrame{bounds,transform:t}))
    }
    fn shape(&self,points:&[Point],s:&Value)->Result<ObjectDraft>{self.shape_in_frame(points,s,self.draft_transform(s)?)}
    fn shape_in_frame(&self,points:&[Point],s:&Value,t:Transform)->Result<ObjectDraft>{
        let mut shape=self.0.build(points,&self.settings(s)?)?;
        shape.transform=shape.transform.then(t);
        self.0.object().validate(1,&shape.payload)?;
        if !shape.transform.0.iter().all(|v|v.is_finite()){return Err("invalid shape transform".into());}
        Ok(shape)
    }
    fn insert(&self,ctx:&mut ToolContext<'_>,shape:ObjectDraft,select:bool)->Result<()>{
        self.0.object().validate(1,&shape.payload)?;
        let id=ctx.document.insert(ctx.layer,self.0.object().id(),1,shape.payload)?;
        ctx.document.set_transform(id,shape.transform)?;
        if let Some(style)=self.outline(ctx.settings)?{ctx.document.set_outline(id,style)?;}
        if let Some(settings)=ctx.settings.as_object_mut(){settings.remove("points");settings.remove("draft_frame");}
        if select{ctx.selection.clear();ctx.selection.insert(id);}
        Ok(())
    }
}
impl<S:Construction> Tool for ConstructionTool<S>{
    fn id(&self)->&'static str{self.0.tool_id()}
    fn label(&self)->&'static str{self.0.label()}
    fn icon(&self)->Option<&'static str>{self.0.icon()}
    fn group(&self)->Option<ToolGroup>{self.0.group()}
    fn gesture(&self)->Option<&dyn GestureTool>{Some(self)}
    fn has_menu(&self)->bool{true}
    fn parameter_panel(&self,ctx:&ToolRead<'_>)->Result<Option<ParameterPanel>>{
        ParameterPanel::new(self.parameters(),ctx.settings.get("style").unwrap_or(&Value::Null))
    }
    fn menu(&self,ctx:&ToolRead<'_>)->Result<Option<ToolMenu>>{
        let mut choices=parameter_choices(&self.parameters(),ctx.settings.get("style").unwrap_or(&Value::Null))?;
        choices.push(MenuChoice{label:"Cancel pending construction / selection".into(),input:json!({"construction":Command::Cancel})});
        Ok(Some(ToolMenu{title:format!("{} construction",self.0.label()),choices}))
    }
    fn interaction_status(&self,ctx:&ToolRead<'_>)->Result<Option<InteractionStatus>>{
        let points=points(ctx)?;
        let mut offset=0;
        for (step,capture) in self.captures(ctx.settings)?.iter().enumerate(){
            let end=offset+capture.arity();
            if points.len()<end{
                let hint=if *capture==Capture::Endpoints&&points.len()>offset{"Choose second point"}else{
                    self.0.capture_hint(step,&self.settings(ctx.settings)?).unwrap_or(match capture{
                        Capture::Point=>"Choose point",Capture::Endpoints=>"Drag between two points",Capture::Tangent=>"Drag from anchor in tangent direction"
                    })
                };
                let pending=!points.is_empty();
                return Ok(Some(InteractionStatus{hint:format!("{} · {}",step+1,hint),pending,
                    cancel:pending.then(||json!({"construction":Command::Cancel})),
                    back:pending.then(||json!({"construction":Command::Back})),confirm:None}));
            }
            offset=end;
        }
        if !points.is_empty()&&self.needs_confirm(ctx.settings)?{return Ok(Some(InteractionStatus{hint:"Adjust draft, then confirm".into(),pending:true,cancel:Some(json!({"construction":Command::Cancel})),back:Some(json!({"construction":Command::Back})),confirm:self.shape(&points,ctx.settings).ok().map(|_|json!({"construction":Command::Confirm}))}));}
        Ok(None)
    }
    fn touch_target(&self,ctx:&ToolRead<'_>,at:Point)->Result<bool>{
        let p=points(ctx)?;let t=self.draft_transform(ctx.settings)?;
        if self.rotation_frame(&p,ctx.settings,t)?.is_some_and(|f|dist(at,f.rotation_handle(ctx.view))<=9./ctx.view.scale){return Ok(true);}
        Ok(self.draft_controls(&p,ctx)?.iter().any(|c|c.contact(t,at,ctx.view).is_some()))
    }
    fn overlay(&self,ctx:&ToolRead<'_>,out:&mut Vec<Primitive>)->Result<()>{
        let points=points(ctx)?;
        let complete=!points.is_empty()&&points.len()==self.count(ctx.settings)?&&self.needs_confirm(ctx.settings)?;
        if self.0.shows_references()&&!complete{ctx.reference_overlay(out)?;}
        if points.is_empty(){
            for &id in ctx.selection{
                if let Some(o)=ctx.document.objects().iter().find(|o|o.id==id&&o.type_id==self.0.object().id()){
                    adjustment_overlay(ctx,id,out)?;
                    if self.0.shows_references(){present_details(self.0.object(),PresentationSubject{schema:o.schema,payload:&o.payload,transform:o.transform},ctx,self.radians(ctx.settings),out)?;}
                }
            }
        }else if complete{
            let p=self.preview(ctx,&json!({"construction":Command::Capture{points,snap:None,frame:None}}))?;
            for (t,paths) in p.groups{for primitive in paths{if let Primitive::Path{commands,fill,stroke}=primitive{out.push(Primitive::Path{commands:commands.iter().map(|p|p.transformed(t)).collect(),fill,stroke});}}}
            out.extend(p.paths);
        }else{guides(&points,self.captures(ctx.settings)?,ctx.view,out);}
        Ok(())
    }
    fn context_menu(&self,ctx:&ToolRead<'_>,at:Point)->Result<Option<ToolMenu>>{
        let hit=ctx.nearest_curve(at,10./ctx.view.scale)?;
        let Some(id)=hit.map(|h|h.object_id).filter(|id|editable(ctx,*id).is_some_and(|o|o.type_id==self.0.object().id())).or_else(||{
            ctx.selection.iter().copied().find(|id|editable(ctx,*id).is_some_and(|o|o.type_id==self.0.object().id())&&object_frame(ctx,editable(ctx,*id).unwrap()).ok().flatten().is_some_and(|f|f.contains(at)))
        })else{return Ok(None);};
        let mut choices=conversion_choices(ctx,id)?;
        if self.0.shows_references(){choices.push(MenuChoice{label:"Delete guide".into(),input:json!({"construction":Command::Remove{id}})});}
        if choices.is_empty(){return Ok(None);}
        Ok(Some(ToolMenu{title:self.0.label().into(),choices}))
    }
    fn apply(&self,ctx:&mut ToolContext<'_>,input:Value)->Result<()>{
        if let Some(settings)=input.get("settings"){
            let style=resolve_parameters(&self.parameters(),settings)?;
            let old=self.settings(ctx.settings)?;
            let mode_changed=self.0.construction_parameters().iter().any(|p|old[p.key]!=style[p.key]);
            if ctx.settings.is_null(){*ctx.settings=json!({});}
            if mode_changed{let s=ctx.settings.as_object_mut().unwrap();s.remove("points");s.remove("draft_frame");}
            ctx.settings["style"]=style;
            return Ok(());
        }
        if let Some(convert)=input.get("convert"){return apply_conversion(ctx,convert,Some(self.0.object().id()));}
        if let Some(command)=input.get("construction"){
            match serde_json::from_value::<Command>(command.clone())?{
                Command::Confirm=>{let p=points(&ctx.read())?;if !self.needs_confirm(ctx.settings)?||p.len()!=self.count(ctx.settings)?{return Err("no complete draft".into());}let shape=self.shape(&p,ctx.settings)?;self.insert(ctx,shape,true)}
                Command::Cancel=>{if let Some(s)=ctx.settings.as_object_mut(){s.remove("points");s.remove("draft_frame");}ctx.selection.clear();Ok(())}
                Command::Back=>{
                    let mut prior=points(&ctx.read())?;
                    let mut offset=0;
                    for capture in self.captures(ctx.settings)?{
                        let end=offset+capture.arity();
                        if prior.len()<=end{prior.truncate(offset);break;}
                        offset=end;
                    }
                    if let Some(s)=ctx.settings.as_object_mut(){
                        s.remove("draft_frame");if prior.is_empty(){s.remove("points");}else{s.insert("points".into(),serde_json::to_value(prior)?);}
                    }
                    Ok(())
                }
                Command::Select{id}|Command::Remove{id}=>{
                    if !self.0.shows_references()||!ctx.document.objects().iter().any(|o|o.id==id&&o.type_id==self.0.object().id()&&ctx.document.layers().iter().any(|l|l.id==o.layer&&l.visible&&!l.locked)){return Err("not an editable reference".into());}
                    if matches!(serde_json::from_value::<Command>(command.clone())?,Command::Remove{..}){ctx.document.remove(id)?;ctx.selection.clear();}
                    else{ctx.selection.clear();ctx.selection.insert(id);}
                    Ok(())
                }
                Command::Adjust{edit}=>{
                    if !ctx.document.objects().iter().any(|o|o.id==edit.id&&o.type_id==self.0.object().id()){return Err("wrong adjustment type".into());}
                    apply_adjustment(ctx,&edit)
                }
                Command::Capture{points,frame,..}=>{
                    if points.len()>self.count(ctx.settings)?||points.is_empty()||!points.iter().copied().all(finite){return Err("invalid capture".into());}
                    if let Some(t)=frame{
                        let [a,b,c,d,x,y]=t.0;
                        if ![a,b,c,d,x,y].iter().all(|v|v.is_finite())||(a*a+b*b-1.).abs()>1e-8||(c*c+d*d-1.).abs()>1e-8||(a*c+b*d).abs()>1e-8||(a*d-b*c-1.).abs()>1e-8||self.rotation_frame(&points,ctx.settings,t)?.is_none(){return Err("invalid draft rotation".into());}
                        if ctx.settings.is_null(){*ctx.settings=json!({});}
                        ctx.settings["draft_frame"]=serde_json::to_value(t)?;
                    }
                    if points.len()==self.count(ctx.settings)?&&!self.needs_confirm(ctx.settings)?{let shape=self.shape(&points,ctx.settings)?;self.insert(ctx,shape,true)}
                    else{if ctx.settings.is_null(){*ctx.settings=json!({});}ctx.settings["points"]=serde_json::to_value(points)?;ctx.selection.clear();Ok(())}
                }
            }
        }else{
            // Programmatic insertion uses the exact same object codec.
            let shape=if input.get("payload").is_some()&&input.get("transform").is_some(){serde_json::from_value(input)?}else{ObjectDraft::local(input)};
            self.insert(ctx,shape,false)
        }
    }
}
impl<S:Construction> GestureTool for ConstructionTool<S>{
    fn input(&self,samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<Option<Value>>{
        let prior=points(ctx)?;
        if prior.len()==self.count(ctx.settings)?&&self.needs_confirm(ctx.settings)?{
            let(a,b)=gesture_points(samples,ctx)?;let controls=self.draft_controls(&prior,ctx)?;
            let t=self.draft_transform(ctx.settings)?;let inv=t.inverse().ok_or("invalid draft frame")?;
            if let Some(frame)=self.rotation_frame(&prior,ctx.settings,t)?{
                if dist(a,frame.rotation_handle(ctx.view))<=9./ctx.view.scale{
                    let pivot=frame.pivot();
                    let change=Transform::rotation_about(pivot,Transform::angle_between(pivot,a,b).unwrap_or(0.));
                    return Ok(Some(json!({"construction":Command::Capture{points:prior,snap:None,frame:Some(t.then(change))}})));
                }
            }
            let mut snap=None;
            let next=if let Some((control,anchor))=controls.iter().filter_map(|c|c.contact(t,a,ctx.view).map(|(s,a)|(s,c,a))).min_by(|a,b|a.0.total_cmp(&b.0)).map(|(_,c,a)|(c,a)){
                if let Some(mut motion)=control.command(t,anchor,a,b,ctx.view){
                    match (control.gesture,control.target){
                        (ControlGesture::DragAlong{axis},ControlTarget::Segment{end})=>{
                            let shift=Transform::translation(motion).then(t);
                            let world_axis=delta(t.apply(Point::new(0.,0.)),t.apply(axis));
                            if let Some((correction,hit))=ctx.snap_segment_along(shift.apply(control.position),shift.apply(end),world_axis,8./ctx.view.scale)?{
                                let correction=delta(inv.apply(Point::new(0.,0.)),inv.apply(correction));
                                motion=Point::new(motion.x+correction.x,motion.y+correction.y);snap=Some(hit);
                            }
                        }
                        (ControlGesture::Drag,_)=>{
                            let local=inv.apply(anchor);
                            let target=t.apply(Point::new(local.x+motion.x,local.y+motion.y));
                            snap=ctx.snap_hit(target,8./ctx.view.scale)?;
                            if let Some(hit)=snap{motion=delta(local,inv.apply(hit.point));}
                        }
                        _=>{}
                    }
                    self.0.edit_draft(&prior,&control.key,motion,&self.settings(ctx.settings)?)?
                }else{prior}
            }else{prior};return Ok(Some(json!({"construction":Command::Capture{points:next,snap,frame:None}})));
        }
        if prior.is_empty(){
            let (a,b)=gesture_points(samples,ctx)?;
            if let Some(edit)=adjustment_at(ctx,a,b,Some(self.0.object().id()))?{return Ok(Some(json!({"construction":Command::Adjust{edit}})));}
            if self.0.shows_references()&&dist(a,b)*ctx.view.scale<=3.{
                if let Some(hit)=ctx.nearest_curve(a,8./ctx.view.scale)?{
                    if ctx.document.objects().iter().any(|o|o.id==hit.object_id&&o.type_id==self.0.object().id()&&ctx.document.layers().iter().any(|l|l.id==o.layer&&l.visible&&!l.locked)){
                        return Ok(Some(json!({"construction":Command::Select{id:hit.object_id}})));
                    }
                }
            }
        }
        let (points,snap)=collect(self.captures(ctx.settings)?,prior,samples,ctx)?;
        Ok(Some(json!({"construction":Command::Capture{points,snap,frame:None}})))
    }
    fn preview(&self,ctx:&ToolRead<'_>,input:&Value)->Result<GesturePreview>{
        let command:Command=serde_json::from_value(input["construction"].clone())?;
        let mut preview=GesturePreview::new(ctx.view);preview.replace_overlay=true;
        match command{
            Command::Adjust{edit}=>{
                let mut p=preview_adjustment(ctx,&edit)?;
                if self.0.shows_references(){if let Some(o)=ctx.document.objects().iter().find(|o|o.id==edit.id){
                    present_details(self.0.object(),PresentationSubject{schema:o.schema,payload:edit.payload.as_ref().unwrap_or(o.payload.as_ref()),transform:edit.transform},ctx,self.radians(ctx.settings),&mut p.paths)?;
                }}return Ok(p);
            },
            Command::Cancel|Command::Back|Command::Confirm|Command::Select{..}|Command::Remove{..}=>{},
            Command::Capture{points,snap,frame}=>{
                let t=frame.unwrap_or(self.draft_transform(ctx.settings)?);
                if points.len()==self.count(ctx.settings)?{
                    // Invalid intermediate geometry (e.g. zero radius) still
                    // displays the construction guides and can be corrected.
                    if let Ok(shape)=self.shape_in_frame(&points,ctx.settings,t){
                        let mut paths=vec![];
                        if let Some(reference)=self.0.object().reference_paths(1,&shape.payload)?{
                            for p in reference{if let Primitive::Path{commands,..}=p{
                                paths.push(Primitive::Path{commands,fill:None,stroke:Some(Stroke{color:Color(70,140,230),width:1./ctx.view.scale,opacity:0.65})});
                            }}
                        }else{self.0.object().render(1,&shape.payload,&mut paths)?;}
                        if let Some(style)=self.outline(ctx.settings)?{style.apply(&mut paths);}
                        preview.groups.push((shape.transform,paths));
                        if self.0.shows_references()||self.needs_confirm(ctx.settings)?{present_details(self.0.object(),PresentationSubject{schema:1,payload:&shape.payload,transform:shape.transform},ctx,self.radians(ctx.settings),&mut preview.paths)?;}
                    }
                }
                if self.0.shows_references(){ctx.reference_overlay(&mut preview.paths)?;}
                let controls=self.draft_controls(&points,ctx)?;
                if controls.is_empty(){guides(&points,self.captures(ctx.settings)?,ctx.view,&mut preview.paths);}else{
                    let mut local=vec![];draw_draft_controls(&controls,ctx.view,&mut local);
                    for p in local{if let Primitive::Path{commands,fill,stroke}=p{preview.paths.push(Primitive::Path{commands:commands.iter().map(|p|p.transformed(t)).collect(),fill,stroke});}}
                }
                if let Some(frame)=self.rotation_frame(&points,ctx.settings,t)?{
                    let at=frame.rotation_handle(ctx.view);
                    preview.paths.push(stroke(Color(70,140,230),1./ctx.view.scale,vec![PathCommand::Move(frame.top()),PathCommand::Line(at)]));
                    let mut control=CanvasControl::handle("rotate_draft",at);control.radius=8.;
                    control.icon=vec![PathCommand::Move(Point::new(0.8,-0.15)),PathCommand::Cubic(Point::new(0.8,-1.),Point::new(-0.8,-1.),Point::new(-0.8,0.)),PathCommand::Cubic(Point::new(-0.8,1.),Point::new(0.7,1.),Point::new(0.8,0.2)),PathCommand::Move(Point::new(0.3,-0.3)),PathCommand::Line(Point::new(0.8,-0.15)),PathCommand::Line(Point::new(0.9,-0.7))];
                    crate::layout::draw_control_at(&control,at,ctx.view,&mut preview.paths);
                }
                if let Some(hit)=snap{hit.draw(ctx.view,&mut preview.paths);}
            }
        }
        Ok(preview)
    }
}
pub fn gesture_points(samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<(Point,Point)>{
    Ok((ctx.view.to_document(samples.first().ok_or("empty gesture")?.position),ctx.view.to_document(samples.last().ok_or("empty gesture")?.position)))
}

/// Generic edit description, independent of the plugin's semantic payload.
#[derive(Clone,Debug,Serialize,Deserialize)]
pub struct Adjustment{pub id:u64,pub transform:Transform,pub payload:Option<Value>}
fn editable<'a>(ctx:&'a ToolRead<'_>,id:u64)->Option<&'a Object>{
    ctx.document.objects().iter().find(|o|o.id==id&&ctx.document.layers().iter().any(|l|l.id==o.layer&&l.visible&&!l.locked))
}
fn provider<'a>(ctx:&'a ToolRead<'_>,o:&Object)->Option<&'a dyn ObjectType>{
    ctx.contributions.objects.get(o.type_id.as_str()).map(|p|p.0.as_ref())
}
/// Oriented frame is expressed in its local coordinates. The rotation
/// affordance is offset in screen units, even on scaled placements.
#[derive(Clone,Copy,Debug)]
pub struct SelectionFrame{pub bounds:[f64;4],pub transform:Transform}
impl SelectionFrame{
    pub fn pivot(self)->Point{
        let[x,y,r,b]=self.bounds;self.transform.apply(Point::new((x+r)/2.,(y+b)/2.))
    }
    fn top(self)->Point{let[x,y,r,_]=self.bounds;self.transform.apply(Point::new((x+r)/2.,y))}
    pub fn rotation_handle(self,view:Viewport)->Point{
        let top=self.top();let pivot=self.pivot();
        let d=delta(pivot,top);let l=d.x.hypot(d.y);
        let n=if l>1e-9{Point::new(d.x/l,d.y/l)}else{let t=self.transform.0;let n=t[2].hypot(t[3]);if n>0.{Point::new(-t[2]/n,-t[3]/n)}else{Point::new(0.,-1.)}};
        Point::new(top.x+n.x*24./view.scale,top.y+n.y*24./view.scale)
    }
    pub fn contains(self,p:Point)->bool{
        let Some(inv)=self.transform.inverse()else{return false;};
        let p=inv.apply(p);let[x,y,r,b]=self.bounds;
        p.x>=x&&p.x<=r&&p.y>=y&&p.y<=b
    }
    pub fn draw(self,view:Viewport,out:&mut Vec<Primitive>){
        let[x,y,r,b]=self.bounds;let p=|x,y|self.transform.apply(Point::new(x,y));let blue=Color(70,140,230);
        out.push(stroke(blue,1./view.scale,vec![PathCommand::Move(p(x,y)),PathCommand::Line(p(r,y)),PathCommand::Line(p(r,b)),PathCommand::Line(p(x,b)),PathCommand::Close]));
        let rotate=self.rotation_handle(view);
        out.push(stroke(blue,1./view.scale,vec![PathCommand::Move(self.top()),PathCommand::Line(rotate)]));
        out.push(dot(rotate,view,Color(223,153,68)));
    }
}
pub fn object_frame(ctx:&ToolRead<'_>,o:&Object)->Result<Option<SelectionFrame>>{
    let mut local=o.clone();local.transform=Transform::default();
    let bounds=match ctx.object_bounds(&local)?{
        Some(b)=>Some(b),
        None=>provider(ctx,o).map(|p|p.reference_paths(o.schema,&o.payload)).transpose()?.flatten().and_then(|paths|crate::interaction::conservative_bounds(&paths,Transform::default()))
    };
    Ok(bounds.map(|bounds|SelectionFrame{bounds,transform:o.transform}))
}
pub fn group_frame(ctx:&ToolRead<'_>)->Result<Option<SelectionFrame>>{
    let ids=ctx.selection_roots(ctx.selection);
    let Some(first)=ids.iter().find_map(|id|editable(ctx,*id))else{return Ok(None);};
    if ids.len()==1{return object_frame(ctx,first);}
    let t=first.transform.0;
    let frame=Transform::axis_frame(Point::new(0.,0.),Point::new(t[0],t[1])).unwrap_or_default();
    let inv=frame.inverse().ok_or("invalid selection frame")?;
    let mut bounds:Option<[f64;4]>=None;
    for id in ids{
        if let Some(o)=editable(ctx,id){
            let mut o=o.clone();o.transform=o.transform.then(inv);
            if let Some(b)=ctx.object_bounds(&o)?{bounds=Some(match bounds{None=>b,Some(a)=>[a[0].min(b[0]),a[1].min(b[1]),a[2].max(b[2]),a[3].max(b[3])]});}
        }
    }
    Ok(bounds.map(|bounds|SelectionFrame{bounds,transform:frame}))
}
/// Common group rotation/translation uses one transform about a common pivot.
pub fn group_adjustment(ctx:&ToolRead<'_>,a:Point,b:Point,rotate_anywhere:bool)->Result<Option<(SelectionFrame,Transform)>>{
    if ctx.selection.len()<2{return Ok(None);}
    let Some(frame)=group_frame(ctx)?else{return Ok(None);};
    let rotating=rotate_anywhere||dist(a,frame.rotation_handle(ctx.view))<=8./ctx.view.scale;
    if !rotating&&!frame.contains(a){return Ok(None);}
    let change=if dist(a,b)*ctx.view.scale<=3.{Transform::default()}else if rotating{
        let pivot=frame.pivot();Transform::rotation_about(pivot,Transform::angle_between(pivot,a,b).unwrap_or(0.))
    }else{Transform::translation(delta(a,b))};
    Ok(Some((frame,change)))
}
pub fn apply_group_adjustment(ctx:&mut ToolContext<'_>,change:Transform)->Result<()>{
    for id in ctx.read().selection_roots(ctx.selection){
        let o=ctx.document.objects().iter().find(|o|o.id==id).ok_or("missing selected object")?;
        ctx.document.set_transform(id,o.transform.then(change))?;
    }
    Ok(())
}
pub fn preview_group_adjustment(ctx:&ToolRead<'_>,mut frame:SelectionFrame,change:Transform)->Result<GesturePreview>{
    let mut p=GesturePreview::new(ctx.view);p.replace_overlay=true;
    for id in ctx.selection_roots(ctx.selection){
        if let Some(o)=editable(ctx,id){p.object_transforms.insert(id,o.transform.then(change));}
    }
    frame.transform=frame.transform.then(change);frame.draw(ctx.view,&mut p.paths);Ok(p)
}
fn handle_positions(ctx:&ToolRead<'_>,o:&Object)->Result<Vec<CanvasControl>>{
    match provider(ctx,o).and_then(|p|p.editing()){
        Some(e)=>e.handles(o.schema,&o.payload),None=>Ok(vec![])
    }
}
/// Hit precedence: rotation, semantic handles, selected interior, then the
/// caller may interpret a gesture as new construction or ordinary selection.
pub fn adjustment_at(ctx:&ToolRead<'_>,a:Point,b:Point,only_type:Option<&str>)->Result<Option<Adjustment>>{
    if !finite(a)||!finite(b){return Err("invalid adjustment points".into());}
    for &id in ctx.selection{
        let Some(o)=editable(ctx,id)else{continue;};
        if only_type.is_some_and(|ty|ty!=o.type_id){continue;}
        let Some(frame)=object_frame(ctx,o)?else{continue;};
        let pivot=frame.pivot();let rotation=frame.rotation_handle(ctx.view);
        let tolerance=6./ctx.view.scale;
        let mut edit=Adjustment{id,transform:o.transform,payload:None};
        let moving=dist(a,b)*ctx.view.scale>3.;
        if dist(a,rotation)<=tolerance{
            if moving{edit.transform=o.transform.then(Transform::rotation_about(pivot,Transform::angle_between(pivot,a,b).unwrap_or(0.)));}
            return Ok(Some(edit));
        }
        let handles=handle_positions(ctx,o)?;
        if let Some((h,anchor))=handles.iter().filter_map(|h|h.contact(o.transform,a,ctx.view).map(|(s,at)|(s,h,at))).min_by(|x,y|x.0.total_cmp(&y.0)).map(|(_,h,at)|(h,at)){
            if let Some(d)=h.command(o.transform,anchor,a,b,ctx.view){
                let inverse=o.transform.inverse().ok_or("noninvertible transform")?;
                let target=inverse.apply(anchor);
                // Payload editing consumes absolute local positions; the same
                // gesture resolver supplies the local displacement.
                let local=Point::new(target.x+d.x,target.y+d.y);
                let p=provider(ctx,o).ok_or("missing provider")?;
                let payload=p.editing().ok_or("missing editing capability")?.edit(o.schema,&o.payload,&h.key,local)?;
                p.validate(o.schema,&payload)?;
                if payload!=*o.payload{edit.payload=Some(payload);}
            }
            return Ok(Some(edit));
        }
        if frame.contains(a){
            if moving{edit.transform=o.transform.then(Transform::translation(delta(a,b)));}
            return Ok(Some(edit));
        }
    }
    Ok(None)
}
pub fn apply_adjustment(ctx:&mut ToolContext<'_>,edit:&Adjustment)->Result<()>{
    if let Some(payload)=&edit.payload{ctx.document.set_payload(edit.id,payload.clone())?;}
    ctx.document.set_transform(edit.id,edit.transform)?;
    ctx.selection.clear();ctx.selection.insert(edit.id);Ok(())
}
fn draw_adjustment(ctx:&ToolRead<'_>,o:&Object,frame:SelectionFrame,out:&mut Vec<Primitive>)->Result<()>{
    frame.draw(ctx.view,out);
    if let Some(edit)=provider(ctx,o).and_then(|p|p.editing()){
        edit.present_guides(PresentationSubject{schema:o.schema,payload:&o.payload,transform:o.transform},ctx.view,out)?;
    }
    for h in handle_positions(ctx,o)?{crate::layout::draw_control_at(&h,o.transform.apply(h.position),ctx.view,out);}
    Ok(())
}
pub fn adjustment_overlay(ctx:&ToolRead<'_>,id:u64,out:&mut Vec<Primitive>)->Result<()>{
    if let Some(o)=editable(ctx,id){if let Some(frame)=object_frame(ctx,o)?{draw_adjustment(ctx,o,frame,out)?;}}
    Ok(())
}
pub fn preview_adjustment(ctx:&ToolRead<'_>,edit:&Adjustment)->Result<GesturePreview>{
    let mut p=GesturePreview::new(ctx.view);p.replace_overlay=true;
    let mut o=editable(ctx,edit.id).ok_or("object not editable")?.clone();
    o.transform=edit.transform;
    if let Some(payload)=&edit.payload{
        o.payload=std::sync::Arc::new(payload.clone());
        let provider=provider(ctx,&o).ok_or("missing provider")?;
        let mut paths=vec![];render_object(provider,&o,&mut paths)?;
        p.hidden_objects.insert(o.id);
        p.groups.push((o.transform,paths));
    }else{p.object_transforms.insert(o.id,o.transform);}
    // Bounds of edited payload must be computed from the same proposed object.
    if let Some(provider)=provider(ctx,&o){
        if let Some(paths)=provider.reference_paths(o.schema,&o.payload)?{
            for path in paths{if let Primitive::Path{commands,..}=path{p.paths.push(stroke(Color(70,140,230),1./ctx.view.scale,commands.iter().map(|c|c.transformed(o.transform)).collect()));}}
        }
    }
    if let Some(frame)=object_frame(ctx,&o)?{draw_adjustment(ctx,&o,frame,&mut p.paths)?;}
    Ok(p)
}
