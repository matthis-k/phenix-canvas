//! The frame around a selection, its pivot and its rotation.
use super::*;

/// A selection-owned, transient pivot anchored in the first selected root's
/// local coordinates. It follows group transformations and is reset when
/// membership changes; no document payload or undo entry is required.
#[derive(Clone,Debug)]
pub(crate) struct SelectionPivot{
    selection:BTreeSet<u64>,anchor:u64,local:Point,
}
pub(crate) fn rotation_pivot_for(ctx:&ToolRead<'_>,frame:SelectionFrame,proposed:Option<&Object>)->Point{
    if let Some(p)=ctx.selection_pivot.filter(|p|&p.selection==ctx.selection){
        if let Some(o)=proposed.filter(|o|o.id==p.anchor).or_else(||editable(ctx,p.anchor)){
            return o.transform.apply(p.local);
        }
    }
    frame.pivot()
}
pub fn selection_rotation_pivot(ctx:&ToolRead<'_>,frame:SelectionFrame)->Point{
    rotation_pivot_for(ctx,frame,None)
}

/// The ring is a distinct hit region; keep its interior available for
/// translating the selection or editing a semantic handle.
pub(crate) fn selection_pivot_drag(ctx:&ToolRead<'_>,frame:SelectionFrame,a:Point,b:Point)->Result<Option<SelectionPivot>>{
    let pivot=selection_rotation_pivot(ctx,frame);
    let radius=dist(a,pivot)*ctx.view.scale;
    if !(7.0..=13.0).contains(&radius)||!finite(b){return Ok(None);}
    let Some(anchor)=ctx.selection_roots(ctx.selection).iter().copied().find(|id|editable(ctx,*id).is_some())else{return Ok(None);};
    let inverse=editable(ctx,anchor).and_then(|o|o.transform.inverse()).ok_or("invalid pivot anchor")?;
    let local=inverse.apply(Point::new(pivot.x+b.x-a.x,pivot.y+b.y-a.y));
    if !finite(local){return Err("invalid selection pivot".into());}
    Ok(Some(SelectionPivot{selection:ctx.selection.clone(),anchor,local}))
}
pub fn draw_selection_pivot(p:Point,view:Viewport,out:&mut Vec<Primitive>){
    let r=10./view.scale;
    let commands=(0..=32).map(|i|{
        let angle=i as f64*std::f64::consts::TAU/32.;
        let q=Point::new(p.x+r*angle.cos(),p.y+r*angle.sin());
        if i==0{PathCommand::Move(q)}else{PathCommand::Line(q)}
    }).chain(std::iter::once(PathCommand::Close)).collect();
    out.push(stroke(Color(223,153,68),1.5/view.scale,commands));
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
    pub fn draw_outline(self,view:Viewport,out:&mut Vec<Primitive>){
        let[x,y,r,b]=self.bounds;let p=|x,y|self.transform.apply(Point::new(x,y));let blue=Color(70,140,230);
        out.push(stroke(blue,1./view.scale,vec![PathCommand::Move(p(x,y)),PathCommand::Line(p(r,y)),PathCommand::Line(p(r,b)),PathCommand::Line(p(x,b)),PathCommand::Close]));
    }
    pub fn draw(self,view:Viewport,out:&mut Vec<Primitive>){
        self.draw_outline(view,out);let blue=Color(70,140,230);
        let rotate=self.rotation_handle(view);
        out.push(stroke(blue,1./view.scale,vec![PathCommand::Move(self.top()),PathCommand::Line(rotate)]));
        out.push(dot(rotate,view,Color(223,153,68)));
    }
}

