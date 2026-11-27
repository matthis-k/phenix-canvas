//! Analytic rounded shapes and their independent construction tools.
use canvas_core::{Color,Curve,GeometryProvider,Capture,Construction,ConstructionTool,ObjectDraft,PayloadEditing,CanvasControl,ObjectContribution,ObjectType,PathCommand,Point, Primitive,Result,Stroke,ToolContribution,Transform};
use serde::{Deserialize,Serialize};
use serde_json::Value;
use crate::modes::{self,Mode};

pub const ELLIPSE_TOOL:&str="phenix.geometry.ellipse-tool";
pub const OVAL_TOOL:&str="phenix.geometry.oval-tool";
const ELLIPSE:&str="phenix.geometry.ellipse";
const OVAL:&str="phenix.geometry.oval";
fn mid(a:Point,b:Point)->Point{Point::new(a.x/2.+b.x/2.,a.y/2.+b.y/2.)}
fn free(s:&Value)->bool{s["free_orientation"].as_bool().unwrap_or(false)}
fn diameter(s:&Value)->bool{s["diameter"].as_bool().unwrap_or(false)}
fn orientation_parameters()->Vec<canvas_core::Parameter>{vec![
    canvas_core::Parameter::toggle("free_orientation","Free orientation",false).quick("M 3 3 L 21 3 L 21 21 L 3 21 Z M 3 21 L 21 3"),
    canvas_core::Parameter::toggle("diameter","First axis uses diameter",false),
    canvas_core::Parameter::toggle("boundaries","Adjust four boundaries",false),
]}
fn axis_draft(center:Point,tip:Point,width:Point,shape:impl FnOnce(f64,f64)->Result<Value>)->Result<ObjectDraft>{
    let axis=Point::new(tip.x-center.x,tip.y-center.y);
    let transform=Transform::axis_frame(center,axis).ok_or("invalid axis")?;
    Ok(ObjectDraft{payload:shape(axis.x.hypot(axis.y),transform.rigid_local(width).y.abs())?,transform})
}
fn axes_input(p:&[Point],s:&Value)->[Point;3]{
    if free(s){[if diameter(s){mid(p[0],p[1])}else{p[0]},p[1],p[2]]}else{
        let c=mid(p[0],p[1]);
        [c,Point::new(c.x+(p[1].x-p[0].x).abs()/2.,c.y),Point::new(c.x,c.y+(p[1].y-p[0].y).abs()/2.)]
    }
}
const K:f64=0.5522847498307936;
fn finite(p:Point)->bool{p.x.is_finite()&&p.y.is_finite()}
fn length(p:Point)->f64{p.x.hypot(p.y)}
fn style()->Stroke{Stroke{color:Color(36,107,93),width:2.,opacity:1.}}
fn path(commands:Vec<PathCommand>)->Primitive{Primitive::Path{commands,fill:None,stroke:Some(style())}}
#[derive(Clone,Copy,Debug,Serialize,Deserialize)]
struct Ellipse{center:Point,axis:Point,minor:f64,#[serde(default,skip_serializing_if="Mode::legacy")] mode:Mode}
impl Ellipse{
    fn at(self,x:f64,y:f64)->Point{
        let frame=Transform::axis_frame(self.center,self.axis).expect("validated ellipse");
        frame.apply(Point::new(x*length(self.axis),y*self.minor))
    }
}
fn ellipse(schema:u32,value:&Value)->Result<Ellipse>{
    if schema!=1{return Err("unsupported ellipse schema".into());}
    let e:Ellipse=serde_json::from_value(value.clone())?;
    let l=length(e.axis);
    if !finite(e.center)||!finite(e.axis)||!l.is_finite()||l<=0.||!e.minor.is_finite()||e.minor<=0.{
        return Err("invalid ellipse".into());
    }
    if ![e.at(1.,1.),e.at(-1.,-1.),e.at(-1.,1.),e.at(1.,-1.)].into_iter().all(finite){return Err("invalid ellipse".into());}
    Ok(e)
}
impl Curve for Ellipse{
    fn closed(&self)->bool{true}
    fn point_at(&self,t:f64)->Point{let angle=t*std::f64::consts::TAU;self.at(angle.cos(),angle.sin())}
}
struct EllipseType;
impl ObjectType for EllipseType{
    fn id(&self)->&'static str{ELLIPSE}
    fn present(&self,s:canvas_core::PresentationSubject<'_>,out:&mut canvas_core::Presentation)->Result<()>{
        let e=ellipse(s.schema,s.payload)?;let a=s.transform.apply(e.center);let b=s.transform.apply(e.at(1.,0.));let c=s.transform.apply(e.at(0.,1.));out.measurement_origin=Some(a);
        out.distance(a,b,"R ",Point::new(b.y-a.y,a.x-b.x));out.distance(a,c,"R ",Point::new(c.y-a.y,a.x-c.x));Ok(())
    }
    fn validate(&self,s:u32,v:&Value)->Result<()>{ellipse(s,v).map(|_|())}
    fn geometry(&self)->Option<&dyn GeometryProvider>{Some(self)}
    fn editing(&self)->Option<&dyn PayloadEditing>{Some(self)}
    fn render(&self,s:u32,v:&Value,out:&mut Vec<Primitive>)->Result<()>{
        let e=ellipse(s,v)?;let p=|x,y|e.at(x,y);
        out.push(path(vec![PathCommand::Move(p(1.,0.)),PathCommand::Cubic(p(1.,K),p(K,1.),p(0.,1.)),PathCommand::Cubic(p(-K,1.),p(-1.,K),p(-1.,0.)),PathCommand::Cubic(p(-1.,-K),p(-K,-1.),p(0.,-1.)),PathCommand::Cubic(p(K,-1.),p(1.,-K),p(1.,0.)),PathCommand::Close]));Ok(())
    }
}
impl GeometryProvider for EllipseType{
    fn anchors(&self,s:u32,v:&Value)->Result<Vec<Point>>{let e=ellipse(s,v)?;Ok(vec![e.center,e.at(1.,0.),e.at(-1.,0.),e.at(0.,1.),e.at(0.,-1.)])}
    fn curves(&self,s:u32,v:&Value)->Result<Vec<Box<dyn Curve>>>{Ok(vec![Box::new(ellipse(s,v)?)])}
}
impl Construction for EllipseType{
    fn object(&self)->&dyn ObjectType{self}
    fn confirm_required(&self,s:&Value)->bool{crate::boundaries::enabled(s)}
    fn draft_rotation_bounds(&self,p:&[Point],s:&Value)->Option<[f64;4]>{(p.len()==2&&self.confirm_required(s)).then(||crate::boundaries::extents(p))}
    fn draft_controls(&self,p:&[Point],s:&Value,v:canvas_core::Viewport)->Vec<canvas_core::CanvasControl>{if self.confirm_required(s){crate::boundaries::controls(p,v)}else{vec![]}}
    fn edit_draft(&self,p:&[Point],key:&str,d:Point,_s:&Value)->Result<Vec<Point>>{crate::boundaries::edit(p,key,d)}

