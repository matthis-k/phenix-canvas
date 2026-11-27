//! One source of truth for light interaction tests and illustrated tutorials.
//! Each step executes the public Editor API. The review renderer only
//! composes real scenes/overlays and annotates the actual input samples.
use canvas_core::{Document, Editor, GesturePreview, Point, PointerSample, Primitive, Result, Scene, Transform, Viewport};
use serde_json::{json, Value};
use std::fmt::Write;

const W: u32 = 520;
const H: u32 = 490;

pub struct Scenario {
    pub id: &'static str,
    pub title: &'static str,
    pub goal: &'static str,
    steps: Vec<Step>,
}
struct Step {
    instruction: &'static str,
    tool: &'static str,
    action: Action,
    changed: bool,
    count: usize,
    checks: Vec<Check>,
}
enum Action {
    Settings(Value),
    Command(Value),
    Gesture { samples: Vec<PointerSample>, checkpoints: Vec<Checkpoint> },
    Confirm,
    Cancel,
}
struct Checkpoint {
    count: usize,
    description: &'static str,
    label: Option<&'static str>,
}
enum Check {
    Payload(usize, &'static str, Value),
    Number(usize, &'static str, f64),
    WorldPoint(usize, Point, Point),
    Pending(bool),
    ConfirmAvailable,
    AttachedShift(usize, f64),
    LastPressure(usize, f64),
    LastPoint(usize, Point),
}
fn point(x:f64,y:f64)->Point { Point::new(x,y) }
fn samples(points:&[(f64,f64)])->Vec<PointerSample> {
    points.iter().enumerate().map(|(i,&(x,y))|{
        let mut s=PointerSample::new(point(x,y),0.5);
        s.time_ms=Some(i as f64*16.);s
    }).collect()
}
fn drag(tool:&'static str, instruction:&'static str,a:(f64,f64),b:(f64,f64),changed:bool,count:usize)->Step{
    gesture(tool,instruction,samples(&[a,b]),changed,count)
}
fn gesture(tool:&'static str,instruction:&'static str,samples:Vec<PointerSample>,changed:bool,count:usize)->Step{
    let n=samples.len();
    Step{instruction,tool,action:Action::Gesture{samples,checkpoints:vec![Checkpoint{count:n,description:"Before release",label:None}]},changed,count,checks:vec![]}
}
fn settings(tool:&'static str,instruction:&'static str,value:Value,count:usize)->Step{
    Step{instruction,tool,action:Action::Settings(value),changed:false,count,checks:vec![]}
}
fn command(tool:&'static str,instruction:&'static str,value:Value,changed:bool,count:usize)->Step{
    Step{instruction,tool,action:Action::Command(value),changed,count,checks:vec![]}
}
impl Step{
    fn check(mut self,c:Check)->Self{self.checks.push(c);self}
    fn label(mut self,label:&'static str)->Self{
        if let Action::Gesture{checkpoints,..}=&mut self.action{checkpoints.last_mut().unwrap().label=Some(label);}
        self
    }
}
fn near(a:f64,b:f64){assert!((a-b).abs()<1e-6,"expected {b}, got {a}");}
fn near_point(a:Point,b:Point){near(a.x,b.x);near(a.y,b.y);}
impl Check{
    fn verify(&self,e:&Editor,before:&Document,tool:&str)->Result<()>{
        let objects=e.document().objects();
        match self{
            Self::Payload(i,path,value)=>assert_eq!(objects[*i].payload.pointer(path),Some(value),"{tool}: {path}"),
            Self::Number(i,path,value)=>near(objects[*i].payload.pointer(path).and_then(Value::as_f64).expect("numeric payload"),*value),
            Self::WorldPoint(i,local,world)=>near_point(objects[*i].transform.apply(*local),*world),
            Self::Pending(value)=>assert_eq!(e.interaction_status(tool)?.is_some_and(|s|s.pending),*value),
            Self::ConfirmAvailable=>assert!(e.interaction_status(tool)?.is_some_and(|s|s.confirm.is_some())),
            Self::AttachedShift(i,dx)=>{
                let old=&before.objects()[*i];let new=&objects[*i];
                assert!(new.attachment.is_some());assert_eq!(new.attachment,old.attachment);
                assert_eq!(new.payload,old.payload);
                assert_eq!(&new.transform.0[..4],&old.transform.0[..4]);
                near(new.transform.0[4]-old.transform.0[4],*dx);
                near(new.transform.0[5]-old.transform.0[5],0.);
            }
            Self::LastPressure(i,p)=>near(objects[*i].payload["samples"].as_array().unwrap().last().unwrap()["pressure"].as_f64().unwrap(),*p),
            Self::LastPoint(i,p)=>{
                let v=&objects[*i].payload["samples"].as_array().unwrap().last().unwrap()["position"];
                near_point(point(v["x"].as_f64().unwrap(),v["y"].as_f64().unwrap()),*p);
            }
        }Ok(())
    }
}

/// Each tutorial step and its expectation live together. Existing focused
/// unit tests still cover edge cases independently of these walkthroughs.
pub fn scenarios()->Vec<Scenario>{
    use Check::*;
    let ellipse="phenix.geometry.ellipse-tool";
    let rectangle="phenix.geometry.rectangle-tool";
    let cubic="phenix.paths.cubic-tool";
    let circle="phenix.geometry.construct.circle";
    let table="phenix.table.create";
    let pen=canvas_ink::TOOL;
    let cal="phenix.geometry.calibrate";
    let frame="phenix.geometry.measurement-frame-tool";
    let mut arc=vec![];
    for (i,a) in (0..=90).step_by(5).chain((45..=85).rev().step_by(5)).enumerate(){
        let angle=(a as f64).to_radians();
        let pressure=if i<=18{0.2+0.4*a as f64/90.}else{1.};
        let mut s=PointerSample::new(point(240.+90.*angle.cos(),210.+90.*angle.sin()),pressure);
        s.time_ms=Some(i as f64*16.);arc.push(s);
    }
    // Explicit angle sequence: 0..90, then 85..45, all one gesture.
    let mut trace=gesture(pen,"Follow the circle, then retrace to shorten the arc.",arc,true,2)
        .check(LastPressure(1,0.4)).check(LastPoint(1,point(240.+90./2f64.sqrt(),210.+90./2f64.sqrt())));
    if let Action::Gesture{samples,checkpoints}=&mut trace.action{
        *checkpoints=vec![
            Checkpoint{count:19,description:"Trace forward to 90°",label:Some("90.00°")},
            Checkpoint{count:samples.len(),description:"Same stroke: retrace to 45°",label:Some("45.00°")},
        ];
    }
    vec![
        Scenario{id:"ellipse-aligned",title:"Ellipse · axis aligned",goal:"Draw one diagonal of the enclosing rectangle.",steps:vec![
            drag(ellipse,"Drag between opposite corners of the bounds.",(100.,125.),(400.,325.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",100.))
                .check(WorldPoint(0,point(0.,0.),point(250.,225.))),
        ]},
        Scenario{id:"ellipse-rotated-radius",title:"Ellipse · free orientation (radius)",goal:"Set the first radius and orientation, then the perpendicular radius.",steps:vec![
            settings(ellipse,"Enable Free orientation; keep First axis uses diameter off.",json!({"free_orientation":true,"diameter":false}),0),
            drag(ellipse,"Stroke 1: center to first radius.",(220.,220.),(310.,340.),false,0).check(Pending(true)),
            drag(ellipse,"Stroke 2: choose perpendicular radius.",(156.,268.),(156.,268.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",80.))
                .check(WorldPoint(0,point(150.,0.),point(310.,340.))).check(Pending(false)),
        ]},
        Scenario{id:"ellipse-rotated-diameter",title:"Ellipse · free orientation (diameter)",goal:"Choose both ends of the first diameter before setting the second radius.",steps:vec![
            settings(ellipse,"Enable Free orientation and First axis uses diameter.",json!({"free_orientation":true,"diameter":true}),0),
            drag(ellipse,"Stroke 1: drag across the complete first diameter.",(130.,130.),(310.,370.),false,0).check(Pending(true)),
            drag(ellipse,"Stroke 2: tap the perpendicular radius.",(156.,298.),(156.,298.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",80.))
                .check(WorldPoint(0,point(0.,0.),point(220.,250.))),
        ]},
        Scenario{id:"rectangle-quick",title:"Rectangle · quick drawing",goal:"Create an axis-aligned rectangle in a single gesture.",steps:vec![
            drag(rectangle,"Drag the bounding diagonal.",(105.,120.),(395.,345.),true,1)
                .check(Payload(0,"/start",json!({"x":105.,"y":120.})))
                .check(Payload(0,"/end",json!({"x":395.,"y":345.}))),
        ]},
        Scenario{id:"rectangle-boundaries",title:"Rectangle · four boundaries",goal:"Start with rough bounds; align one edge without changing the others.",steps:vec![
            settings(rectangle,"Enable Adjust four boundaries.",json!({"boundaries":true}),0),
            drag(rectangle,"Stroke 1: draw rough bounds.",(120.,130.),(370.,330.),false,0).check(ConfirmAvailable),
            drag(rectangle,"Stroke 2: move the left line horizontally.",(120.,230.),(80.,250.),false,0).check(ConfirmAvailable),
            drag(rectangle,"Stroke 3: move the top line vertically.",(225.,130.),(240.,95.),false,0).check(ConfirmAvailable),
            Step{instruction:"Tap the confirmation checkmark to commit the rectangle.",tool:rectangle,action:Action::Confirm,changed:true,count:1,checks:vec![
                Payload(0,"/start",json!({"x":80.,"y":95.})),Payload(0,"/end",json!({"x":370.,"y":330.})),Pending(false)]},
        ]},
        Scenario{id:"rectangle-cancel",title:"Rectangle · cancel a draft",goal:"An unconfirmed construction must not become a document object.",steps:vec![
            settings(rectangle,"Enable Adjust four boundaries.",json!({"boundaries":true}),0),
            drag(rectangle,"Draw rough bounds.",(120.,130.),(370.,330.),false,0).check(ConfirmAvailable),
            Step{instruction:"Tap Cancel instead of Confirm.",tool:rectangle,action:Action::Cancel,changed:false,count:0,checks:vec![Pending(false)]},
        ]},
        Scenario{id:"bezier",title:"Bézier · two tangents",goal:"Draw two anchor-to-handle gestures; the second points inward toward the curve.",steps:vec![
            drag(cubic,"Stroke 1: drag the start anchor toward its tangent.",(85.,290.),(175.,95.),false,0).check(Pending(true)),
            drag(cubic,"Stroke 2: drag the end anchor toward its tangent.",(430.,290.),(345.,115.),true,1)
                .check(Payload(0,"/points",json!([{"x":85.,"y":290.},{"x":175.,"y":95.},{"x":345.,"y":115.},{"x":430.,"y":290.}])))
                .check(Pending(false)),
        ]},
        Scenario{id:"table-resize",title:"Table · create, write and resize",goal:"Change a column width while attached ink moves with its cell.",steps:vec![
            settings(table,"Set Rows and Columns to 2.",json!({"rows":2.,"columns":2.}),0),
            drag(table,"Stroke 1: drag the table bounds.",(100.,100.),(300.,300.),true,1).check(Number(0,"/columns/0/size",100.)),
            drag(pen,"Stroke 2: write inside the top-right cell.",(225.,125.),(250.,145.),true,2),
            drag(table,"Stroke 3: return to Table and drag the first divider right.",(200.,150.),(240.,150.),true,2)
                .check(Number(0,"/columns/0/size",140.)).check(AttachedShift(1,40.)),
        ]},
        Scenario{id:"guide-retrace",title:"Construction circle · reversible tracing",goal:"The preview shrinks on retrace and retains original pressure.",steps:vec![
            drag(circle,"Stroke 1: drag from center to radius to create the guide.",(240.,210.),(330.,210.),true,1).label("R 90.00 u"),
            settings(pen,"Enable Follow construction guides and Retrace to shorten guided strokes.",json!({"follow_guides":true,"reversible_guides":true}),1),
            trace,
        ]},
        Scenario{id:"calibration",title:"Calibration · independent frame scale",goal:"A known distance calibrates the frame rather than the entire notebook.",steps:vec![
            command(cal,"In Calibration settings, choose centimeters.",json!({"unit":"cm"}),true,0),
            command(cal,"Set document scale to 5 canvas units per cm.",json!({"scale":"5"}),true,0),
            drag(frame,"Draw a measurement frame.",(100.,100.),(400.,400.),true,1),
            drag(cal,"Drag a 100-unit known reference inside the frame.",(150.,150.),(250.,150.),false,1),
            command(cal,"Open Calibration settings and enter known length 5 cm.",json!({"calibrate_reference":true,"known":"5"}),true,1)
                .check(Number(0,"/units_per_mm",2.)),
            drag(circle,"Draw a 40-unit radius inside the frame; read 2 cm.",(220.,250.),(260.,250.),true,2).label("R 2.00 cm"),
        ]},
    ]
}

#[derive(Debug,PartialEq)]
pub struct Frame{
    pub step:usize,
    pub instruction:String,
    pub phase:String,
    pub tool:String,
    pub hint:String,
    pub objects:usize,
    pub body:String,
}
pub struct Walkthrough{
    pub id:&'static str,
    pub title:&'static str,
    pub goal:&'static str,
    pub frames:Vec<Frame>,
    pub document:Document,
}
fn same_preview(a:&GesturePreview,b:&GesturePreview){
    assert_eq!(a.view,b.view);assert_eq!(a.paths,b.paths);
    assert_eq!(a.groups,b.groups);assert_eq!(a.hidden_objects,b.hidden_objects);
    assert_eq!(a.object_transforms,b.object_transforms);assert_eq!(a.replace_overlay,b.replace_overlay);
}
/// The exact same execution is used by the test and tutorial generator.
pub fn execute(s:&Scenario)->Result<Walkthrough>{
    let mut e=Editor::new(Document::default(),canvas_standard::contributions()?)?;
    let mut frames=vec![];
    for (i,step) in s.steps.iter().enumerate(){
        let before=e.document().clone();let selection=e.selection().clone();let view=e.view();
        let tool=step.tool;
        let changed=match &step.action{
            Action::Settings(value)=>{
                let changed=e.apply(tool,0,json!({"settings":value}))?;
                let panel=e.parameter_panel(tool)?.expect("settings panel");
                for (k,v) in value.as_object().expect("settings object"){
                    assert_eq!(&panel.values[k],v,"{}: settings {k}",s.id);
                }changed
            }
            Action::Command(value)=>e.apply(tool,0,value.clone())?,
            Action::Confirm|Action::Cancel=>{
                let status=e.interaction_status(tool)?.expect("interaction status");
                let input=if matches!(&step.action,Action::Confirm){status.confirm}else{status.cancel}.expect("available draft action");
                e.apply(tool,0,input)?
            }
            Action::Gesture{samples,checkpoints}=>{
                let mut history=None;
                let mut last=0;
                for cp in checkpoints{
                    assert!(cp.count>last&&cp.count<=samples.len());last=cp.count;
                    let input=&samples[..cp.count];
                    let preview=e.preview_incremental(tool,input,history.as_ref())?;
                    same_preview(&preview,&e.preview(tool,input)?);
                    assert_eq!(*e.document(),before,"preview mutated document");
                    assert_eq!(e.selection(),&selection,"preview mutated selection");
                    assert_eq!(e.view(),view,"preview mutated viewport");
                    if let Some(expected)=cp.label{
                        assert!(preview.paths.iter().any(|p|matches!(p,Primitive::OverlayLabel{text,..} if text==expected)),"{}: missing preview label {expected}",s.id);
                    }
                    frames.push(capture(&e,step,i+1,cp.description,Some(&preview),input)?);
                    history=Some(preview.history(input.len()));
                }
                assert_eq!(last,samples.len());
                e.apply_gesture_incremental(tool,0,samples,history.as_ref())?
            }
        };
        assert_eq!(changed,step.changed,"{} step {} changed",s.id,i+1);
        assert_eq!(e.document().objects().len(),step.count,"{} step {} object count",s.id,i+1);
        if !changed{assert_eq!(*e.document(),before,"draft/settings must not mutate document");}
        for check in &step.checks{check.verify(&e,&before,tool)?;}
        let phase=if matches!(&step.action,Action::Gesture{..}){"After release"}else{"After action"};
        frames.push(capture(&e,step,i+1,phase,None,&[])?);
    }
    Ok(Walkthrough{id:s.id,title:s.title,goal:s.goal,frames,document:e.document().clone()})
}
fn escape(s:&str)->String{s.replace('&',"&amp;").replace('<',"&lt;").replace('>',"&gt;").replace('"',"&quot;")}
fn viewport(v:Viewport)->Transform{Transform([v.scale,0.,0.,v.scale,v.offset.x,v.offset.y])}
/// Render production primitives using the existing SVG adapter. OverlayLabel
/// is intentionally omitted by document export, so the review adapter restores
/// that transient primitive at its actual position, without new shape logic.
fn append_group(out:&mut String,t:Transform,paths:Vec<Primitive>){
    let mut run=vec![];
    let flush=|out:&mut String,run:&mut Vec<Primitive>|{
        if run.is_empty(){return;}
        let svg=canvas_core::svg(&Scene{groups:vec![(t,std::mem::take(run),None)],unavailable:vec![]},W,H);
        out.push_str(&svg[svg.find('>').unwrap()+1..svg.rfind("</svg>").unwrap()]);
    };
    for p in paths{
        if let Primitive::OverlayLabel{position,text,size,color}=p{
            flush(out,&mut run);
            let [a,b,c,d,x,y]=t.0;
            // Approximate Android text paint with a white background, at the
            // supplied anchor and font size. No measurement is recomputed.
            let width=(text.chars().count() as f64*0.62+0.5)*size;
            let _=write!(out,"<g transform=\"matrix({a} {b} {c} {d} {x} {y})\"><rect x=\"{}\" y=\"{}\" width=\"{width}\" height=\"{}\" rx=\"2\" fill=\"white\" fill-opacity=\".94\"/><text x=\"{}\" y=\"{}\" text-anchor=\"middle\" font-family=\"sans-serif\" font-size=\"{size}\" fill=\"#{:02x}{:02x}{:02x}\">{}</text></g>",position.x-width/2.,position.y-size*0.68,size*1.36,position.x,position.y+size*0.34,color.0,color.1,color.2,escape(&text));
        }else{run.push(p);}
    }
    flush(out,&mut run);
}
fn capture(e:&Editor,step:&Step,index:usize,phase:&str,preview:Option<&GesturePreview>,input:&[PointerSample])->Result<Frame>{
    let mut out=String::new();
    let v=viewport(preview.map_or(e.view(),|p|p.view));
    let scene=e.render()?;
    assert!(scene.unavailable.is_empty());
    for (mut transform,paths,id) in scene.groups{
        if let (Some(p),Some(id))=(preview,id){
            if p.hidden_objects.contains(&id){continue;}
            if let Some(t)=p.object_transforms.get(&id){transform=*t;}
        }
        append_group(&mut out,transform.then(v),paths);
    }
    if !preview.is_some_and(|p|p.replace_overlay){
        append_group(&mut out,v,e.overlay(step.tool)?);
    }
    if let Some(p)=preview{
        for (t,paths) in &p.groups{append_group(&mut out,t.then(v),paths.clone());}
        append_group(&mut out,v,p.paths.clone());
    }
    // Review-only input layer in screen coordinates, never stored or passed
    // through the production renderer. Start circle + arrow at the last motion.
    if let (Some(first),Some(last))=(input.first(),input.last()){
        let first=first.position;let last=last.position;
        let coords=input.iter().map(|s|format!("{},{}",s.position.x,s.position.y)).collect::<Vec<_>>().join(" ");
        let _=write!(out,"<polyline points=\"{coords}\" fill=\"none\" stroke=\"#b32975\" stroke-width=\"2\" stroke-dasharray=\"6 4\" opacity=\".9\" stroke-linejoin=\"round\"/><circle cx=\"{}\" cy=\"{}\" r=\"5\" fill=\"white\" stroke=\"#b32975\" stroke-width=\"2\"/>",first.x,first.y);
        if let Some(prev)=input.iter().rev().skip(1).map(|s|s.position).find(|p|*p!=last){
            let d=point(last.x-prev.x,last.y-prev.y);let n=d.x.hypot(d.y);
            let x=d.x/n;let y=d.y/n;
            let _=write!(out,"<path d=\"M {} {} L {} {} L {} {}\" fill=\"none\" stroke=\"#b32975\" stroke-width=\"2.5\" stroke-linecap=\"round\"/>",last.x-10.*x-5.*y,last.y-10.*y+5.*x,last.x,last.y,last.x-10.*x+5.*y,last.y-10.*y-5.*x);
        }else{
            let _=write!(out,"<circle cx=\"{}\" cy=\"{}\" r=\"10\" fill=\"none\" stroke=\"#b32975\" stroke-width=\"1.5\"/>",last.x,last.y);
        }
        let _=write!(out,"<text x=\"{}\" y=\"{}\" font-family=\"sans-serif\" font-size=\"13\" font-weight=\"bold\" fill=\"#b32975\">Step {index}</text>",(first.x+10.).min(W as f64-55.),(first.y-11.).max(16.));
    }
    let hint=e.interaction_status(step.tool)?.map_or(String::new(),|s|s.hint);
    Ok(Frame{step:index,instruction:step.instruction.into(),phase:phase.into(),tool:step.tool.into(),hint,objects:e.document().objects().len(),body:out})
}
fn lines(s:&str,max:usize)->Vec<String>{
    let mut rows=vec![];let mut line=String::new();
    for word in s.split_whitespace(){
        if !line.is_empty()&&line.chars().count()+word.chars().count()+1>max{rows.push(std::mem::take(&mut line));}
        if !line.is_empty(){line.push(' ');}line.push_str(word);
    }
    if !line.is_empty(){rows.push(line);}rows
}
fn text_lines(out:&mut String,s:&str,x:u32,y:u32,size:u32,color:&str,max:usize){
    for (i,line) in lines(s,max).iter().enumerate(){
        let _=write!(out,"<text x=\"{x}\" y=\"{}\" font-size=\"{size}\" fill=\"{color}\">{}</text>",y+i as u32*(size+3),escape(line));
    }
}
/// Pair the preview and release frames. All captions originate from steps or
/// actual InteractionStatus, not a parallel hand-authored tutorial.
pub fn page(w:&Walkthrough)->String{
    let margin=18;let gap=14;let panel_w=W+16;let panel_h=H+118;
    let width=margin*2+panel_w*2+gap;
    let height=100+panel_h*(w.frames.len().div_ceil(2) as u32)+gap*(w.frames.len().div_ceil(2) as u32)+margin;
    let mut out=format!("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"{width}\" height=\"{height}\" viewBox=\"0 0 {width} {height}\" font-family=\"sans-serif\"><rect width=\"100%\" height=\"100%\" fill=\"#f2f4f6\"/><text x=\"18\" y=\"32\" font-size=\"25\" font-weight=\"bold\" fill=\"#182632\">{}</text>",escape(w.title));
    text_lines(&mut out,w.goal,18,57,15,"#40505c",115);
    text_lines(&mut out,"Magenta dashed line = simulated pointer input · Blue/green = tool-generated guides · white canvas = actual scene",18,81,13,"#7a3560",140);
    for(i,f)in w.frames.iter().enumerate(){
        let x=margin+(i%2) as u32*(panel_w+gap);let y=100+(i/2) as u32*(panel_h+gap);
        let _=write!(out,"<g transform=\"translate({x} {y})\"><rect width=\"{panel_w}\" height=\"{panel_h}\" rx=\"8\" fill=\"white\" stroke=\"#d6dfe4\"/><text x=\"12\" y=\"23\" font-size=\"16\" font-weight=\"bold\" fill=\"#182632\">{}. {} · {} object(s)</text>",f.step,escape(&f.phase),f.objects);
        text_lines(&mut out,&f.instruction,12,45,14,"#334551",64);
        let _=write!(out,"<svg x=\"8\" y=\"76\" width=\"{W}\" height=\"{H}\" viewBox=\"0 0 {W} {H}\"><rect width=\"100%\" height=\"100%\" fill=\"white\"/>{}</svg>",f.body);
        text_lines(&mut out,&format!("Tool hint: {}",if f.hint.is_empty(){"—"}else{&f.hint}),12,H+91,12,"#61717c",83);
        out.push_str("</g>");
    }
    out.push_str("</svg>");out
}
