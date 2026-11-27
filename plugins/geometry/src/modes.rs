//! Geometry-owned construction representations and guide presentation.
//! Mode is persisted with the payload; the same outline can have different
//! controls. Legacy data has no construction provenance.
use canvas_core::{Color,Point,PathCommand,Primitive,Stroke,Transform,Viewport,RepresentationConversion,ObjectDraft,Result,CanvasControl};
use serde::{Deserialize,Serialize};
#[derive(Clone,Copy,Debug,Default,PartialEq,Eq,Serialize,Deserialize)]
#[serde(rename_all="snake_case")]
pub enum Mode{#[default] Legacy,Aabb,Boundaries,Edge,Radius,Diameter}
impl Mode{
    pub fn legacy(&self)->bool{*self==Self::Legacy}
    pub fn for_settings(s:&serde_json::Value,rounded:bool)->Self{
        if s["free_orientation"].as_bool()==Some(true){
            if !rounded{Self::Edge}else if s["diameter"].as_bool()==Some(true){Self::Diameter}else{Self::Radius}
        }else if crate::boundaries::enabled(s){Self::Boundaries}else{Self::Aabb}
    }
    fn key(self)->&'static str{match self{Self::Legacy=>"legacy",Self::Aabb=>"aabb",Self::Boundaries=>"boundaries",Self::Edge=>"edge",Self::Radius=>"radius",Self::Diameter=>"diameter"}}
    fn name(self)->&'static str{match self{Self::Legacy=>"Legacy",Self::Aabb=>"Axis-aligned diagonal",Self::Boundaries=>"Four boundaries",Self::Edge=>"Base and height",Self::Radius=>"Radius-first",Self::Diameter=>"Diameter-first"}}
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
/// Convert a local orthogonal box representation. For axis-aligned targets,
/// quarter turns are exact and exchange dimensions; arbitrary rotations
/// require consent and are reset around the same world center. Non-rigid
/// transforms are deliberately not offered as lossy conversions.
pub fn proposals(current:Mode,targets:&[Mode],center:Point,w:f64,h:f64,t:Transform,mut build:impl FnMut(Mode,Point,f64,f64,Transform)->Result<ObjectDraft>)->Result<Vec<RepresentationConversion>>{
    let [a,b,c,d,_,_]=t.0;
    let rigid=(a*a+b*b-1.).abs()<1e-8&&(c*c+d*d-1.).abs()<1e-8&&(a*c+b*d).abs()<1e-8&&(a*d-b*c-1.).abs()<1e-8;
    let mut result=vec![];
    for &mode in targets{
        let aligned=matches!(mode,Mode::Aabb|Mode::Boundaries);
        if mode==current&&(!aligned||(b.abs()<1e-8&&c.abs()<1e-8)){continue;}
        let (center,w,h,t,warning)=if aligned{
            if !rigid{continue;}
            let (w,h,warning)=if b.abs()<1e-8&&c.abs()<1e-8{(w,h,None)}
            else if a.abs()<1e-8&&d.abs()<1e-8{(h,w,None)}
            else{(w,h,Some("rotation will be lost; center and local dimensions retained".into()))};
            (t.apply(center),w,h,Transform::default(),warning)
        }else{(center,w,h,t,None)};
        result.push(RepresentationConversion{key:mode.key().into(),label:format!("Convert to {}",mode.name()),draft:build(mode,center,w,h,t)?,warning});
    }
    Ok(result)
}
