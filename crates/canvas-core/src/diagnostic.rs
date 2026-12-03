//! Opt-in semantic recording for a disposable editor. The first format
//! intentionally does not capture native input, prior history, assets, or
//! arbitrary plugin actions (which may access files). Those require their
//! own explicit capture and import policies.
use super::*;
use std::io::{Read, Write as IoWrite};
use std::time::Instant;

const SCHEMA:u32=1;
const MAX_BYTES:usize=32*1024*1024;
const MAX_EVENTS:usize=10_000;
const MAX_SAMPLES:usize=250_000;

#[derive(Clone,Debug,Serialize,Deserialize)]
#[serde(tag="kind",rename_all="snake_case",deny_unknown_fields)]
pub enum SemanticCommand{
    Gesture{tool:String,samples:Vec<PointerSample>},
    Parameter{tool:String,key:String,value:Value},
    View{view:Viewport},
    Undo,
    Redo,
}
impl SemanticCommand{
    fn validate(&self)->Result<usize>{
        let id=|s:&str|!s.is_empty()&&s.len()<=128&&s.bytes().all(|b|b.is_ascii_alphanumeric()||b"._-".contains(&b));
        match self{
            Self::Gesture{tool,samples}=>{
                if !id(tool)||samples.is_empty()||samples.len()>MAX_SAMPLES{return Err("invalid recorded gesture".into());}
                for s in samples{s.validate()?;}
                Ok(samples.len())
            }
            Self::Parameter{tool,key,value}=>{
                if !id(tool)||!id(key)||!(value.is_boolean()||value.is_number()){
                    return Err("diagnostic v1 supports numeric/boolean parameters only".into());
                }
                Ok(0)
            }
            Self::View{view}=>{view.validate()?;Ok(0)}
            Self::Undo|Self::Redo=>Ok(0),
        }
    }
    fn execute(&self,editor:&mut Editor)->Result<bool>{
        match self{
            Self::Gesture{tool,samples}=>editor.apply_gesture(tool,editor.active_layer(),samples),
            Self::Parameter{tool,key,value}=>Ok(editor.update_parameter(tool,key,value.clone())?.changed),
            Self::View{view}=>{let changed=editor.view()!=*view;editor.set_view(*view)?;Ok(changed)}
            Self::Undo=>Ok(editor.undo()),
            Self::Redo=>Ok(editor.redo()),
        }
    }
}

#[derive(Clone,Debug,PartialEq,Serialize,Deserialize)]
#[serde(tag="status",rename_all="snake_case",deny_unknown_fields)]
enum Outcome{Success{changed:bool},Error{message:String}}
impl Outcome{
    fn from_result(result:&Result<bool>)->Self{
        match result{Ok(changed)=>Self::Success{changed:*changed},Err(e)=>Self::Error{message:e.to_string()}}
    }
}
#[derive(Clone,Debug,Serialize,Deserialize)]
#[serde(deny_unknown_fields)]
struct RecordedEvent{
    sequence:usize,elapsed_us:u64,duration_us:u64,command:SemanticCommand,
    outcome:Outcome,revision:u64,
}

