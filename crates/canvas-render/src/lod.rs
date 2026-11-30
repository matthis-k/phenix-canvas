//! Shared interactive raster resolution policy. The final view always
//! renders at exact scale; only transient navigation may approximate.
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct Resolution{pub scale:f64,pub exact:bool}
/// Quarter-octave buckets bound resolution mismatch to about 9%.
/// A plugin supplies no quality flags for ordinary bounded primitives.
/// Backends use exact scale when approximation is unavailable or unsafe.
pub fn resolution(requested:f64,interactive:bool)->Resolution{
    let exact=Resolution{scale:requested,exact:true};
    if !interactive||!requested.is_finite()||requested<=0.{return exact;}
    let level=(requested.log2()*4.).round();
    let scale=2f64.powf(level/4.);
    if !scale.is_finite()||scale<=0.{return exact;}
    Resolution{scale,exact:scale==requested}
}
// A bounded offscreen surface represents an explicit document rectangle.
// Native adapters own the texture and content identity; this module owns
// only spatial and resolution policy, independently of brush or backend.
use crate::damage::Rect;
pub fn surface_region(view:Rect,overscan:f64)->Option<Rect>{
    if !view.valid()||!overscan.is_finite()||!(0. ..=0.5).contains(&overscan){return None;}
    let w=view.right-view.left;let h=view.bottom-view.top;
    if w<=0.||h<=0.||!w.is_finite()||!h.is_finite(){return None;}
    let r=Rect{left:view.left-w*overscan,top:view.top-h*overscan,
        right:view.right+w*overscan,bottom:view.bottom+h*overscan};
    r.valid().then_some(r)
}
/// Reuse only a surface covering the entire requested region, with
/// sufficient physical texel density in both axes. The caller must also
/// prove identical content and compositing order before using this result.
pub fn surface_reusable(cached:Rect,view:Rect,texels:[u32;2],pixels:[u32;2],min_density:f64)->bool{
    if !cached.valid()||!view.valid()||!min_density.is_finite()||min_density<=0.||
        texels.contains(&0)||pixels.contains(&0)||
        cached.left>view.left||cached.top>view.top||cached.right<view.right||cached.bottom<view.bottom{return false;}
    let cw=cached.right-cached.left;let ch=cached.bottom-cached.top;
    let vw=view.right-view.left;let vh=view.bottom-view.top;
    if [cw,ch,vw,vh].iter().any(|v|!v.is_finite()||*v<=0.){return false;}
    let x=vw/cw*f64::from(texels[0])/f64::from(pixels[0]);
    let y=vh/ch*f64::from(texels[1])/f64::from(pixels[1]);
    x>=min_density&&y>=min_density
}
#[cfg(test)]
mod tests{
    use super::*;
    #[test]fn surface_reuse_requires_coverage_and_resolution(){
        let view=Rect{left:-320.,top:-150.,right:320.,bottom:330.};
        let region=surface_region(view,0.0625).unwrap();
        assert!(surface_reusable(region,view,[1280,960],[640,480],1.));
        let zoom=Rect{left:-160.,top:-75.,right:160.,bottom:165.};
        assert!(!surface_reusable(region,zoom,[1280,960],[640,480],1.));
        let pan=Rect{left:-280.,right:360.,..view};
        assert!(surface_reusable(region,pan,[1280,960],[640,480],1.));
        assert!(!surface_reusable(region,Rect{right:361.,..pan},[1280,960],[640,480],1.));
        assert!(!surface_reusable(region,view,[1280,0],[640,480],1.));
        assert!(!surface_reusable(region,view,[1280,960],[640,480],f64::NAN));
        assert!(surface_region(Rect::default(),0.0625).is_none());
        assert!(surface_region(view,-0.01).is_none());
    }
    #[test]fn bounded_error_and_exact_settle(){
        for i in -2000..=2000{
            let s=2f64.powf(i as f64/200.);
            let p=resolution(s,true);
            assert!((p.scale/s).log2().abs()<=0.1250000001);
            assert_eq!(resolution(s,false),Resolution{scale:s,exact:true});
        }
        assert_eq!(resolution(1.01,true).scale,resolution(1.06,true).scale);
        assert_eq!(resolution(1.,true),Resolution{scale:1.,exact:true});
        assert!(resolution(f64::NAN,true).scale.is_nan());
    }
}
