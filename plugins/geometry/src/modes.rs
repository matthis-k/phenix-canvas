//! Geometry-owned construction representations and guide presentation.
//! Mode is persisted with the payload; the same outline can have different
//! controls. Legacy data has no construction provenance.
use canvas_core::{Color,Point,PathCommand,Primitive,Stroke,Transform,Viewport,RepresentationConversion,ObjectDraft,Result,CanvasControl};
use serde::{Deserialize,Serialize};
#[derive(Clone,Copy,Debug,Default,PartialEq,Eq,Serialize,Deserialize)]
#[serde(rename_all="snake_case")]
pub enum Mode{#[default] Legacy,Aabb,Boundaries,Edge,Radius,Diameter}
/// Orientation acquisition is independent of the stored local representation.
/// A diagonal can only capture at the canvas angle, whereas a staged box
/// can rotate before commit and a directed capture determines its own angle.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum CaptureOrientation{CanvasFixed,RotatableDraft,GestureDefined}
impl Mode{
    pub const RECTANGLE:&[Self]=&[Self::Aabb,Self::Boundaries,Self::Edge];
    pub const ROUNDED:&[Self]=&[Self::Aabb,Self::Boundaries,Self::Radius,Self::Diameter];
    pub fn legacy(&self)->bool{*self==Self::Legacy}
    pub fn from_settings(s:&serde_json::Value)->Self{
        serde_json::from_value(s["construction_mode"].clone()).unwrap_or(Self::Aabb)
    }
    pub fn orientation(self)->CaptureOrientation{match self{
        Self::Aabb|Self::Legacy=>CaptureOrientation::CanvasFixed,
        Self::Boundaries=>CaptureOrientation::RotatableDraft,
        Self::Edge|Self::Radius|Self::Diameter=>CaptureOrientation::GestureDefined,
    }}
    pub fn captures(self)->&'static [canvas_core::Capture]{
        use canvas_core::Capture;
        match self.orientation(){CaptureOrientation::GestureDefined=>&[Capture::Endpoints,Capture::Point],_=>&[Capture::Endpoints]}
    }
    pub fn staged(self)->bool{self.orientation()==CaptureOrientation::RotatableDraft}
    fn key(self)->&'static str{match self{Self::Legacy=>"legacy",Self::Aabb=>"aabb",Self::Boundaries=>"boundaries",Self::Edge=>"edge",Self::Radius=>"radius",Self::Diameter=>"diameter"}}
    fn name(self)->&'static str{match self{Self::Legacy=>"Legacy",Self::Aabb=>"Diagonal bounds",Self::Boundaries=>"Four boundaries",Self::Edge=>"Base and height",Self::Radius=>"Radius-first",Self::Diameter=>"Diameter-first"}}
    fn capture_label(self)->&'static str{match self{
        Self::Legacy=>"Endpoints",Self::Aabb=>"Quick diagonal · canvas angle",Self::Boundaries=>"Four boundaries · rotatable draft",
        Self::Edge=>"Base and height · free angle",Self::Radius=>"Radius first · free angle",Self::Diameter=>"Diameter first · free angle"
    }}
    pub fn parameter(modes:&[Self])->canvas_core::Parameter{
        canvas_core::Parameter{key:"construction_mode",label:"Construction",default:serde_json::json!("aabb"),
            kind:canvas_core::ParameterKind::Choice{choices:modes.iter().map(|m|(m.capture_label(),serde_json::json!(m.key()))).collect()},
            quick:true,icon:Some("M 3 3 L 21 3 L 21 21 L 3 21 Z M 3 21 L 21 3"),logarithmic:false,percentage:false,integer:false}
    }
}
pub fn mid(a:Point,b:Point)->Point{Point::new((a.x+b.x)/2.,(a.y+b.y)/2.)}
pub fn line(out:&mut Vec<Primitive>,a:Point,b:Point,view:Viewport,emphasis:bool,arrow:bool){
    let d=Point::new(b.x-a.x,b.y-a.y);let len=d.x.hypot(d.y);if len<=1e-9{return;}
    let mut commands=vec![PathCommand::Move(a),PathCommand::Line(b)];
    if arrow{
        let x=d.x/len;let y=d.y/len;let size=(8./view.scale).min(len/3.);
        commands.extend([PathCommand::Move(Point::new(b.x-size*x+size*0.55*y,b.y-size*y-size*0.55*x)),PathCommand::Line(b),PathCommand::Line(Point::new(b.x-size*x-size*0.55*y,b.y-size*y+size*0.55*x))]);
    }
    out.push(Primitive::Path{commands,fill:None,stroke:Some(Stroke{color:if emphasis{Color(26,111,157)}else{Color(103,160,216)},width:if emphasis{2.4/view.scale}else{1.3/view.scale},opacity:1.})});
}
pub fn bounds_guides(out:&mut Vec<Primitive>,a:Point,b:Point,t:Transform,v:Viewport){
    let p=[a,Point::new(b.x,a.y),b,Point::new(a.x,b.y)];
    for i in 0..4{line(out,t.apply(p[i]),t.apply(p[(i+1)%4]),v,false,false);}
}
pub fn bound_handles(a:Point,b:Point)->Vec<CanvasControl>{
    let c=mid(a,b);
    vec![CanvasControl::handle("left",Point::new(a.x,c.y)),CanvasControl::handle("right",Point::new(b.x,c.y)),CanvasControl::handle("top",Point::new(c.x,a.y)),CanvasControl::handle("bottom",Point::new(c.x,b.y))]
}
pub fn edit_bounds(a:&mut Point,b:&mut Point,key:&str,p:Point)->bool{
    match key{"left"=>a.x=p.x.min(b.x-0.01),"right"=>b.x=p.x.max(a.x+0.01),"top"=>a.y=p.y.min(b.y-0.01),"bottom"=>b.y=p.y.max(a.y+0.01),_=>return false};true
}
/// A conversion can target the existing local frame or explicitly constrain
/// its angle. Capture constraints do not imply a permanent object constraint.
#[derive(Clone,Copy)]
enum FrameConstraint{Preserve,FixedAngle(f64)}
struct BoxFrame{center:Point,w:f64,h:f64,t:Transform}
impl BoxFrame{
    fn resolve(&self,constraint:FrameConstraint)->Option<(Point,Transform,Option<String>)>{
        let FrameConstraint::FixedAngle(angle)=constraint else{return Some((self.center,self.t,None));};
        let [a,b,c,d,_,_]=self.t.0;
        let rigid=(a*a+b*b-1.).abs()<1e-8&&(c*c+d*d-1.).abs()<1e-8&&(a*c+b*d).abs()<1e-8&&(a*d-b*c-1.).abs()<1e-8;
        if !rigid{return None;}
        let (sin,cos)=angle.sin_cos();
        if (a-cos).abs().max((b-sin).abs()).max((c+sin).abs()).max((d-cos).abs())<1e-8{return Some((self.center,self.t,None));}
        let center=self.t.apply(self.center);
        let t=Transform([cos,sin,-sin,cos,0.,0.]);
        let local=t.inverse()?.apply(center);
        Some((local,t,Some("rotation will be lost; center and local dimensions retained".into())))
    }
}
/// Standard shapes all support arbitrary angles after commit. A conversion
/// to a different editing representation preserves the frame. A fixed-angle
/// target is a separate, explicit operation rather than an implicit reset.
pub fn proposals(current:Mode,targets:&[Mode],center:Point,w:f64,h:f64,t:Transform,mut build:impl FnMut(Mode,Point,f64,f64,Transform)->Result<ObjectDraft>)->Result<Vec<RepresentationConversion>>{
    let frame=BoxFrame{center,w,h,t};
    let mut result=vec![];
    for &mode in targets{
        if mode==current{continue;}
        let (c,t,warning)=frame.resolve(FrameConstraint::Preserve).expect("preserve frame");
        result.push(RepresentationConversion{key:mode.key().into(),label:format!("Convert to {}",mode.name()),draft:build(mode,c,frame.w,frame.h,t)?,warning});
    }
    if let Some((c,t,Some(warning)))=frame.resolve(FrameConstraint::FixedAngle(0.)){
        let mode=if targets.contains(&current){current}else{Mode::Aabb};
        result.push(RepresentationConversion{key:"align_canvas".into(),label:"Reset rotation to canvas".into(),draft:build(mode,c,frame.w,frame.h,t)?,warning:Some(warning)});
    }
    Ok(result)
}
