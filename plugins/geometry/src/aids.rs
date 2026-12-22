//! Options that geometry adds to pens and the eraser. They are offered only
//! together with the tools that create guides or shapes.
use canvas_core::{
    property_snap_parameters,scope_parameter,AuthoringContext,ChoiceIcon,CurveGuide,EraseRules,ExtensionTarget,
    InteractionProfile,MeasurementFormat,Parameter,Point,PointerSample,Primitive,Result,SelectionScope,SnapProperty,
    StrokeInput,Tool,ToolExtension,ToolRead,Viewport,
};
use serde_json::{json,Value};

const SAMPLE_BUDGET:usize=20_000;
const CAPTURE_PIXELS:f64=20.;
fn snap_properties()->Vec<SnapProperty>{vec![SnapProperty::length(),SnapProperty::angle()]}

/// Pens can trace construction guides, and the eraser can remove them.
pub struct GuideAids;
impl ToolExtension for GuideAids{
    fn id(&self)->&'static str{"phenix.geometry.guide-aids"}
    fn offered_with(&self,tool:&dyn Tool)->bool{tool.authoring_context()==Some(AuthoringContext::Construction)}
    fn parameters(&self,target:ExtensionTarget,profile:InteractionProfile)->Vec<Parameter>{
        let drafting=match target{
            ExtensionTarget::Eraser=>return vec![scope_parameter("Erase scope")],
            ExtensionTarget::Brush{drafting}=>drafting,
        };
        let mut p=vec![
            Parameter::toggle("follow_guides","Follow construction guides",profile.is_construction()&&drafting)
                .compact_caption("Guides","").quick("M 3 19 L 21 5 M 4 12.5 C 7 9 9 18 12.5 12 M 17 14 V 20 M 14 17 H 20").describe("Snap the stroke to nearby construction guides instead of freely drawing."),
            Parameter::toggle("reversible_guides","Retrace to shorten guided strokes",true).advanced().visible_when("follow_guides",json!(true)).describe("Dragging backward along the same guide shortens the current guided stroke."),
            Parameter::toggle("angle_radians","Angles in radians",false).advanced().visible_when("follow_guides",json!(true)).describe("Display guided angles in radians rather than degrees."),
        ];
        // Snapping measures along the traced guide.
        p.extend(property_snap_parameters(snap_properties(),"off").into_iter().map(|p|
            if p.key=="snap_property"{p.visible_when("follow_guides",json!(true))}else{p}));
        p
    }
    fn overlay(&self,target:ExtensionTarget,ctx:&ToolRead<'_>,settings:&Value,out:&mut Vec<Primitive>)->Result<()>{
        if target!=ExtensionTarget::Eraser&&settings["follow_guides"]==true{ctx.reference_overlay(out)?;}
        Ok(())
    }
    fn stroke(&self,ctx:&ToolRead<'_>,settings:&Value,stroke:&mut StrokeInput)->Result<()>{
        if settings["follow_guides"]!=true{return Ok(());}
        let start=stroke.samples[0].position;
        let Some(guide)=ctx.nearest_curve(start,CAPTURE_PIXELS/ctx.view.scale)?else{return Ok(());};
        if stroke.samples.len()>SAMPLE_BUDGET{return Err("guided stroke exceeds input sample budget".into());}
        let reversible=settings["reversible_guides"].as_bool().unwrap_or(true);
        let moved=stroke.samples.len()>1;
        let origin=guide.project(start).ok_or("curve projection failed")?.point;
        stroke.format=ctx.measurement_format_at(origin,settings["angle_radians"]==true)?;
        let (projected,start,end)=trace(&guide,&stroke.samples,ctx.view,reversible,settings,&snap_properties(),stroke.format)?;
        stroke.samples=projected;
        stroke.exact=true;
        let covered=(end-start).abs()>1e-8;
        stroke.empty=reversible&&!covered&&moved;
        if reversible&&covered{guide.traversal_details(start,end,ctx.view,&mut stroke.details);}
        Ok(())
    }
    fn erase(&self,ctx:&ToolRead<'_>,settings:&Value,rules:&mut EraseRules){
        rules.scope=SelectionScope::from_setting(&settings["scope"],ctx.authoring_context);
    }
}