/// Selection presentation is independent of the AABB broad phase.
pub fn selection_frame_parameter()->Parameter{
    Parameter::choice("selection_frame","Selection frame",json!("local"),vec![
        ("Tight",json!("tight")),("Object aligned",json!("local")),("Axis aligned",json!("axis"))
    ]).describe("Fit a minimum-area oriented rectangle, preserve object axes, or align to canvas axes.")
}
pub(crate) fn frame_mode(ctx:&ToolRead<'_>)->&'static str{
    match ctx.settings["selection_frame"].as_str(){
        Some("tight")=>"tight",
        Some("axis")=>"axis",
        _=>"local",
    }
}
pub(crate) fn hull_frame<'a>(ctx:&ToolRead<'_>,objects:impl IntoIterator<Item=&'a Object>,axis:bool)->Result<Option<SelectionFrame>>{
    let mut objects=objects.into_iter();
    let Some(first)=objects.next()else{return Ok(None);};
    let objects=std::iter::once(first).chain(objects);
    if axis{
        // Axis-aligned bounds require only four extrema, not a materialized
        // world-space point buffer. Reuse each cached local hull directly.
        let mut bounds:Option<[f64;4]>=None;
        for o in objects{
            for p in ctx.contributions.selection_hull(o)?.iter(){
                let p=o.transform.apply(*p);
                if !p.x.is_finite()||!p.y.is_finite(){continue;}
                bounds=Some(match bounds{
                    None=>[p.x,p.y,p.x,p.y],
                    Some(b)=>[b[0].min(p.x),b[1].min(p.y),b[2].max(p.x),b[3].max(p.y)],
                });
            }
        }
        return Ok(bounds.map(|bounds|SelectionFrame{bounds,transform:Transform::default()}));
    }
    let mut points=vec![];
    for o in objects{
        points.extend(ctx.contributions.selection_hull(o)?.iter().map(|p|o.transform.apply(*p)));
    }
    let t=first.transform.0;
    Ok(enclosing_frame(&convex_hull(points),Point::new(t[0],t[1])))
}
pub fn object_frame(ctx:&ToolRead<'_>,o:&Object)->Result<Option<SelectionFrame>>{
    if o.geometry_unavailable{return Ok(None);}
    match frame_mode(ctx){
        "tight"=>return hull_frame(ctx,std::iter::once(o),false),
        "axis"=>return hull_frame(ctx,std::iter::once(o),true),
        _=>{}
    }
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
    if matches!(frame_mode(ctx),"tight"|"axis"){
        let objects=ids.iter().filter_map(|id|editable(ctx,*id));
        return hull_frame(ctx,objects,frame_mode(ctx)=="axis");
    }
    let t=first.transform.0;
    let frame=Transform::axis_frame(Point::new(0.,0.),Point::new(t[0],t[1])).unwrap_or_default();
    let inv=frame.inverse().ok_or("invalid selection frame")?;
    let mut bounds:Option<[f64;4]>=None;
    for id in ids{
        if let Some(o)=editable(ctx,id){
            let mut o=o.clone();o.transform=o.transform.then(inv);
            if let Some(b)=ctx.object_bounds(&o)?.or(provider(ctx,&o).map(|p|p.reference_paths(o.schema,&o.payload)).transpose()?.flatten().and_then(|paths|crate::interaction::conservative_bounds(&paths,o.transform))){bounds=Some(match bounds{None=>b,Some(a)=>[a[0].min(b[0]),a[1].min(b[1]),a[2].max(b[2]),a[3].max(b[3])]});}
        }
    }
    Ok(bounds.map(|bounds|SelectionFrame{bounds,transform:frame}))
}

/// Shared rotation settings, used by the rotation tool and any plugin
/// that offers an oriented frame. Step zero permits free rotation.
pub fn alignment_parameter(profile:InteractionProfile)->Parameter{Parameter::number("alignment_distance","Object alignment distance (px)",profile.snap_distance(),0.,32.,&[0.,3.,5.,8.,12.,20.]).advanced()}
pub fn rotation_parameters()->Vec<Parameter>{rotation_parameters_for(InteractionProfile::Normal)}
pub fn rotation_parameters_for(profile:InteractionProfile)->Vec<Parameter>{
    vec![
        Parameter::number("rotation_step","Rotation step (°)",profile.angle_step(),0.,180.,&[])
            .marks(&[(0.,"Off"),(45.,"45°"),(90.,"90°"),(180.,"180°")]).snap_marks()
            .describe("Snap the absolute frame orientation to the nearest increment. Zero disables increments."),
        Parameter::toggle("rotation_follow_guides","Snap rotation to guides",true)
            .describe("Align a frame edge with nearby geometry before applying the angle increment."),
        Parameter::number("rotation_guide_angle","Guide capture angle (°)",profile.alignment_angle(),0.,45.,&[1.,3.,5.,10.,20.]).advanced()
            .visible_when("rotation_follow_guides",json!(true)),
        Parameter::number("rotation_guide_distance","Guide capture distance (px)",12.,1.,64.,&[4.,8.,12.,20.,32.]).advanced()
            .visible_when("rotation_follow_guides",json!(true)),
    ]
}

/// Absolute frame orientation rather than a rounded relative displacement:
/// a previously rotated object still reaches exact grid directions.
pub fn quantized_rotation(base:f64,delta:f64,step:f64)->f64{
    let value=(base+delta).to_degrees();
    let snap=ScalarSnap{step,targets:vec![],tolerance:0.,period:Some(360.)};
    snap.snap(value).to_radians()-base
}