    fn construction_parameters(&self)->Vec<canvas_core::Parameter>{orientation_parameters()}
    fn captures(&self,s:&Value)->&'static [Capture]{if free(s){&[Capture::Endpoints,Capture::Point]}else{&[Capture::Endpoints]}}
    fn capture_hint(&self,step:usize,s:&Value)->Option<&'static str>{Some(if !free(s){"Drag bounding diagonal"}else if step>0{"Choose perpendicular radius"}else if diameter(s){"Drag across first diameter"}else{"Drag center to first radius"})}

    fn tool_id(&self)->&'static str{ELLIPSE_TOOL}
    fn label(&self)->&'static str{"Ellipse"}
    fn icon(&self)->Option<&'static str>{Some("M 22 12 C 22 8 17 5 12 5 C 6 5 2 8 2 12 C 2 16 6 19 12 19 C 17 19 22 16 22 12 Z")}
    fn group(&self)->Option<canvas_core::ToolGroup>{Some(canvas_core::ToolGroup{id:"phenix.geometry.shapes",label:"Shapes"})}
    fn outline_color(&self)->Option<[u8;3]>{Some([36,107,93])}
    fn build(&self,p:&[Point],s:&Value)->Result<ObjectDraft>{
        let [center,tip,width]=axes_input(p,s);
        axis_draft(center,tip,width,|major,minor|Ok(serde_json::to_value(Ellipse{center:Point::new(0.,0.),axis:Point::new(major,0.),minor,mode:Mode::for_settings(s,true)})?))
    }
}
/// Handles remain tied to construction axes, never to whichever dimension
/// currently happens to be the longer one.
fn rounded_handles(mode:Mode,w:f64,h:f64)->Vec<CanvasControl>{
    match mode{
        Mode::Aabb=>vec![CanvasControl::handle("corner_start",Point::new(-w,-h)),CanvasControl::handle("corner_end",Point::new(w,h))],
        Mode::Boundaries=>modes::bound_handles(Point::new(-w,-h),Point::new(w,h)),
        Mode::Diameter=>vec![CanvasControl::handle("first_negative",Point::new(-w,0.)),CanvasControl::handle("first",Point::new(w,0.)),CanvasControl::handle("second",Point::new(0.,h))],
        _=>vec![CanvasControl::handle("first",Point::new(w,0.)),CanvasControl::handle("second",Point::new(0.,h))],
    }
}
fn rounded_guides(mode:Mode,w:f64,h:f64,t:Transform,view:canvas_core::Viewport,out:&mut Vec<Primitive>){
    let p=|x,y|t.apply(Point::new(x,y));
    match mode{
        Mode::Aabb=>{modes::bounds_guides(out,Point::new(-w,-h),Point::new(w,h),t,view);modes::line(out,p(-w,-h),p(w,h),view,true,true);}
        Mode::Boundaries=>modes::bounds_guides(out,Point::new(-w,-h),Point::new(w,h),t,view),
        _=>{
            modes::line(out,if mode==Mode::Diameter||mode==Mode::Legacy{p(-w,0.)}else{p(0.,0.)},p(w,0.),view,true,true);
            modes::line(out,p(0.,0.),p(0.,h),view,true,true);
        }
    }
}
fn resize_box(mode:Mode,w:f64,h:f64,key:&str,q:Point)->Result<(Point,f64,f64)>{
    let mut a=Point::new(-w,-h);let mut b=Point::new(w,h);
    if mode==Mode::Boundaries&&modes::edit_bounds(&mut a,&mut b,key,q){
        return Ok((modes::mid(a,b),(b.x-a.x)/2.,(b.y-a.y)/2.));
    }
    if mode==Mode::Aabb&&matches!(key,"corner_start"|"corner_end"){
        if key=="corner_start"{a=q;}else{b=q;}
        return Ok((modes::mid(a,b),((b.x-a.x)/2.).abs().max(0.01),((b.y-a.y)/2.).abs().max(0.01)));
    }
    let (w,h)=match key{
        "first"|"first_negative"=>(q.x.abs().max(0.01),h),
        "second"=>(w,q.y.abs().max(0.01)),
        _=>return Err("unknown rounded handle".into()),
    };Ok((Point::new(0.,0.),w,h))
}
impl PayloadEditing for EllipseType{
    fn handles(&self,s:u32,v:&Value)->Result<Vec<CanvasControl>>{
        let e=ellipse(s,v)?;let t=Transform::axis_frame(e.center,e.axis).ok_or("invalid ellipse")?;
        Ok(rounded_handles(e.mode,length(e.axis),e.minor).into_iter().map(|mut c|{c.position=t.apply(c.position);c}).collect())
    }
    fn present_guides(&self,s:canvas_core::PresentationSubject<'_>,view:canvas_core::Viewport,out:&mut Vec<Primitive>)->Result<()>{
        let e=ellipse(s.schema,s.payload)?;let t=Transform::axis_frame(e.center,e.axis).ok_or("invalid ellipse")?.then(s.transform);
        rounded_guides(e.mode,length(e.axis),e.minor,t,view,out);Ok(())
    }
    fn conversions(&self,s:canvas_core::PresentationSubject<'_>)->Result<Vec<canvas_core::RepresentationConversion>>{
        let e=ellipse(s.schema,s.payload)?;let t=Transform::axis_frame(e.center,e.axis).ok_or("invalid ellipse")?.then(s.transform);
        modes::proposals(e.mode,&[Mode::Aabb,Mode::Boundaries,Mode::Radius,Mode::Diameter],Point::new(0.,0.),length(e.axis),e.minor,t,|mode,c,w,h,t|{
            Ok(ObjectDraft{payload:serde_json::to_value(Ellipse{center:c,axis:Point::new(w,0.),minor:h,mode})?,transform:t})
        })
    }
    fn edit(&self,s:u32,v:&Value,key:&str,p:Point)->Result<Value>{
        let mut e=ellipse(s,v)?;let t=Transform::axis_frame(e.center,e.axis).ok_or("invalid ellipse")?;
        let (center,w,h)=resize_box(e.mode,length(e.axis),e.minor,key,t.rigid_local(p))?;
        e.center=t.apply(center);e.axis=Point::new(t.0[0]*w,t.0[1]*w);e.minor=h;
        Ok(serde_json::to_value(e)?)
    }
}
// Oval is explicitly a stadium: two parallel segments and two semicircles.
// The rectangle's longer side determines orientation.
#[derive(Clone,Copy,Serialize,Deserialize)]
struct Oval{start:Point,end:Point,#[serde(default,skip_serializing_if="Mode::legacy")] mode:Mode}
#[derive(Clone,Copy)]
struct Stadium{center:Point,half:f64,r:f64,vertical:bool}
impl Stadium{
    fn at(self,x:f64,y:f64)->Point{
        let axis=if self.vertical{Point::new(0.,1.)}else{Point::new(1.,0.)};
        Transform::axis_frame(self.center,axis).expect("validated stadium").apply(Point::new(x,y))
    }
}
fn stadium(s:u32,v:&Value)->Result<Stadium>{
    if s!=1{return Err("unsupported oval schema".into());}
    let o:Oval=serde_json::from_value(v.clone())?;
    let w=(o.end.x-o.start.x).abs()/2.;let h=(o.end.y-o.start.y).abs()/2.;
    if !finite(o.start)||!finite(o.end)||!w.is_finite()||!h.is_finite()||w<=0.||h<=0.{return Err("invalid oval".into());}
    Ok(Stadium{center:Point::new(o.start.x/2.+o.end.x/2.,o.start.y/2.+o.end.y/2.),half:(w-h).abs(),r:w.min(h),vertical:h>w})
}
impl Curve for Stadium{
    fn closed(&self)->bool{true}
    fn point_at(&self,t:f64)->Point{
        let t=t.clamp(0.,1.)*4.;let h=self.half;let r=self.r;
        if t<1.{self.at(-h+2.*h*t,-r)}
        else if t<2.{let a=(t-1.)*std::f64::consts::PI;self.at(h+r*a.sin(),-r*a.cos())}
        else if t<3.{self.at(h-2.*h*(t-2.),r)}
        else{let a=(t-3.)*std::f64::consts::PI;self.at(-h-r*a.sin(),r*a.cos())}
    }
}
struct OvalType;
impl ObjectType for OvalType{
    fn id(&self)->&'static str{OVAL}
    fn present(&self,s:canvas_core::PresentationSubject<'_>,out:&mut canvas_core::Presentation)->Result<()>{
        let o=stadium(s.schema,s.payload)?;let a=s.transform.apply(o.at(-o.half-o.r,0.));let b=s.transform.apply(o.at(o.half+o.r,0.));let c=s.transform.apply(o.at(0.,-o.r));let d=s.transform.apply(o.at(0.,o.r));out.measurement_origin=Some(s.transform.apply(o.center));
        out.distance(a,b,"",Point::new(b.y-a.y,a.x-b.x));out.distance(c,d,"",Point::new(d.y-c.y,c.x-d.x));Ok(())
    }
    fn validate(&self,s:u32,v:&Value)->Result<()>{stadium(s,v).map(|_|())}
    fn geometry(&self)->Option<&dyn GeometryProvider>{Some(self)}
    fn editing(&self)->Option<&dyn PayloadEditing>{Some(self)}
    fn render(&self,s:u32,v:&Value,out:&mut Vec<Primitive>)->Result<()>{
        let o=stadium(s,v)?;let h=o.half;let r=o.r;let k=K*r;let p=|x,y|o.at(x,y);
        out.push(path(vec![PathCommand::Move(p(-h,-r)),PathCommand::Line(p(h,-r)),PathCommand::Cubic(p(h+k,-r),p(h+r,-k),p(h+r,0.)),PathCommand::Cubic(p(h+r,k),p(h+k,r),p(h,r)),PathCommand::Line(p(-h,r)),PathCommand::Cubic(p(-h-k,r),p(-h-r,k),p(-h-r,0.)),PathCommand::Cubic(p(-h-r,-k),p(-h-k,-r),p(-h,-r)),PathCommand::Close]));Ok(())
    }
}
impl GeometryProvider for OvalType{
    fn anchors(&self,s:u32,v:&Value)->Result<Vec<Point>>{let o=stadium(s,v)?;Ok(vec![o.center,o.at(-o.half-o.r,0.),o.at(o.half+o.r,0.),o.at(0.,-o.r),o.at(0.,o.r)])}
    fn curves(&self,s:u32,v:&Value)->Result<Vec<Box<dyn Curve>>>{Ok(vec![Box::new(stadium(s,v)?)])}
}
impl Construction for OvalType{
    fn object(&self)->&dyn ObjectType{self}
    fn confirm_required(&self,s:&Value)->bool{crate::boundaries::enabled(s)}
    fn draft_rotation_bounds(&self,p:&[Point],s:&Value)->Option<[f64;4]>{(p.len()==2&&self.confirm_required(s)).then(||crate::boundaries::extents(p))}
    fn draft_controls(&self,p:&[Point],s:&Value,v:canvas_core::Viewport)->Vec<canvas_core::CanvasControl>{if self.confirm_required(s){crate::boundaries::controls(p,v)}else{vec![]}}
    fn edit_draft(&self,p:&[Point],key:&str,d:Point,_s:&Value)->Result<Vec<Point>>{crate::boundaries::edit(p,key,d)}

