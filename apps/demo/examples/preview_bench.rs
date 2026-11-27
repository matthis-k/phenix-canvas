//! Compare cold complete rendering against a retained gesture cache.
//! CPU-side only; Android JNI transport, UI decode and rasterization excluded.
use canvas_core::{Document,Editor,Point,PointerSample,Primitive,PreviewHistory};
use std::time::{Duration,Instant};
fn percentile(values:&mut [Duration],p:usize)->f64{
    values.sort_unstable();values[(values.len()-1)*p/100].as_secs_f64()*1000.
}
fn count(p:&[Primitive])->usize{p.iter().map(|p|match p{
    Primitive::Path{commands,..}=>commands.len(),
    Primitive::Ribbon{sections,..}=>sections.len(),Primitive::Points{positions,..}=>positions.len(),_=>1
}).sum()}
fn main(){
    println!("tool,samples,cold_p50_ms,cold_p95_ms,retained_p50_ms,retained_p95_ms,geometry_items,commit_ms,first_render_ms");
    for (label,tool,guided) in [("pen",canvas_ink::TOOL,false),("graphite",canvas_ink::PENCIL,false),("grease",canvas_ink::GREASE_PENCIL,false),("watercolor",canvas_ink::WATERCOLOR_PENCIL,false),("guided-ellipse",canvas_ink::TOOL,true)]{
        for n in [128,512,2048]{
            let mut e=Editor::new(Document::default(),canvas_standard::contributions().unwrap()).unwrap();
            if guided{
                let guide=[PointerSample::new(Point::new(115.,155.),0.5),PointerSample::new(Point::new(285.,245.),0.5)];
                e.apply_gesture("phenix.geometry.construct.ellipse",0,&guide).unwrap();
                e.apply(tool,0,serde_json::json!({"settings":{"follow_guides":true}})).unwrap();
            }
            let samples:Vec<_>=(0..n).map(|i|{
                let t=i as f64*0.065;
                let mut s=PointerSample::new(if guided{Point::new(200.+85.*t.cos(),200.+45.*t.sin())}else{Point::new(200.+85.*t.cos()+t*1.5,200.+85.*t.sin())},0.5+0.45*(t*0.73).sin());
                s.time_ms=Some(i as f64*8.);s
            }).collect();
            
            let mut cold=vec![];let mut retained=vec![];let mut items=0;
            // Warm up both paths and then compare the same 32 appends.
            let warm=e.preview_incremental(tool,&samples[..n-32],None).unwrap();
            let mut history:Option<PreviewHistory>=Some(warm.history(n-32));
            for len in n-31..=n{
                let now=Instant::now();let a=e.preview(tool,&samples[..len]).unwrap();cold.push(now.elapsed());
                let now=Instant::now();let b=e.preview_incremental(tool,&samples[..len],history.as_ref()).unwrap();retained.push(now.elapsed());
                assert_eq!(a.paths,b.paths,"{tool} {len}");
                items=count(&b.paths);history=Some(b.history(len));
            }
            let now=Instant::now();e.apply_gesture_incremental(tool,0,&samples,history.as_ref()).unwrap();let commit=now.elapsed().as_secs_f64()*1000.;
            let now=Instant::now();let _=e.render().unwrap();let first_render=now.elapsed().as_secs_f64()*1000.;
            println!("{label},{n},{:.3},{:.3},{:.3},{:.3},{items},{commit:.3},{first_render:.3}",percentile(&mut cold,50),percentile(&mut cold,95),percentile(&mut retained,50),percentile(&mut retained,95));
        }
    }
}
