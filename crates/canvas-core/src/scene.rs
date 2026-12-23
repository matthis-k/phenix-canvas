//! What a page looks like: the closed set of shapes that every renderer draws.
use super::*;
use std::fmt::Write;

/// Deliberately closed graphics vocabulary; it describes output, not object types.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub enum PathCommand { Move(Point), Line(Point), Cubic(Point, Point, Point), Close }
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Color(pub u8, pub u8, pub u8);
#[derive(Clone, Debug, PartialEq)]
pub struct Stroke { pub color: Color, pub width: f64, pub opacity: f64 }
#[derive(Clone, Debug, PartialEq)]
pub enum Primitive {
    /// Connected strip of cross sections, with continuous vertex coverage.
    /// The two edges share vertices between adjacent sections; no round
    /// caps or independent alpha compositing at interior sample boundaries.
    Ribbon { sections: Vec<RibbonSection>, color:Color },
    Path { commands: Vec<PathCommand>, fill: Option<Color>, stroke: Option<Stroke> },
    PaintedPath { commands: Vec<PathCommand>, paint: PathPaint },
    Image { asset:u64, rect:[f64;4] },
    /// Transient UI text, never part of object rendering or export.
    OverlayLabel {position:Point,text:String,size:f64,color:Color},
}
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct RibbonSection {pub left:Point,pub right:Point,pub opacity:f64}

impl RibbonSection{
    pub fn contour(sections:&[Self])->Vec<PathCommand>{
        let Some(first)=sections.first()else{return vec![];};
        let mut path=vec![PathCommand::Move(first.left)];
        path.extend(sections.iter().skip(1).map(|s|PathCommand::Line(s.left)));
        path.extend(sections.iter().rev().map(|s|PathCommand::Line(s.right)));
        path.push(PathCommand::Close);path
    }
}
pub(crate) fn render_object(provider:&dyn ObjectType,o:&Object,out:&mut Vec<Primitive>)->Result<()>{
    if o.geometry_unavailable{return Ok(());}
    let start=out.len();
    provider.render(o.schema,&o.payload,out)?;
    if out[start..].iter().any(|p|matches!(p,Primitive::OverlayLabel{..})){return Err("overlay labels are not document content".into());}
    if out[start..].iter().any(|p|matches!(p,Primitive::PaintedPath{paint,..} if !paint.valid())){
        return Err("invalid path paint primitive".into());
    }
    if let Some(style)=&o.outline{style.apply(&mut out[start..]);}
    Ok(())
}
pub(crate) fn render_document(document:&Document,contributions:&Contributions)->Result<Scene>{render_filtered(document,contributions,None)}
pub(crate) fn render_filtered(document:&Document,contributions:&Contributions,ids:Option<&BTreeSet<u64>>)->Result<Scene>{
        let mut scene = Scene::default();
        for layer in document.visible_layers() {
            for o in document.objects().iter().filter(|o| o.layer == layer.id) {
                if o.geometry_unavailable||ids.is_some_and(|ids|!ids.contains(&o.id)){continue;}
                append_rendered_object(document,contributions,o,&mut scene)?;
            }
        }
        Ok(scene)
}
pub(crate) fn append_rendered_object(document:&Document,contributions:&Contributions,o:&Object,scene:&mut Scene)->Result<()>{
    if let Some(primitives)=contributions.object_paths(o)? {
        for p in primitives.iter() {
            if let Primitive::Image{asset,rect}=p {
                if !o.resources.contains(asset) || !rect.iter().all(|v|v.is_finite()) || rect[2]<=0. || rect[3]<=0. {return Err("invalid image primitive".into());}
            }
        }
        contributions.remember_hit_bounds(o,&primitives)?;
        let mut paths=primitives.as_ref().clone();
        if let Some(resolved)=contributions.resolved_named_color(o,document.named_palette()){
            resolved.paint_primitives(&mut paths);
        }
        scene.groups.push((o.transform, paths,Some(o.id)));
    } else { scene.unavailable.push(o.id); }
    Ok(())
}

