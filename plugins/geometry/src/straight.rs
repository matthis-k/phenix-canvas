//! Shared implementation for parameterized straight-edge shapes. Shape
//! definitions are static geometry; runtime contributions use the open traits.
use canvas_core::{Color,Curve,GeometryProvider,Capture,Construction,ConstructionTool,ObjectDraft,PayloadEditing,CanvasControl,ObjectContribution,ObjectType,PathCommand,Point, Primitive,Projection,Result,Stroke,ToolContribution,Transform};
use serde::{Serialize,Deserialize};
use serde_json::Value;
use std::marker::PhantomData;
use crate::modes::{self,Mode};

pub const LINE_TOOL:&str="phenix.geometry.line-tool";
pub const RECT_TOOL:&str="phenix.geometry.rectangle-tool";
#[derive(Clone,Copy,Serialize,Deserialize)]
struct Ends{start:Point,end:Point,#[serde(default,skip_serializing_if="Mode::legacy")] mode:Mode}
trait Shape:Send+Sync+'static{
    const TYPE:&'static str;
    const TOOL:&'static str;
    const LABEL:&'static str;
    const ICON:&'static str;
    const HINT:&'static str;
    fn vertices(e:Ends)->Vec<Point>;
    fn closed()->bool;
    fn valid(e:Ends)->bool;
    fn oriented()->bool{false}
}
struct Line;
impl Shape for Line{
    const TYPE:&'static str="phenix.geometry.line";
    const TOOL:&'static str=LINE_TOOL;
    const LABEL:&'static str="Line";
    const HINT:&'static str="Drag start to end";
    const ICON:&'static str="M 4 20 L 20 4";
    fn vertices(e:Ends)->Vec<Point>{vec![e.start,e.end]}
    fn closed()->bool{false}
    fn valid(e:Ends)->bool{e.start!=e.end}
}
struct Rectangle;
impl Shape for Rectangle{
    fn oriented()->bool{true}
    const TYPE:&'static str="phenix.geometry.rectangle";
    const TOOL:&'static str=RECT_TOOL;
    const LABEL:&'static str="Rectangle";
    const HINT:&'static str="Drag between opposite corners";
    const ICON:&'static str="M 3 5 L 21 5 L 21 19 L 3 19 Z";
    fn vertices(e:Ends)->Vec<Point>{
        vec![e.start,Point::new(e.end.x,e.start.y),e.end,Point::new(e.start.x,e.end.y)]
    }
    fn closed()->bool{true}
    fn valid(e:Ends)->bool{e.start.x!=e.end.x&&e.start.y!=e.end.y}
}
fn decode<S:Shape>(schema:u32,value:&Value)->Result<Ends>{
    if schema!=1{return Err("unsupported shape schema".into());}
    let e:Ends=serde_json::from_value(value.clone())?;
    if ![e.start.x,e.start.y,e.end.x,e.end.y].iter().all(|v|v.is_finite()) || !S::valid(e){return Err("invalid shape".into());}
    Ok(e)
}
struct Edge(Point,Point);
impl Curve for Edge{
    fn point_at(&self,t:f64)->Point{Point::new(self.0.x+(self.1.x-self.0.x)*t,self.0.y+(self.1.y-self.0.y)*t)}
    fn project(&self,q:Point,t:Transform)->Option<Projection>{
        let a=t.apply(self.0);let b=t.apply(self.1);let dx=b.x-a.x;let dy=b.y-a.y;
        let len=dx*dx+dy*dy;let u=if len>0.{((q.x-a.x)*dx+(q.y-a.y)*dy)/len}else{0.}.clamp(0.,1.);
        Some(Projection::new(Point::new(a.x+u*dx,a.y+u*dy),q,u))
    }
}
struct Provider<S:Shape>(PhantomData<S>);
impl<S:Shape> ObjectType for Provider<S>{
    fn id(&self)-> &'static str{S::TYPE}
    fn validate(&self,schema:u32,p:&Value)->Result<()>{decode::<S>(schema,p).map(|_|())}
    fn geometry(&self)->Option<&dyn GeometryProvider>{Some(self)}
    fn present(&self,s:canvas_core::PresentationSubject<'_>,out:&mut canvas_core::Presentation)->Result<()>{
        let points=S::vertices(decode::<S>(s.schema,s.payload)?);let a=s.transform.apply(points[0]);let b=s.transform.apply(points[1]);out.measurement_origin=Some(if S::closed(){let c=s.transform.apply(points[2]);Point::new((a.x+c.x)/2.,(a.y+c.y)/2.)}else{Point::new((a.x+b.x)/2.,(a.y+b.y)/2.)});
        out.distance(a,b,"",Point::new(b.y-a.y,a.x-b.x));
        if S::closed(){let c=s.transform.apply(points[2]);out.distance(b,c,"",Point::new(c.y-b.y,b.x-c.x));}
        else{out.measure(canvas_core::Quantity::Angle((b.y-a.y).atan2(b.x-a.x)),"",a,Point::new(0.,-1.),20.);}
        Ok(())
    }
    fn editing(&self)->Option<&dyn PayloadEditing>{Some(self)}
    fn render(&self,schema:u32,p:&Value,out:&mut Vec<Primitive>)->Result<()>{
        let points=S::vertices(decode::<S>(schema,p)?);
        let mut commands=vec![PathCommand::Move(points[0])];
        commands.extend(points.iter().skip(1).copied().map(PathCommand::Line));
        if S::closed(){commands.push(PathCommand::Close);}
        out.push(Primitive::Path{commands,fill:None,stroke:Some(Stroke{color:Color(36,107,93),width:2.,opacity:1.})});Ok(())
    }
}
impl<S:Shape> GeometryProvider for Provider<S>{
    fn anchors(&self,schema:u32,p:&Value)->Result<Vec<Point>>{Ok(S::vertices(decode::<S>(schema,p)?))}
    fn curves(&self,schema:u32,p:&Value)->Result<Vec<Box<dyn Curve>>>{
        let points=S::vertices(decode::<S>(schema,p)?);
        let mut curves:Vec<Box<dyn Curve>>=points.windows(2).map(|w|Box::new(Edge(w[0],w[1])) as Box<dyn Curve>).collect();
        if S::closed(){curves.push(Box::new(Edge(*points.last().unwrap(),points[0])));}
        Ok(curves)
    }
}
impl<S:Shape> Construction for Provider<S>{
    fn object(&self)->&dyn ObjectType{self}
    fn confirm_required(&self,s:&Value)->bool{S::oriented()&&crate::boundaries::enabled(s)}
    fn draft_rotation_bounds(&self,p:&[Point],s:&Value)->Option<[f64;4]>{(p.len()==2&&self.confirm_required(s)).then(||crate::boundaries::extents(p))}
    fn draft_controls(&self,p:&[Point],s:&Value,v:canvas_core::Viewport)->Vec<canvas_core::CanvasControl>{if self.confirm_required(s){crate::boundaries::controls(p,v)}else{vec![]}}
    fn edit_draft(&self,p:&[Point],key:&str,d:Point,_s:&Value)->Result<Vec<Point>>{crate::boundaries::edit(p,key,d)}