/// Resolve an angle using shared geometry. Probe the prospective edge
/// midpoints and corners, excluding the moving selection itself. Magnetic
/// alignment takes precedence over quantization and preserves exact tangents.
pub fn snapped_rotation(ctx:&ToolRead<'_>,frame:SelectionFrame,a:Point,b:Point,exclude:Option<u64>,settings:&Value)->Result<f64>{
    snapped_rotation_about(ctx,frame,frame.pivot(),a,b,exclude,settings)
}
pub fn snapped_rotation_about(ctx:&ToolRead<'_>,frame:SelectionFrame,pivot:Point,a:Point,b:Point,exclude:Option<u64>,settings:&Value)->Result<f64>{
    if dist(a,b)*ctx.view.scale<=3.{return Ok(0.);}
    let Some(raw)=Transform::angle_between(pivot,a,b)else{return Ok(0.);};
    let [x,y,u,w,_,_]=frame.transform.0;
    let base=y.atan2(x);
    if settings["rotation_follow_guides"].as_bool().unwrap_or(true){
        let tolerance=settings["rotation_guide_distance"].as_f64().unwrap_or(12.)/ctx.view.scale;
        let limit=settings["rotation_guide_angle"].as_f64().unwrap_or(ctx.profile.alignment_angle()).to_radians();
        let [l,t,r,b]=frame.bounds;
        let cx=(l+r)/2.;let cy=(t+b)/2.;
        let pose=frame.transform.then(Transform::rotation_about(pivot,raw));
        let mut best:Option<(f64,f64)>=None;
        let mut excluded=ctx.selection.clone();
        excluded.extend(exclude);
        let excluded=ctx.geometry_snap_exclusions(&excluded);
        for p in [Point::new(l,t),Point::new(r,t),Point::new(r,b),Point::new(l,b),Point::new(cx,t),Point::new(cx,b),Point::new(l,cy),Point::new(r,cy)]{
            for (distance,direction) in ctx.nearby_tangents(pose.apply(p),tolerance,|id|!excluded.contains(&id))?{
                for axis in [base,w.atan2(u)]{
                    let correction=(direction.y.atan2(direction.x)-axis-raw+std::f64::consts::FRAC_PI_2).rem_euclid(std::f64::consts::PI)-std::f64::consts::FRAC_PI_2;
                    if correction.abs()<=limit&&best.is_none_or(|(c,d)|correction.abs()<c.abs()||(correction.abs()==c.abs()&&distance<d)){
                        best=Some((correction,distance));
                    }
                }
            }
        }
        if let Some((correction,_))=best{return Ok(raw+correction);}
    }
    Ok(quantized_rotation(base,raw,settings["rotation_step"].as_f64().unwrap_or(ctx.profile.angle_step())))
}
#[test]
fn rotation_quantizes_absolute_orientation(){
    let rad=|n:f64|n.to_radians();
    for (base,delta,step,expected) in [(0.,17.6,1.,18.),(12.3,5.1,1.,17.),(0.,17.6,5.,20.),(12.3,5.1,0.,17.4),(-10.,-8.2,1.,-18.)]{
        let out=(rad(base)+quantized_rotation(rad(base),rad(delta),step)).to_degrees();
        assert!((out-expected).abs()<1e-9,"{out} != {expected}");
    }
}

/// Common group rotation/translation uses one transform about a common pivot.
pub fn group_adjustment(ctx:&ToolRead<'_>,a:Point,b:Point,rotate_anywhere:bool)->Result<Option<(SelectionFrame,Transform)>>{Ok(group_adjustment_with_feedback(ctx,a,b,rotate_anywhere)?.map(|(frame,change,_)|(frame,change)))}
pub fn group_adjustment_with_feedback(ctx:&ToolRead<'_>,a:Point,b:Point,rotate_anywhere:bool)->Result<Option<(SelectionFrame,Transform,AdjustmentFeedback)>>{
    if ctx.selection.len()<2{return Ok(None);}
    let Some(frame)=group_frame(ctx)?else{return Ok(None);};
    let rotating=rotate_anywhere||rotation_control_hit(ctx,frame,a,8.);
    if !rotating&&!frame.contains(a){return Ok(None);}
    let mut feedback=AdjustmentFeedback::default();
    let change=if dist(a,b)*ctx.view.scale<=3.{Transform::default()}else if rotating{
        let pivot=selection_rotation_pivot(ctx,frame);Transform::rotation_about(pivot,snapped_rotation_about(ctx,frame,pivot,a,b,None,ctx.settings.get("style").unwrap_or(ctx.settings))?)
    }else{let aligned=ctx.translation_alignment(&ctx.selection_roots(ctx.selection),delta(a,b))?;feedback.guides=aligned.guides;Transform::translation(aligned.delta)};
    Ok(Some((frame,change,feedback)))
}
pub(crate) fn rotation_control_hit(ctx:&ToolRead<'_>,frame:SelectionFrame,at:Point,tolerance:f64)->bool{
    dist(at,frame.rotation_handle(ctx.view))<=ctx.control_tolerance(tolerance)
}