#[derive(Clone,Debug,Serialize,Deserialize)]
#[serde(deny_unknown_fields)]
pub struct SemanticRecording{
    schema:u32,build:String,initial:Document,events:Vec<RecordedEvent>,
    truncated:bool,final_document:Document,final_view:Viewport,final_selection:BTreeSet<u64>,
}
impl SemanticRecording{
    pub fn event_count(&self)->usize{self.events.len()}
    pub fn truncated(&self)->bool{self.truncated}
    fn validate(&self)->Result<()>{
        if self.schema!=SCHEMA{return Err("unsupported diagnostic schema".into());}
        if self.build.is_empty()||self.build.len()>128{return Err("invalid diagnostic build".into());}
        if self.events.len()>MAX_EVENTS{return Err("diagnostic event budget exceeded".into());}
        for d in [&self.initial,&self.final_document]{
            if d.assets().next().is_some(){return Err("diagnostic v1 cannot capture assets".into());}
            d.validate()?;
        }
        self.final_view.validate()?;
        let mut samples=0usize;
        let mut previous=0u64;
        for (i,e) in self.events.iter().enumerate(){
            if e.sequence!=i||e.elapsed_us<previous{return Err("invalid diagnostic event order".into());}
            previous=e.elapsed_us;
            samples=samples.checked_add(e.command.validate()?).ok_or("diagnostic sample overflow")?;
            if samples>MAX_SAMPLES{return Err("diagnostic sample budget exceeded".into());}
        }
        Ok(())
    }
    /// Export only on explicit request. No implicit file or network writes.
    pub fn write(&self,mut output:impl IoWrite)->Result<()>{
        self.validate()?;
        // Bound both allocation and output, even for an oversized snapshot.
        struct Limited{bytes:Vec<u8>}
        impl IoWrite for Limited{
            fn write(&mut self,bytes:&[u8])->std::io::Result<usize>{
                if bytes.len()>MAX_BYTES.saturating_sub(self.bytes.len()){
                    return Err(std::io::Error::other("diagnostic byte budget exceeded"));
                }
                self.bytes.extend_from_slice(bytes);Ok(bytes.len())
            }
            fn flush(&mut self)->std::io::Result<()>{Ok(())}
        }
        let mut buffer=Limited{bytes:Vec::new()};
        serde_json::to_writer(&mut buffer,self)?;
        output.write_all(&buffer.bytes)?;
        Ok(())
    }
    pub fn read(input:impl Read)->Result<Self>{
        let mut bytes=Vec::new();
        input.take(MAX_BYTES as u64+1).read_to_end(&mut bytes)?;
        if bytes.len()>MAX_BYTES{return Err("diagnostic byte budget exceeded".into());}
        let trace:Self=serde_json::from_slice(&bytes)?;
        trace.validate()?;Ok(trace)
    }
    /// A replay owns a fresh editor and never writes a notebook. Timing is
    /// evidence, not an equality assertion. The exact build is required.
    pub fn replay(&self,build:&str,contributions:Contributions)->Result<Editor>{
        self.validate()?;
        if self.build!=build{return Err("diagnostic build mismatch".into());}
        if self.truncated{return Err("truncated diagnostic cannot verify complete replay".into());}
        let mut editor=Editor::new(self.initial.clone(),contributions)?;
        for e in &self.events{
            let result=e.command.execute(&mut editor);
            let actual=Outcome::from_result(&result);
            if actual!=e.outcome||editor.document_revision()!=e.revision{
                return Err(format!("diagnostic divergence at event {}: expected {:?} revision {}, got {:?} revision {}",e.sequence,e.outcome,e.revision,actual,editor.document_revision()).into());
            }
        }
        if editor.document()!=&self.final_document||editor.view()!=self.final_view||editor.selection()!=&self.final_selection{
            return Err("diagnostic final state diverged".into());
        }
        editor.render()?;
        Ok(editor)
    }
}

/// Initial slice: construct a new editor from a resource-free snapshot,
/// with fresh settings/history. All mutations pass through execute.
/// Native capture will attach to the existing session in a later slice.
pub struct SemanticRecorder{
    editor:Editor,initial:Document,build:String,events:Vec<RecordedEvent>,
    samples:usize,truncated:bool,started:Instant,
}
fn micros(t:std::time::Duration)->u64{t.as_micros().min(u64::MAX as u128) as u64}
impl SemanticRecorder{
    pub fn new(initial:Document,contributions:Contributions,build:String)->Result<Self>{
        if initial.assets().next().is_some(){return Err("diagnostic v1 cannot capture assets".into());}
        if build.is_empty()||build.len()>128{return Err("invalid diagnostic build".into());}
        Ok(Self{editor:Editor::new(initial.clone(),contributions)?,initial,build,events:vec![],samples:0,truncated:false,started:Instant::now()})
    }
    pub fn editor(&self)->&Editor{&self.editor}
    pub fn execute(&mut self,command:SemanticCommand)->Result<bool>{
        let count=command.validate()?;
        let started=Instant::now();
        let elapsed_us=micros(started.duration_since(self.started));
        let result=command.execute(&mut self.editor);
        if !self.truncated&&self.events.len()<MAX_EVENTS&&count<=MAX_SAMPLES-self.samples{
            self.samples+=count;
            self.events.push(RecordedEvent{sequence:self.events.len(),elapsed_us,duration_us:micros(started.elapsed()),
                command,outcome:Outcome::from_result(&result),revision:self.editor.document_revision()});
        }else{self.truncated=true;}
        result
    }
    pub fn finish(self)->SemanticRecording{
        SemanticRecording{schema:SCHEMA,build:self.build,initial:self.initial,events:self.events,truncated:self.truncated,
            final_document:self.editor.document().clone(),final_view:self.editor.view(),final_selection:self.editor.selection().clone()}
    }
}