/// The eraser can remove single edges of a shape.
pub struct ShapeParts;
impl ToolExtension for ShapeParts{
    fn id(&self)->&'static str{"phenix.geometry.shape-parts"}
    fn offered_with(&self,tool:&dyn Tool)->bool{["phenix.geometry.","phenix.paths."].iter().any(|family|tool.id().starts_with(family))}
    fn parameters(&self,target:ExtensionTarget,_:InteractionProfile)->Vec<Parameter>{
        if target!=ExtensionTarget::Eraser{return vec![];}
        vec![Parameter::icon_choices("target","Erase target",json!("whole"),vec![
            ("Whole shape",json!("whole"),ChoiceIcon{path:"M 5 5 H 19 V 19 H 5 Z",accent:None}),
            ("Individual parts",json!("parts"),ChoiceIcon{path:"M 5 5 V 19 H 19 V 5",accent:Some("M 7 3 H 17")}),
        ]).quick("M 5 5 H 19 V 19 H 5 Z M 8 8 L 16 16")
            .describe("Erase the full shape or only the edges you touch. Individual parts releases the shape constraint as needed.")]
    }
    fn erase(&self,_:&ToolRead<'_>,settings:&Value,rules:&mut EraseRules){rules.parts=settings["target"]=="parts";}
}

/// Geometry-driven subdivision of a retained parameter interval. Evaluate
/// the contributed curve, never interpolate the straight pointer chord.
/// Pressure, tilt and time interpolate independently of the centerline.
fn append_curve_interval(guide:&CurveGuide<'_>,a:(f64,PointerSample),b:(f64,PointerSample),spacing:f64,error:f64,depth:usize,out:&mut Vec<PointerSample>)->Result<()>{
    let distance=|p:Point,q:Point|(p.x-q.x).hypot(p.y-q.y);
    let at=|f:f64|guide.point_at(a.0+(b.0-a.0)*f);
    let p=a.1.position;let q=b.1.position;
    let dx=q.x-p.x;let dy=q.y-p.y;let len=dx.hypot(dy);
    let chord_error=|r:Point|{
        if len==0.{return distance(r,p);}
        let u=(((r.x-p.x)*(dx/len)+(r.y-p.y)*(dy/len))/len).clamp(0.,1.);
        distance(r,Point::new(p.x+u*dx,p.y+u*dy))
    };
    let mid=at(0.5);
    let deviation=[at(0.25),mid,at(0.75)].into_iter().map(chord_error).fold(0.,f64::max);
    if !len.is_finite()||!deviation.is_finite(){return Err("invalid guide interval".into());}
    // Prevent periodic aliasing even when the interval covers whole turns.
    let split=guide.closed()&&(b.0-a.0).abs()>0.125||len>spacing||deviation>error;
    if split{
        if depth>=24{return Err("guide interval exceeds subdivision limit".into());}
        let mut sample=a.1.interpolate(b.1,0.5);sample.position=mid;
        let m=(a.0+(b.0-a.0)*0.5,sample);
        append_curve_interval(guide,a,m,spacing,error,depth+1,out)?;
        append_curve_interval(guide,m,b,spacing,error,depth+1,out)?;
    }else{
        // Never silently omit the remainder or join distant points when
        // the bounded stroke budget is exceeded.
        if out.len()>=SAMPLE_BUDGET{return Err("guided stroke exceeds sample budget".into());}
        out.push(b.1);
    }
    Ok(())
}
/// Parameter-domain tracking, independent of brush payloads or rendering.
/// The stack contains only the retained path, not the discarded retrace.
fn trace(guide:&CurveGuide<'_>,samples:&[PointerSample],view:Viewport,reversible:bool,settings:&Value,properties:&[SnapProperty],format:MeasurementFormat)->Result<(Vec<PointerSample>,f64,f64)>{
    let first=guide.project(samples[0].position).ok_or("curve projection failed")?;
    let mut last_t=first.parameter;let origin=last_t;let mut direction=0.;let mut motion=0_f64;
    let mut stack=vec![(origin,PointerSample{position:guide.point_at(origin),..samples[0]})];
    // Project actual observations only. A pointer chord can pass through
    // the interior of a closed curve and project onto a different branch.
    for &raw in &samples[1..]{
        let p=guide.project(raw.position).ok_or("curve projection failed")?;
        let t=if guide.closed(){
            let mut delta=(p.parameter-last_t+0.5).rem_euclid(1.)-0.5;
            if (delta.abs()-0.5).abs()<1e-8&&motion!=0.{delta=0.5*motion.signum();}
            last_t+delta
        }else{p.parameter};
        if !t.is_finite(){return Err("invalid guide parameter".into());}
        if (t-last_t).abs()>1e-9{motion=t-last_t;}
        last_t=t;
        let s=PointerSample{position:guide.point_at(t),..raw};
        if !reversible{stack.push((t,s));continue;}
        if (t-origin).abs()<1e-9{stack.truncate(1);continue;}
        let sign=(t-origin).signum();
        if direction==0.||direction!=sign{stack.truncate(1);direction=sign;}
        let progress=|u:f64|(u-origin)*direction;
        let target=progress(t);
        if target>progress(stack.last().unwrap().0)+1e-9{
            stack.push((t,s));
        }else{
            let mut removed=None;
            while stack.len()>1&&progress(stack.last().unwrap().0)>target+1e-9{removed=stack.pop();}
            if let Some((u,old))=removed{
                let (v,base)=*stack.last().unwrap();
                if (t-v).abs()>1e-9&&(u-v).abs()>1e-9{
                    let mut tip=base.interpolate(old,((t-v)/(u-v)).clamp(0.,1.));tip.position=guide.point_at(t);stack.push((t,tip));
                }
            }
        }
    }
    let end=stack.last().unwrap().0;
    // In reversible tracing the retained stack represents one directed
    // interval. Quantize its length, not its curve parameter or chord.
    let property=settings["snap_property"].as_str().unwrap_or("off");
    let snap=properties.iter().find_map(|p|p.selected(settings));
    if let Some((snap,value))=snap.zip(guide.traversal_property(property,origin,end,format)).filter(|_|reversible&&(end-origin).abs()>1e-9){
        let target=snap.snap(value);
        let t=guide.parameter_at_property(property,origin,end,target,format);
        let sign=(end-origin).signum();
        let progress=|u:f64|(u-origin)*sign;
        if progress(t)<progress(end)-1e-9{
            let mut removed=None;
            while stack.len()>1&&progress(stack.last().unwrap().0)>progress(t){removed=stack.pop();}
            if let Some((u,old))=removed{
                let (v,base)=*stack.last().unwrap();
                if (t-v).abs()>1e-9&&(u-v).abs()>1e-9{
                    let mut tip=base.interpolate(old,((t-v)/(u-v)).clamp(0.,1.));
                    tip.position=guide.point_at(t);stack.push((t,tip));
                }
            }
        }else if progress(t)>progress(end)+1e-9{
            let base=stack.last().unwrap().1;
            stack.push((t,PointerSample{position:guide.point_at(t),..base}));
        }
    }
    let end=stack.last().unwrap().0;
    // Geometry determines density, not time or pointer velocity. Limit
    // document-space approximation error even when zoomed far out.
    let spacing=(2./view.scale).min(2.);
    let error=(0.1/view.scale).min(0.05);
    let mut out=vec![stack[0].1];
    for pair in stack.windows(2){
        append_curve_interval(guide,pair[0],pair[1],spacing,error,0,&mut out)?;
    }
    Ok((out,origin,end))
}
