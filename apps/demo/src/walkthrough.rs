//! One source of truth for light interaction tests and illustrated tutorials.
//! Each step executes the public Editor API. The review renderer only
//! composes real scenes/overlays and annotates the actual input samples.
use canvas_core::{Contributions, Document, Editor, GesturePreview, Point, PointerSample, Primitive, Result, Scene, Transform, Viewport};
use serde_json::{json, Value};
use std::fmt::Write;

const W: u32 = 520;
const H: u32 = 490;

#[derive(Clone)]
pub struct Scenario {
    pub id: &'static str,
    pub title: &'static str,
    pub goal: &'static str,
    pub primary_tool: &'static str,
    pub mode: &'static str,
    pub steps: Vec<Step>,
}
#[derive(Clone)]
pub struct Step {
    pub instruction: &'static str,
    pub tool: &'static str,
    pub action: Action,
    pub changed: bool,
    pub count: usize,
    pub checks: Vec<Check>,
}
#[derive(Clone)]
pub enum Action {
    Settings(Value),
    Command(Value),
    /// Resolve the real context-menu label and use its opaque command.
    Context{at:Point,label:&'static str},
    /// Resolve a real contributed row, primary action or action label at runtime.
    Panel { row: Option<Value>, label: Option<&'static str>, text: Option<&'static str> },
    Gesture { samples: Vec<PointerSample>, checkpoints: Vec<Checkpoint> },
    Confirm,
    Cancel,
}
#[derive(Clone)]
pub struct Checkpoint {
    pub count: usize,
    pub description: &'static str,
    pub label: Option<&'static str>,
}
#[derive(Clone)]
pub enum Check {
    Payload(usize, &'static str, Value),
    Number(usize, &'static str, f64),
    WorldPoint(usize, Point, Point),
    Pending(bool),
    ConfirmAvailable,
    AttachedShift(usize, f64),
    LastPressure(usize, f64),
    LastPoint(usize, Point),
    Type(usize, &'static str),
    Selection(usize),
    ViewOffset(Point),
    Visible(usize),
    PreviewEqualsCommit(usize),
    Custom(fn(&Editor,&Document,&str)->Result<()>),
}
pub fn point(x:f64,y:f64)->Point { Point::new(x,y) }
pub fn samples(points:&[(f64,f64)])->Vec<PointerSample> {
    points.iter().enumerate().map(|(i,&(x,y))|{
        let mut s=PointerSample::new(point(x,y),0.5);
        s.time_ms=Some(i as f64*16.);s
    }).collect()
}
pub fn drag(tool:&'static str, instruction:&'static str,a:(f64,f64),b:(f64,f64),changed:bool,count:usize)->Step{
    gesture(tool,instruction,samples(&[a,b]),changed,count)
}
pub fn gesture(tool:&'static str,instruction:&'static str,samples:Vec<PointerSample>,changed:bool,count:usize)->Step{
    let n=samples.len();
    Step{instruction,tool,action:Action::Gesture{samples,checkpoints:vec![Checkpoint{count:n,description:"Before release",label:None}]},changed,count,checks:vec![]}
}
pub fn settings(tool:&'static str,instruction:&'static str,value:Value,count:usize)->Step{
    Step{instruction,tool,action:Action::Settings(value),changed:false,count,checks:vec![]}
}
pub fn command(tool:&'static str,instruction:&'static str,value:Value,changed:bool,count:usize)->Step{
    Step{instruction,tool,action:Action::Command(value),changed,count,checks:vec![]}
}
pub fn panel(tool:&'static str,instruction:&'static str,row:Option<Value>,label:Option<&'static str>,text:Option<&'static str>,changed:bool,count:usize)->Step{
    Step{instruction,tool,action:Action::Panel{row,label,text},changed,count,checks:vec![]}
}
impl Step{
    pub fn check(mut self,c:Check)->Self{self.checks.push(c);self}
    pub fn label(mut self,label:&'static str)->Self{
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
            Self::Type(i,t)=>assert_eq!(objects[*i].type_id,*t),
            Self::Selection(n)=>assert_eq!(e.selection().len(),*n),
            Self::ViewOffset(p)=>near_point(e.view().offset,*p),
            Self::Visible(n)=>assert_eq!(e.visible_objects().count(),*n),
            Self::PreviewEqualsCommit(_)=>{}, // checked against the last captured preview in execute
            Self::Custom(f)=>f(e,before,tool)?,
            Self::LastPoint(i,p)=>{
                let v=&objects[*i].payload["samples"].as_array().unwrap().last().unwrap()["position"];
                near_point(point(v["x"].as_f64().unwrap(),v["y"].as_f64().unwrap()),*p);
            }
        }Ok(())
    }
}

pub mod standard;
pub use standard::scenarios;

#[derive(Debug,PartialEq)]
pub struct Frame{
    pub step:usize,
    pub instruction:String,
    pub phase:String,
    pub tool:String,
    pub hint:String,
    pub objects:usize,
    pub observed:Value,
    pub body:String,
    pub gesture_overlay:String,
}
pub struct Walkthrough{
    pub id:&'static str,
    pub title:&'static str,
    pub goal:&'static str,
    pub primary_tool:&'static str,
    pub mode:&'static str,
    pub steps:Vec<Value>,
    pub frames:Vec<Frame>,
    pub document:Document,
}
fn same_preview(a:&GesturePreview,b:&GesturePreview){
    assert_eq!(a.view,b.view);assert_eq!(a.paths,b.paths);
    assert_eq!(a.groups,b.groups);assert_eq!(a.hidden_objects,b.hidden_objects);
    assert_eq!(a.object_transforms,b.object_transforms);assert_eq!(a.replace_overlay,b.replace_overlay);
}
/// The exact same execution is used by the test and tutorial generator.
pub fn execute(s:&Scenario)->Result<Walkthrough>{execute_with(s,canvas_standard::contributions()?)}
/// Run a scenario against any plugin composition, not only built-ins.
pub fn execute_with(s:&Scenario,contributions:Contributions)->Result<Walkthrough>{
    assert!(contributions.tool_ids().any(|id|id==s.primary_tool));
    let mut e=Editor::new(Document::default(),contributions)?;
    let mut frames=vec![];let mut steps=vec![];
    for (i,step) in s.steps.iter().enumerate(){
        let before=e.document().clone();let selection=e.selection().clone();let view=e.view();
        let tool=step.tool;
        let layer=e.active_layer();
        let before_observed=observe(&e,tool,None)?;
        let mut action=Value::Null;
        let mut last_preview=None;
        let changed=match &step.action{
            Action::Settings(value)=>{
                action=json!({"kind":"settings","input":value});
                let changed=e.apply(tool,layer,json!({"settings":value}))?;
                let panel=e.parameter_panel(tool)?.expect("settings panel");
                for (k,v) in value.as_object().expect("settings object"){
                    assert_eq!(&panel.values[k],v,"{}: settings {k}",s.id);
                }changed
            }
            Action::Context{at,label}=>{
                let menu=e.context_menu(tool,*at)?.ok_or("missing context menu")?;
                let choice=menu.choices.iter().find(|c|c.label==*label).ok_or("missing context action")?;
                action=json!({"kind":"context","at":at,"title":menu.title,"label":choice.label,"input":choice.input});
                e.apply(tool,layer,choice.input.clone())?
            },
            Action::Command(value)=>{action=json!({"kind":"command","input":value});e.apply(tool,layer,value.clone())?},
            Action::Panel{row,label,text}=>{
                let panel=e.row_panel(tool)?.ok_or("tool has no row panel")?;
                let selected=match row{Some(key) if key.get("label").is_some()=>Some(panel.rows.iter().find(|r|key["label"].as_str()==Some(r.label.as_str())).ok_or("row label not found")?),Some(key)=>Some(panel.rows.iter().find(|r|&r.key==key).ok_or("row not found")?),None=>None};
                let (mut input,prompt,actual_label)=if let Some(label)=label{
                    let actions=selected.map_or(panel.actions.as_slice(),|r|r.actions.as_slice());
                    let a=actions.iter().find(|a|a.label==*label).ok_or("panel action not found")?;
                    assert!(a.enabled,"disabled panel action");(a.input.clone(),a.text.as_ref(),a.label.clone())
                }else{let r=selected.ok_or("primary requires row")?;(r.primary.clone().ok_or("no row primary")?,None,r.label.clone())};
                match (prompt,text){(Some(p),Some(v))=>{input[&p.key]=json!(v);},(None,None)=>{},_=>return Err("panel text input mismatch".into())}
                action=json!({"kind":"panel","title":panel.title,"row":selected.map(|r|&r.key),"row_label":selected.map(|r|&r.label),"label":actual_label,"input":input});
                e.apply(tool,layer,input)?
            },
            Action::Confirm|Action::Cancel=>{
                let status=e.interaction_status(tool)?.expect("interaction status");
                let input=if matches!(&step.action,Action::Confirm){status.confirm}else{status.cancel}.expect("available draft action");
                action=json!({"kind":if matches!(&step.action,Action::Confirm){"confirm"}else{"cancel"},"input":input});
                e.apply(tool,layer,input)?
            }
            Action::Gesture{samples,checkpoints}=>{
                action=json!({"kind":"gesture","samples":samples,"checkpoints":checkpoints.iter().map(|c|json!({"count":c.count,"phase":c.description})).collect::<Vec<_>>()});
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
                    last_preview=Some(preview);
                }
                assert_eq!(last,samples.len());
                e.apply_gesture_incremental(tool,layer,samples,history.as_ref())?
            }
        };
        assert_eq!(changed,step.changed,"{} step {} changed",s.id,i+1);
        assert_eq!(e.document().objects().len(),step.count,"{} step {} object count",s.id,i+1);
        if !changed{assert_eq!(*e.document(),before,"draft/settings must not mutate document");}
        for check in &step.checks{
            if let Check::PreviewEqualsCommit(i)=check{
                let id=e.document().objects()[*i].id;
                let scene=e.render()?;let group=scene.groups.iter().find(|g|g.2==Some(id)).ok_or("missing committed group")?;
                assert_eq!(&last_preview.as_ref().ok_or("missing preview")?.paths,&group.1,"preview must match committed brush geometry");
            }else{check.verify(&e,&before,tool)?;}
        }
        let phase=if matches!(&step.action,Action::Gesture{..}){"After release"}else{"After action"};
        frames.push(capture(&e,step,i+1,phase,None,&[])?);
        steps.push(json!({"step":i+1,"instruction":step.instruction,"tool":tool,"action":action,"document_changed":changed,"before":before_observed,"after":observe(&e,tool,None)?}));
    }
    Ok(Walkthrough{id:s.id,title:s.title,goal:s.goal,primary_tool:s.primary_tool,mode:s.mode,steps,frames,document:e.document().clone()})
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
/// Observations are serialized from the engine. They are not design goals.
/// Complete panel descriptors preserve actual labels/actions for tool review.
fn observe(e:&Editor,tool:&str,preview:Option<&GesturePreview>)->Result<Value>{
    let registered=e.contributions().tools().find(|t|t.id()==tool).ok_or("unknown tool")?;
    let scene=e.document().objects();
    Ok(json!({
        "tool":tool,"tool_label":registered.label(),"viewport":preview.map_or(e.view(),|p|p.view),
        "status":e.interaction_status(tool)?,"parameters":e.parameter_panel(tool)?,"row_panel":e.row_panel(tool)?,
        "selection":e.selection(),"active_layer":e.active_layer(),"layers":e.document().layers(),
        "objects":scene.iter().map(|o|json!({"id":o.id,"type":o.type_id,"layer":o.layer,"transform":o.transform,"attachment":o.attachment})).collect::<Vec<_>>(),
        "preview":preview.map(|p|json!({"hidden_objects":p.hidden_objects,"object_transforms":p.object_transforms,"replace_overlay":p.replace_overlay,"groups":p.groups.len(),"primitives":p.paths.len(),"labels":p.paths.iter().filter_map(|p|if let Primitive::OverlayLabel{text,..}=p{Some(text)}else{None}).collect::<Vec<_>>() }))
    }))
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
    let body=std::mem::take(&mut out);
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
    Ok(Frame{step:index,instruction:step.instruction.into(),phase:phase.into(),tool:step.tool.into(),hint,objects:e.document().objects().len(),observed:observe(e,step.tool,preview)?,body,gesture_overlay:out})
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
    let margin=18;let gap=14;let panel_w=W+16;let panel_h=H+145;
    let width=margin*2+panel_w*2+gap;
    let height=100+panel_h*(w.frames.len().div_ceil(2) as u32)+gap*(w.frames.len().div_ceil(2) as u32)+margin;
    let mut out=format!("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"{width}\" height=\"{height}\" viewBox=\"0 0 {width} {height}\" font-family=\"sans-serif\"><rect width=\"100%\" height=\"100%\" fill=\"#f2f4f6\"/><text x=\"18\" y=\"32\" font-size=\"25\" font-weight=\"bold\" fill=\"#182632\">{}</text>",escape(w.title));
    text_lines(&mut out,w.goal,18,57,15,"#40505c",115);
    text_lines(&mut out,"Magenta dashed line = simulated pointer input · Everything else on canvas = actual editor output",18,81,13,"#7a3560",140);
    for(i,f)in w.frames.iter().enumerate(){
        let x=margin+(i%2) as u32*(panel_w+gap);let y=100+(i/2) as u32*(panel_h+gap);
        let _=write!(out,"<g transform=\"translate({x} {y})\"><rect width=\"{panel_w}\" height=\"{panel_h}\" rx=\"8\" fill=\"white\" stroke=\"#d6dfe4\"/><text x=\"12\" y=\"23\" font-size=\"16\" font-weight=\"bold\" fill=\"#182632\">{}. {} · {} object(s)</text>",f.step,escape(&f.phase),f.objects);
        text_lines(&mut out,&f.instruction,12,45,14,"#334551",64);
        let _=write!(out,"<text x=\"12\" y=\"76\" font-size=\"12\" fill=\"#61717c\">Tool: {}</text>",escape(f.observed["tool_label"].as_str().unwrap_or(&f.tool)));
        let _=write!(out,"<svg x=\"8\" y=\"88\" width=\"{W}\" height=\"{H}\" viewBox=\"0 0 {W} {H}\"><rect width=\"100%\" height=\"100%\" fill=\"white\"/>{}{}</svg>",f.body,f.gesture_overlay);
        let state=&f.observed["status"];
        let actions=["back","cancel","confirm"].into_iter().filter(|k|!state[*k].is_null()).collect::<Vec<_>>().join(", ");
        text_lines(&mut out,&format!("Tool hint: {}",if f.hint.is_empty(){"—"}else{&f.hint}),12,H+105,12,"#61717c",83);
        text_lines(&mut out,&format!("Available draft actions: {}",if actions.is_empty(){"—"}else{&actions}),12,H+133,12,"#61717c",83);
        out.push_str("</g>");
    }
    out.push_str("</svg>");out
}

/// Individual frames are useful to human and image-processing reviewers.
/// The unannotated image is the original composed scene, not a mockup.
pub fn frame_svg(f:&Frame,annotated:bool)->String{
    format!("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"{W}\" height=\"{H}\" viewBox=\"0 0 {W} {H}\"><rect width=\"100%\" height=\"100%\" fill=\"white\"/>{}{}</svg>",f.body,if annotated{&f.gesture_overlay}else{""})
}
/// Catalog derives from the resolved contributions. Unknown tools are not
/// silently excluded; extension recipes have the same structure as built-ins.
pub fn catalog(c:&Contributions,scenarios:&[Scenario])->Value{
    let mut ids=std::collections::BTreeSet::new();
    for s in scenarios{
        assert!(ids.insert(s.id),"duplicate scenario id {}",s.id);
        assert!(c.tool_ids().any(|id|id==s.primary_tool),"unregistered primary tool {}",s.primary_tool);
        assert!(s.steps.iter().all(|step|c.tool_ids().any(|id|id==step.tool)),"unregistered scenario step");
        assert!(s.steps.iter().any(|step|step.tool==s.primary_tool),"primary tool never used");
    }
    json!(c.tools().map(|t|{
        let primary=scenarios.iter().filter(|s|s.primary_tool==t.id()).map(|s|json!({"id":s.id,"mode":s.mode,"title":s.title})).collect::<Vec<_>>();
        let supporting=scenarios.iter().filter(|s|s.primary_tool!=t.id()&&s.steps.iter().any(|step|step.tool==t.id())).map(|s|s.id).collect::<Vec<_>>();
        json!({"id":t.id(),"label":t.label(),"group":t.group(),"gesture":t.gesture().is_some(),"primary":primary,"supporting":supporting})
    }).collect::<Vec<_>>())
}