/// Conservative local bounds for finite raster geometry. A scene group
/// containing text or unknown extents is intentionally not culled.
pub fn render_bounds(paths:&[Primitive])->Option<[f64;4]>{
    if paths.iter().any(|p|matches!(p,Primitive::OverlayLabel{..})){return None;}
    interaction::conservative_bounds(paths,Transform::default()).filter(|b|b.iter().all(|x|x.is_finite()))
}
#[derive(Default)]
pub struct Scene { pub groups: Vec<(Transform, Vec<Primitive>, Option<u64>)>, pub unavailable: Vec<u64> }

/// SVG is an experimental rendering adapter, not the authoritative document format.
pub fn svg(scene: &Scene, width: u32, height: u32) -> String {
    let mut out = format!("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"{width}\" height=\"{height}\" viewBox=\"0 0 {width} {height}\">\n");
    fn color(c: Color) -> String { format!("#{:02x}{:02x}{:02x}", c.0, c.1, c.2) }
    let mut paint_serial = 0;
    for (transform, primitives, _) in &scene.groups {
        let [a,b,c,d,e,f] = transform.0;
        let _ = writeln!(out, "<g transform=\"matrix({a} {b} {c} {d} {e} {f})\">");
        for primitive in primitives {
            match primitive {
                Primitive::OverlayLabel{..}=>{},
                // The standalone SVG experiment has no asset resolver; export a
                // visible placeholder rather than implying raster round-trip.
                Primitive::Image { rect:[x,y,w,h], .. } => {
                    let _=writeln!(out,"<rect x=\"{x}\" y=\"{y}\" width=\"{w}\" height=\"{h}\" fill=\"#ddd\"/>");
                }
                Primitive::Ribbon{sections,color:c}=>{
                    // SVG uses one filled outline for constant coverage and
                    // per-section coverage approximations otherwise (vector fallback).
                    if let Some(first)=sections.first(){
                        if sections.iter().all(|s|s.opacity==first.opacity){
                            let points=sections.iter().map(|s|s.left).chain(sections.iter().rev().map(|s|s.right)).map(|p|format!("{},{}",p.x,p.y)).collect::<Vec<_>>().join(" ");
                            let _=writeln!(out,"<polygon points=\"{points}\" fill=\"{}\" fill-opacity=\"{}\"/>",color(*c),first.opacity);
                        }else{
                            for pair in sections.windows(2){
                                let a=pair[0];let b=pair[1];
                                // SVG export is a piecewise coverage approximation.
                                let _=writeln!(out,"<polygon points=\"{},{} {},{} {},{} {},{}\" fill=\"{}\" fill-opacity=\"{}\"/>",a.left.x,a.left.y,b.left.x,b.left.y,b.right.x,b.right.y,a.right.x,a.right.y,color(*c),(a.opacity+b.opacity)/2.);
                            }
                        }
                    }
                }
                Primitive::PaintedPath { commands, paint } => {
                    paint_serial += 1;
                    paint::svg_painted_path(&mut out, paint_serial, commands, paint);
                }
                Primitive::Path { commands, fill, stroke } => {
                    let data = paint::path_data(commands);
                    let fill = fill.map(color).unwrap_or_else(|| "none".into());
                    let (stroke_color, stroke_width, opacity) = stroke.as_ref().map(|s| (color(s.color),s.width,s.opacity)).unwrap_or(("none".into(),0.,1.));
                    let _ = writeln!(out, "<path d=\"{data}\" fill=\"{fill}\" stroke=\"{stroke_color}\" stroke-width=\"{stroke_width}\" stroke-opacity=\"{opacity}\" stroke-linecap=\"round\" stroke-linejoin=\"round\"/>");
                }
            }
        }
        out.push_str("</g>\n");
    }
    out.push_str("</svg>\n"); out
}