    fn construction_parameters(&self)->Vec<canvas_core::Parameter>{orientation_parameters()}
    fn captures(&self,s:&Value)->&'static [Capture]{if free(s){&[Capture::Endpoints,Capture::Point]}else{&[Capture::Endpoints]}}
    fn capture_hint(&self,step:usize,s:&Value)->Option<&'static str>{Some(if !free(s){"Drag bounding diagonal"}else if step>0{"Choose perpendicular radius"}else if diameter(s){"Drag across first diameter"}else{"Drag center to first radius"})}

    fn tool_id(&self)->&'static str{OVAL_TOOL}
    fn label(&self)->&'static str{"Oval"}
    fn icon(&self)->Option<&'static str>{Some("M 8 5 L 16 5 C 24 5 24 19 16 19 L 8 19 C 0 19 0 5 8 5 Z")}
    fn group(&self)->Option<canvas_core::ToolGroup>{Some(canvas_core::ToolGroup{id:"phenix.geometry.shapes",label:"Shapes"})}
    fn outline_color(&self)->Option<[u8;3]>{Some([36,107,93])}
    fn build(&self,p:&[Point],s:&Value)->Result<ObjectDraft>{
        let [center,tip,width]=axes_input(p,s);
        axis_draft(center,tip,width,|major,minor|{
            Ok(serde_json::to_value(Oval{start:Point::new(-major,-minor),end:Point::new(major,minor),mode:Mode::for_settings(s,true)})?)
        })
    }
}
impl PayloadEditing for OvalType{
    fn handles(&self,s:u32,v:&Value)->Result<Vec<CanvasControl>>{
        stadium(s,v)?;let o:Oval=serde_json::from_value(v.clone())?;
        let c=mid(o.start,o.end);let w=(o.end.x-o.start.x).abs()/2.;let h=(o.end.y-o.start.y).abs()/2.;
        Ok(rounded_handles(o.mode,w,h).into_iter().map(|mut p|{p.position=Point::new(p.position.x+c.x,p.position.y+c.y);p}).collect())
    }
    fn present_guides(&self,s:canvas_core::PresentationSubject<'_>,view:canvas_core::Viewport,out:&mut Vec<Primitive>)->Result<()>{
        stadium(s.schema,s.payload)?;let o:Oval=serde_json::from_value(s.payload.clone())?;
        rounded_guides(o.mode,(o.end.x-o.start.x).abs()/2.,(o.end.y-o.start.y).abs()/2.,Transform::translation(mid(o.start,o.end)).then(s.transform),view,out);Ok(())
    }
    fn conversions(&self,s:canvas_core::PresentationSubject<'_>)->Result<Vec<canvas_core::RepresentationConversion>>{
        stadium(s.schema,s.payload)?;let o:Oval=serde_json::from_value(s.payload.clone())?;
        modes::proposals(o.mode,&[Mode::Aabb,Mode::Boundaries,Mode::Radius,Mode::Diameter],mid(o.start,o.end),(o.end.x-o.start.x).abs()/2.,(o.end.y-o.start.y).abs()/2.,s.transform,|mode,c,w,h,t|{
            Ok(ObjectDraft{payload:serde_json::to_value(Oval{start:Point::new(c.x-w,c.y-h),end:Point::new(c.x+w,c.y+h),mode})?,transform:t})
        })
    }
    fn edit(&self,s:u32,v:&Value,key:&str,p:Point)->Result<Value>{
        stadium(s,v)?;let mut o:Oval=serde_json::from_value(v.clone())?;
        let c=mid(o.start,o.end);
        let (shift,w,h)=resize_box(o.mode,(o.end.x-o.start.x).abs()/2.,(o.end.y-o.start.y).abs()/2.,key,Point::new(p.x-c.x,p.y-c.y))?;
        let c=Point::new(c.x+shift.x,c.y+shift.y);
        o.start=Point::new(c.x-w,c.y-h);o.end=Point::new(c.x+w,c.y+h);
        Ok(serde_json::to_value(o)?)
    }
}
pub fn register(r:&mut phenix_plugin::Registrar)->std::result::Result<(),phenix_plugin::Failure>{
    r.add(ObjectContribution(Box::new(EllipseType)))?;
    r.add(ToolContribution(Box::new(ConstructionTool(EllipseType))))?;
    r.add(ObjectContribution(Box::new(OvalType)))?;
    r.add(ToolContribution(Box::new(ConstructionTool(OvalType))))?;
    canvas_core::register_reference(r,||EllipseType,"phenix.geometry.guide.ellipse","phenix.geometry.construct.ellipse","Construct ellipse")?;
    canvas_core::register_reference(r,||OvalType,"phenix.geometry.guide.oval","phenix.geometry.construct.oval","Construct oval")
}