    fn construction_parameters(&self)->Vec<canvas_core::Parameter>{if S::oriented(){vec![canvas_core::Parameter::toggle("free_orientation","Free orientation",false).quick("M 3 3 L 21 3 L 21 21 L 3 21 Z M 3 21 L 21 3"),canvas_core::Parameter::toggle("boundaries","Adjust four boundaries",false)]}else{vec![]}}
    fn captures(&self,s:&Value)->&'static [Capture]{if S::oriented()&&s["free_orientation"].as_bool()==Some(true){&[Capture::Endpoints,Capture::Point]}else{&[Capture::Endpoints]}}
    fn capture_hint(&self,step:usize,s:&Value)->Option<&'static str>{if self.captures(s).len()==2{Some(if step==0{"Drag first edge"}else{"Choose perpendicular height"})}else{Some(S::HINT)}}
    fn build(&self,p:&[Point],s:&Value)->Result<ObjectDraft>{if self.captures(s).len()==1{
        let mode=if S::oriented(){Mode::for_settings(s,false)}else{Mode::Legacy};
        let (start,end)=if mode==Mode::Boundaries{(Point::new(p[0].x.min(p[1].x),p[0].y.min(p[1].y)),Point::new(p[0].x.max(p[1].x),p[0].y.max(p[1].y)))}else{(p[0],p[1])};
        return Ok(ObjectDraft::local(serde_json::to_value(Ends{start,end,mode})?));}
        let axis=Point::new(p[1].x-p[0].x,p[1].y-p[0].y);let frame=Transform::axis_frame(p[0],axis).ok_or("invalid edge")?;
        let h=frame.rigid_local(p[2]).y;Ok(ObjectDraft{payload:serde_json::to_value(Ends{start:Point::new(0.,0.),end:Point::new(axis.x.hypot(axis.y),h),mode:Mode::Edge})?,transform:frame})
    }
    fn tool_id(&self)->&'static str{S::TOOL}
    fn label(&self)->&'static str{S::LABEL}
    fn icon(&self)->Option<&'static str>{Some(S::ICON)}
    fn group(&self)->Option<canvas_core::ToolGroup>{Some(canvas_core::ToolGroup{id:"phenix.geometry.shapes",label:"Shapes"})}
    fn outline_color(&self)->Option<[u8;3]>{Some([36,107,93])}
}
impl<S:Shape> PayloadEditing for Provider<S>{
    fn handles(&self,s:u32,v:&Value)->Result<Vec<CanvasControl>>{
        let e=decode::<S>(s,v)?;
        Ok(match e.mode{
            Mode::Edge=>vec![CanvasControl::handle("base_start",e.start),CanvasControl::handle("base_end",Point::new(e.end.x,e.start.y)),CanvasControl::handle("height",Point::new((e.start.x+e.end.x)/2.,e.end.y))],
            Mode::Boundaries=>modes::bound_handles(e.start,e.end),
            _=>vec![CanvasControl::handle("start",e.start),CanvasControl::handle("end",e.end)],
        })
    }
    fn guide_lines(&self,s:u32,v:&Value)->Result<Vec<(Point,Point)>>{
        let e=decode::<S>(s,v)?;Ok(vec![(e.start,e.end)])
    }
    fn present_guides(&self,s:canvas_core::PresentationSubject<'_>,view:canvas_core::Viewport,out:&mut Vec<Primitive>)->Result<()>{
        let e=decode::<S>(s.schema,s.payload)?;let t=s.transform;
        match e.mode{
            Mode::Edge=>{
                let b=Point::new(e.end.x,e.start.y);let c=modes::mid(e.start,b);
                modes::line(out,t.apply(e.start),t.apply(b),view,true,false);
                modes::line(out,t.apply(c),t.apply(Point::new(c.x,e.end.y)),view,true,true);
            }
            Mode::Boundaries=>modes::bounds_guides(out,e.start,e.end,t,view),
            _=>modes::line(out,t.apply(e.start),t.apply(e.end),view,false,true),
        }Ok(())
    }
    fn conversions(&self,s:canvas_core::PresentationSubject<'_>)->Result<Vec<canvas_core::RepresentationConversion>>{
        if !S::oriented(){return Ok(vec![]);}
        let e=decode::<S>(s.schema,s.payload)?;
        modes::proposals(e.mode,&[Mode::Aabb,Mode::Boundaries,Mode::Edge],modes::mid(e.start,e.end),(e.end.x-e.start.x).abs()/2.,(e.end.y-e.start.y).abs()/2.,s.transform,|mode,c,w,h,t|{
            let (start,end)=if mode==Mode::Edge&&t==s.transform{(e.start,e.end)}else{(Point::new(c.x-w,c.y-h),Point::new(c.x+w,c.y+h))};
            Ok(ObjectDraft{payload:serde_json::to_value(Ends{start,end,mode})?,transform:t})
        })
    }
    fn edit(&self,s:u32,v:&Value,key:&str,p:Point)->Result<Value>{
        let mut e=decode::<S>(s,v)?;
        match key{
            "start"=>e.start=p,"end"=>e.end=p,
            "base_start" if e.mode==Mode::Edge=>e.start.x=p.x,
            "base_end" if e.mode==Mode::Edge=>e.end.x=p.x,
            "height" if e.mode==Mode::Edge=>e.end.y=p.y,
            _=>{if e.mode!=Mode::Boundaries||!modes::edit_bounds(&mut e.start,&mut e.end,key,p){return Err("unknown endpoint".into());}}
        }
        Ok(serde_json::to_value(e)?)
    }
}
fn register_shape<S:Shape>(r:&mut phenix_plugin::Registrar)->std::result::Result<(),phenix_plugin::Failure>{
    r.add(ObjectContribution(Box::new(Provider::<S>(PhantomData))))?;
    r.add(ToolContribution(Box::new(ConstructionTool(Provider::<S>(PhantomData)))))
}
pub fn register(r:&mut phenix_plugin::Registrar)->std::result::Result<(),phenix_plugin::Failure>{
    register_shape::<Line>(r)?;register_shape::<Rectangle>(r)?;
    canvas_core::register_reference(r,||Provider::<Line>(PhantomData),"phenix.geometry.guide.line","phenix.geometry.construct.line","Construct line")?;
    canvas_core::register_reference(r,||Provider::<Rectangle>(PhantomData),"phenix.geometry.guide.rectangle","phenix.geometry.construct.rectangle","Construct rectangle")
}
