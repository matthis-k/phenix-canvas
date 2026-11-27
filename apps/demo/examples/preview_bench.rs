//! Compare cold complete rendering against a retained gesture cache.
//! CPU-side only; Android JNI transport, UI decode and rasterization excluded.
use canvas_core::{Document,Editor,Point,PointerSample,Primitive,PreviewHistory};
use std::time::{Duration,Instant};
fn percentile(values:&mut [Duration],p:usize)->f64{
    values.sort_unstable();values[(values.len()-1)*p/100].as_secs_f64()*1000.
}
fn count(p:&[Primitive])->usize{p.iter().map(|p|match p{
    Primitive::Path{commands,..}=>commands.len(),
    Primitive::Ribbon{sections,..}=>sections.len(),_=>1
}).sum()}
fn main(){
    println!("tool,samples,cold_p50_ms,cold_p95_ms,retained_p50_ms,retained_p95_ms,geometry_items");
    for tool in [canvas_ink::TOOL,canvas_ink::PENCIL,canvas_ink::GREASE_PENCIL,canvas_ink::WATERCOLOR_PENCIL]{
        for n in [128,512,2048]{
            let e=Editor::new(Document::default(),canvas_standard::contributions().unwrap()).unwrap();
            let samples:Vec<_>=(0..n).map(|i|{
                let t=i as f64*0.065;
                let mut s=PointerSample::new(Point::new(200.+85.*t.cos()+t*1.5,200.+85.*t.sin()),0.5+0.45*(t*0.73).sin());
                s.time_ms=Some(i as f64*8.);s
            }).collect();
            let mut history:Option<PreviewHistory>=None;
            let mut cold=vec![];let mut retained=vec![];let mut items=0;
            // Warm up both paths and then compare the same 32 appends.
            let warm=e.preview_incremental(tool,&samples[..n-32],None).unwrap();
            history=Some(warm.history(n-32));
            for len in n-31..=n{
                let now=Instant::now();let a=e.preview(tool,&samples[..len]).unwrap();cold.push(now.elapsed());
                let now=Instant::now();let b=e.preview_incremental(tool,&samples[..len],history.as_ref()).unwrap();retained.push(now.elapsed());
                assert_eq!(a.paths,b.paths,"{tool} {len}");
                items=count(&b.paths);history=Some(b.history(len));
            }
            println!("{tool},{n},{:.3},{:.3},{:.3},{:.3},{items}",percentile(&mut cold,50),percentile(&mut cold,95),percentile(&mut retained,50),percentile(&mut retained,95));
        }
    }
}
