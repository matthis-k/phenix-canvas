//! Android composition root and C ABI. The platform frontend consumes only
//! gesture descriptors and render primitives; object behavior stays in plugins.
use canvas_core::{Document, Editor, Object, PathCommand, PointerSample, Primitive, Result, Scene, Transform};
use serde_json::{json, Value};
use std::collections::{BTreeMap,BTreeSet};
use std::{ffi::{c_char, CStr, CString}, path::PathBuf, panic::{catch_unwind, AssertUnwindSafe}, sync::Mutex};

struct Session {
    editor: Editor,
    file: PathBuf,
    dirty: bool,
    published:BTreeMap<u64,Object>,
    live:Option<LiveSlot>,
}

struct LiveSlot{epoch:i64,tool:String,work:Option<LivePreview>}
struct LivePreview{snapshot:canvas_core::PreviewSnapshot,samples:Vec<PointerSample>,history:Option<canvas_core::PreviewHistory>}
static NEXT_GESTURE:std::sync::atomic::AtomicI64=std::sync::atomic::AtomicI64::new(1);
impl Session {
    fn open(file: PathBuf) -> Result<Self> {
        let document = if file.exists() { canvas_core::load(&file)? } else { Document::default() };
        let contributions = canvas_standard::contributions()?;
        Ok(Self {
            editor: Editor::new(document, contributions)?,
            dirty: !file.exists(),
            published:BTreeMap::new(),live:None,
            file,
        })
    }
    fn begin_preview(&mut self,id:String)->Result<i64>{
        if self.editor.contributions().gesture(&id).is_none(){return Err("unknown gesture tool".into());}
        let epoch=NEXT_GESTURE.fetch_add(1,std::sync::atomic::Ordering::Relaxed);
        self.live=Some(LiveSlot{epoch,tool:id,work:Some(LivePreview{snapshot:self.editor.preview_snapshot(),samples:vec![],history:None})});
        Ok(epoch)
    }
    fn end_preview(&mut self,epoch:i64){
        if self.live.as_ref().is_some_and(|l|l.epoch==epoch){self.live=None;}
    }
    fn take_preview(&mut self,id:&str,epoch:i64)->Option<LivePreview>{
        self.live.as_mut().filter(|l|l.epoch==epoch&&l.tool==id).and_then(|l|l.work.take())
    }
    fn restore_preview(&mut self,id:&str,epoch:i64,work:LivePreview)->bool{
        if let Some(l)=self.live.as_mut().filter(|l|l.epoch==epoch&&l.tool==id&&l.work.is_none()){
            l.work=Some(work);true
        }else{false}
    }
    fn commit(&mut self, id: &str, samples: &[PointerSample]) -> Result<()> {
        let live=self.live.take().filter(|l|l.tool==id).and_then(|l|l.work);
        let history=live.as_ref().filter(|l|samples.starts_with(&l.samples)).and_then(|l|l.history.as_ref());
        self.dirty |= self.editor.apply_gesture_incremental(id,self.editor.active_layer(),samples,history)?;
        Ok(())
    }
    fn scene_update(&mut self,id:&str,reset:bool)->Result<Value>{
        if reset{self.published.clear();}
        let requested=self.editor.take_requested_tool();
        let id=requested.as_deref().unwrap_or(id);
        let visible:Vec<_>=self.editor.visible_objects().collect();
        let order:Vec<_>=visible.iter().map(|o|o.id).collect();
        let changed:BTreeSet<_>=visible.iter().filter(|o|self.published.get(&o.id).is_none_or(|p|!p.same_render(o))).map(|o|o.id).collect();
        let mut scene=self.editor.render_subset(&changed)?;
        scene.groups.push((Transform::default(),self.editor.overlay(id)?,None));
        let mut value=scene_json(scene);
        value["order"]=json!(order);
        value["requested_tool"]=json!(requested);
        value["view"]=serde_json::to_value(self.editor.view())?;
        value["interaction"]=serde_json::to_value(self.editor.interaction_status(id)?)?;
        let live:BTreeSet<_>=self.editor.document().objects().iter().map(|o|o.id).collect();
        value["live_ids"]=json!(live);
        self.published.retain(|id,_|live.contains(id));
        self.published.extend(visible.into_iter().map(|o|(o.id,o.clone())));
        Ok(value)
    }
    fn save(&mut self) -> Result<()> {
        if self.dirty { canvas_core::save(&self.file, self.editor.document())?; self.dirty=false; }
        Ok(())
    }
}
static SESSION: Mutex<Option<Session>> = Mutex::new(None);
// Serialize disk writers and notebook changes, but never hold the editor
// lock during routine SQLite serialization or writes.
static SAVE_LOCK:Mutex<()>=Mutex::new(());
fn session<T>(f: impl FnOnce(&mut Session) -> Result<T>) -> Result<T> {
    let mut guard = SESSION.lock().map_err(|_| "session poisoned")?;
    f(guard.as_mut().ok_or("no open document")?)
}
fn log_error(message:&str){
    #[cfg(target_os="android")]
    {
        extern "C" {fn __android_log_write(priority:i32,tag:*const c_char,text:*const c_char)->i32;}
        if let Ok(message)=CString::new(message){unsafe{__android_log_write(6,b"PhenixCanvas\0".as_ptr().cast(),message.as_ptr());}}
    }
    #[cfg(not(target_os="android"))]
    eprintln!("PhenixCanvas: {message}");
}
fn guard<T>(fallback: T, f: impl FnOnce() -> Result<T>) -> T {
    match catch_unwind(AssertUnwindSafe(f)) {
        Ok(Ok(v))=>v,
        Ok(Err(e))=>{log_error(&e.to_string());fallback}
        Err(_)=>{log_error("panic across native boundary");fallback}
    }
}
/// SAFETY: the caller supplies a valid NUL-terminated string for this call.
unsafe fn string(ptr: *const c_char) -> Result<String> {
    if ptr.is_null() { return Err("null input".into()); }
    Ok(unsafe { CStr::from_ptr(ptr) }.to_str()?.to_owned())
}
fn result_string(f: impl FnOnce() -> Result<Value>) -> *mut c_char {
    guard(std::ptr::null_mut(), || Ok(CString::new(serde_json::to_string(&f()?)?)?.into_raw()))
}
/// Android consumes f32 coordinates already. Transport those bits directly
/// rather than allocating a JSON number for every coordinate. Standard base64
/// keeps the existing UTF-8 C ABI and avoids platform-specific dependencies.
fn packed_floats(values:impl IntoIterator<Item=f32>)->String{
    const ALPHABET:&[u8;64]=b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let iter=values.into_iter();let mut bytes=Vec::with_capacity(iter.size_hint().0.saturating_mul(4));
    for v in iter{bytes.extend_from_slice(&v.to_le_bytes());}
    let mut out=String::with_capacity(bytes.len().div_ceil(3)*4);
    for c in bytes.chunks(3){
        let a=c[0] as usize;let b=c.get(1).copied().unwrap_or(0) as usize;let d=c.get(2).copied().unwrap_or(0) as usize;
        out.push(ALPHABET[a>>2] as char);out.push(ALPHABET[((a&3)<<4)|(b>>4)] as char);
        out.push(if c.len()>1{ALPHABET[((b&15)<<2)|(d>>6)] as char}else{'='});
        out.push(if c.len()>2{ALPHABET[d&63] as char}else{'='});
    }
    out
}
fn scene_json(scene: Scene) -> Value {
    let groups: Vec<_> = scene.groups.into_iter().map(|(transform, primitives, object)| {
        let paths: Vec<_> = primitives.into_iter().map(|p| match p {
            Primitive::OverlayLabel{position,text,size,color}=>json!({"label":text,"position":[position.x,position.y],"size":size,"color":[color.0,color.1,color.2]}),
            Primitive::Image{asset,rect}=>json!({"image":asset,"rect":rect}),
            Primitive::Ribbon{sections,color}=>json!({"ribbon":packed_floats(sections.iter().flat_map(|s|[s.left.x as f32,s.left.y as f32,s.right.x as f32,s.right.y as f32,(s.opacity.clamp(0.,1.)*255.).round() as f32])),"color":[color.0,color.1,color.2]}),
            Primitive::Path { commands, fill, stroke } => {
                let stroke=stroke.map(|s| json!({"color":[s.color.0,s.color.1,s.color.2],"width":s.width,"opacity":s.opacity}));
                // Transport compact point batches for generic round-cap
                // microsegments, matching the existing Android renderer.
                // The canonical scene and vector export stay unchanged.
                if fill.is_none()&&stroke.is_some()&&!commands.is_empty()&&commands.len()%2==0&&commands.chunks_exact(2).all(|c|{
                    matches!(c,[PathCommand::Move(a),PathCommand::Line(b)] if (a.x-b.x).hypot(a.y-b.y)<=0.00101)
                }){
                    let points=packed_floats(commands.chunks_exact(2).flat_map(|c|match c[0]{PathCommand::Move(p)=>[p.x as f32,p.y as f32],_=>unreachable!()}));
                    return json!({"points":points,"fill":null,"stroke":stroke});
                }
                let mut words=Vec::with_capacity(commands.len()*3);
                for c in commands{match c{
                    PathCommand::Move(p)=>words.extend([0.,p.x as f32,p.y as f32]),
                    PathCommand::Line(p)=>words.extend([1.,p.x as f32,p.y as f32]),
                    PathCommand::Cubic(a,b,c)=>words.extend([2.,a.x as f32,a.y as f32,b.x as f32,b.y as f32,c.x as f32,c.y as f32]),
                    PathCommand::Close=>words.push(3.),
                }}
                json!({"commands":packed_floats(words),"fill":fill.map(|c| [c.0,c.1,c.2]),
                    "stroke":stroke})
            }
        }).collect();
        json!({"transform":transform.0,"paths":paths,"object":object})
    }).collect();
    json!({"groups":groups,"unavailable":scene.unavailable})
}
/// # Safety
/// path must be a valid NUL-terminated UTF-8 string for the call.
#[no_mangle]
pub unsafe extern "C" fn canvas_open(path: *const c_char) -> bool {
    guard(false, || {
        let path=PathBuf::from(unsafe { string(path) }?);
        let _save=SAVE_LOCK.lock().map_err(|_|"save lock poisoned")?;
        let mut session=SESSION.lock().map_err(|_| "session poisoned")?;
        if let Some(old)=session.as_mut() { old.save()?; }
        let mut opened=Session::open(path)?;
        if let Some(old)=session.as_ref(){opened.editor.set_clipboard(old.editor.clipboard().cloned());}
        *session = Some(opened);
        Ok(true)
    })
}
#[no_mangle]
pub extern "C" fn canvas_tools() -> *mut c_char {
    result_string(|| session(|s| {
        let contributions = s.editor.contributions();
        let tools: Vec<_> = contributions.tools().map(|g| json!({"id":g.id(),"label":g.label(),"icon":g.icon(),"group":g.group(),"gesture":g.gesture().is_some(),"file_input":g.file_input(),"menu":g.has_menu()})).collect();
        let workspaces: Vec<_> = contributions.workspaces().collect();
        let bindings:Vec<_>=canvas_standard::DEFAULT_INPUT_BINDINGS.iter().map(|(source,mode,target)|
            json!({"source":source,"mode":mode,"target":target})).collect();
        Ok(json!({"tools":tools, "workspaces":workspaces, "default_workspaces":canvas_standard::DEFAULT_WORKSPACES,"default_shortcuts":canvas_standard::DEFAULT_SHORTCUTS,"previous_default_workspaces":canvas_standard::PREVIOUS_DEFAULT_WORKSPACES,"default_input_bindings":bindings}))
    }))
}
/// # Safety
/// id must be a valid NUL-terminated UTF-8 string.
#[no_mangle]
pub unsafe extern "C" fn canvas_scene(id: *const c_char) -> *mut c_char {
    result_string(|| {
        let id=unsafe { string(id) }?;
        session(|s| {
            let mut scene=s.editor.render()?;
            scene.groups.push((Transform::default(),s.editor.overlay(&id)?,None));
            let mut value=scene_json(scene);
            value["view"]=serde_json::to_value(s.editor.view())?;
            value["print_regions"]=serde_json::to_value(s.editor.print_regions()?)?;
            value["interaction"]=serde_json::to_value(s.editor.interaction_status(&id)?)?;
            Ok(value)
        })
    })
}
/// # Safety
/// id must point to a valid NUL-terminated UTF-8 string.
#[no_mangle]
pub unsafe extern "C" fn canvas_scene_update(id:*const c_char,reset:bool)->*mut c_char{
    result_string(||{let id=unsafe{string(id)}?;session(|s|s.scene_update(&id,reset))})
}
/// # Safety
/// id must point to a valid NUL-terminated UTF-8 string.
#[no_mangle]
pub unsafe extern "C" fn canvas_hover(id:*const c_char,x:f64,y:f64)->*mut c_char{
    result_string(||{
        let id=unsafe{string(id)}?;
        session(|s|{
            let at=canvas_core::Point::new(x,y);
            let paths=s.editor.hover_overlay(&id,at)?;
            Ok(scene_json(Scene{groups:vec![(Transform::default(),paths,None)],unavailable:vec![]}))
        })
    })
}
/// # Safety
/// id must point to a valid NUL-terminated UTF-8 string.
#[no_mangle]
pub unsafe extern "C" fn canvas_control_hit(id:*const c_char,x:f64,y:f64)->bool{
    guard(false,||{let id=unsafe{string(id)}?;session(|s|s.editor.touch_target(&id,canvas_core::Point::new(x,y)))})
}
/// # Safety
/// id points to a valid NUL-terminated UTF-8 string.
#[no_mangle]
pub unsafe extern "C" fn canvas_begin_preview(id:*const c_char)->i64{
    guard(0,||{let id=unsafe{string(id)}?;session(|s|s.begin_preview(id))})
}
#[no_mangle]
pub extern "C" fn canvas_end_preview(epoch:i64){
    guard((),||session(|s|{s.end_preview(epoch);Ok(())}))
}
/// # Safety
/// Both pointers must be valid NUL-terminated UTF-8 strings for the call.
#[no_mangle]
pub unsafe extern "C" fn canvas_preview(id: *const c_char, samples: *const c_char,epoch:i64,start:usize) -> *mut c_char {
    guard(std::ptr::null_mut(),||{
        let id=unsafe{string(id)}?;
        let samples:Vec<PointerSample>=serde_json::from_str(&unsafe{string(samples)}?)?;
        // Only ownership transfer uses the session lock. Preview and wire
        // encoding run against the snapshot while edits can proceed normally.
        let Some(mut live)=session(|s|Ok(s.take_preview(&id,epoch)))?else{return Ok(std::ptr::null_mut());};
        let result=(||->Result<Value>{
            if start>live.samples.len(){return Err("invalid preview stream".into());}
            if start!=live.samples.len(){live.history=None;}
            live.samples.truncate(start);live.samples.extend(samples);
            let preview=live.snapshot.preview(&id,&live.samples,live.history.as_ref())?;
            live.history=Some(preview.history(live.samples.len()));
            let mut groups:Vec<_>=preview.groups.into_iter().map(|(t,p)|(t,p,None)).collect();
            groups.push((Transform::default(),preview.paths,None));
            let mut value=scene_json(Scene{groups,unavailable:vec![]});
            value["view"]=serde_json::to_value(preview.view)?;
            value["hidden_objects"]=serde_json::to_value(preview.hidden_objects)?;
            value["object_transforms"]=serde_json::to_value(preview.object_transforms)?;
            value["replace_overlay"]=json!(preview.replace_overlay);
            Ok(value)
        })();
        if result.is_err(){live.samples.clear();live.history=None;}
        if !session(|s|Ok(s.restore_preview(&id,epoch,live)))?{return Ok(std::ptr::null_mut());}
        Ok(CString::new(serde_json::to_string(&result?)?)?.into_raw())
    })
}
/// # Safety
/// Both pointers must be valid NUL-terminated UTF-8 strings for the call.
#[no_mangle]
pub unsafe extern "C" fn canvas_commit(id: *const c_char, samples: *const c_char) -> bool {
    guard(false, || {
        let id = unsafe { string(id) }?;
        let samples: Vec<PointerSample> = serde_json::from_str(&unsafe { string(samples) }?)?;
        session(|s| { s.commit(&id, &samples)?; Ok(true) })
    })
}
#[no_mangle]
pub extern "C" fn canvas_undo() -> bool { guard(false, || session(|s| { s.live=None;let changed=s.editor.undo(); s.dirty|=changed; Ok(changed) })) }
#[no_mangle]
pub extern "C" fn canvas_redo() -> bool { guard(false, || session(|s| { s.live=None;let changed=s.editor.redo(); s.dirty|=changed; Ok(changed) })) }
#[no_mangle]
pub extern "C" fn canvas_save() -> bool {
    guard(false,||{
        let _save=SAVE_LOCK.lock().map_err(|_|"save lock poisoned")?;
        let snapshot=session(|s|{
            if !s.dirty{return Ok(None);}
            s.dirty=false;
            Ok(Some((s.file.clone(),s.editor.document().clone())))
        })?;
        if let Some((path,document))=snapshot{
            if let Err(e)=canvas_core::save(&path,&document){
                session(|s|{s.dirty=true;Ok(())})?;
                return Err(e);
            }
        }
        Ok(true)
    })
}
/// # Safety
/// ptr must have been returned by one of the string functions above and not freed yet.
#[no_mangle]
pub unsafe extern "C" fn canvas_free_string(ptr: *mut c_char) {
    if !ptr.is_null() { drop(unsafe { CString::from_raw(ptr) }); }
}

#[cfg(test)]
mod tests {
    use super::*;
    use canvas_core::Point;
    #[test]
    fn scene_updates_only_render_changed_objects() -> Result<()>{
        let mut s=Session::open(std::env::temp_dir().join(format!("canvas-delta-test-{}.canvas",std::process::id())))?;
        let samples=[PointerSample::new(Point::new(10.,20.),0.4),PointerSample::new(Point::new(30.,40.),0.8)];
        for i in 1..=256{
            s.commit(canvas_ink::TOOL,&samples)?;
            let update=s.scene_update(canvas_ink::TOOL,false)?;
            assert_eq!(update["order"].as_array().unwrap().len(),i);
            assert_eq!(update["groups"].as_array().unwrap().len(),2);
        }
        assert_eq!(s.scene_update(canvas_ink::TOOL,false)?["groups"].as_array().unwrap().len(),1);
        assert!(s.editor.undo());
        let update=s.scene_update(canvas_ink::TOOL,false)?;
        assert_eq!(update["order"].as_array().unwrap().len(),255);
        assert_eq!(update["groups"].as_array().unwrap().len(),1);
        assert!(s.editor.redo());
        assert_eq!(s.scene_update(canvas_ink::TOOL,false)?["groups"].as_array().unwrap().len(),2);
        assert_eq!(s.scene_update(canvas_ink::TOOL,true)?["groups"].as_array().unwrap().len(),257);
        Ok(())
    }
    #[test]
    fn round_cap_microsegments_use_compact_wire_points(){
        let stroke=canvas_core::Stroke{color:canvas_core::Color(1,2,3),width:0.5,opacity:0.4};
        let commands=vec![PathCommand::Move(Point::new(1.,2.)),PathCommand::Line(Point::new(1.001,2.)),PathCommand::Move(Point::new(3.,4.)),PathCommand::Line(Point::new(3.,4.001))];
        let scene=Scene{groups:vec![(Transform::default(),vec![Primitive::Path{commands,fill:None,stroke:Some(stroke)}],None)],unavailable:vec![]};
        let wire=scene_json(scene);let p=&wire["groups"][0]["paths"][0];
        assert_eq!(p["points"],json!("AACAPwAAAEAAAEBAAACAQA=="));assert!(p.get("commands").is_none());
    }
    #[test]
    fn packed_coordinate_transport_has_stable_byte_order_and_padding(){
        assert_eq!(packed_floats([]),"");
        assert_eq!(packed_floats([1.]),"AACAPw==");
        assert_eq!(packed_floats([1.,2.]),"AACAPwAAAEA=");
        assert_eq!(packed_floats([1.,2.,3.]),"AACAPwAAAEAAAEBA");
    }
    #[test]
    fn stale_preview_cannot_reenter_session_after_cancel_or_new_gesture()->Result<()>{
        let mut s=Session::open(std::env::temp_dir().join(format!("canvas-preview-token-{}.canvas",std::process::id())))?;
        let id=canvas_ink::TOOL;
        let a=s.begin_preview(id.into())?;let old=s.take_preview(id,a).unwrap();
        let b=s.begin_preview(id.into())?;assert_ne!(a,b);
        assert!(!s.restore_preview(id,a,old));
        let current=s.take_preview(id,b).unwrap();
        s.end_preview(b);assert!(!s.restore_preview(id,b,current));
        let c=s.begin_preview(id.into())?;let work=s.take_preview(id,c).unwrap();
        s.commit(id,&[PointerSample::new(Point::new(20.,20.),0.5)])?;
        assert!(!s.restore_preview(id,c,work));assert_eq!(s.editor.document().objects().len(),1);
        Ok(())
    }
    #[test]
    fn composed_gestures_use_same_scene() -> Result<()> {
        let mut s = Session::open(std::env::temp_dir().join(format!("canvas-gesture-test-{}.canvas", std::process::id())))?;
        let samples = [PointerSample::new(Point::new(10., 20.),0.4), PointerSample::new(Point::new(30., 40.),0.8)];
        for id in [canvas_ink::TOOL, canvas_geometry::TOOL] {
            assert!(!s.editor.preview(id,&samples)?.paths.is_empty());
            s.commit(id, &samples)?;
        }
        assert_eq!(s.editor.document().objects().len(), 2);
        assert_eq!(scene_json(s.editor.render()?) ["groups"].as_array().unwrap().len(), 2);
        assert!(s.editor.undo());
        assert!(s.editor.redo());
        Ok(())
    }
}

#[no_mangle]
pub unsafe extern "C" fn canvas_action(id:*const c_char,input:*const c_char)->bool {
    guard(false,||{
        let id=unsafe{string(id)}?;
        let input=serde_json::from_str(&unsafe{string(input)}?)?;
        session(|s|{s.live=None;s.dirty|=s.editor.apply(&id,s.editor.active_layer(),input)?; Ok(true)})
    })
}
#[no_mangle]
pub unsafe extern "C" fn canvas_view(input:*const c_char)->bool {
    guard(false,||{
        let view=serde_json::from_str(&unsafe{string(input)}?)?;
        session(|s|{s.live=None;s.editor.set_view(view)?; Ok(true)})
    })
}
#[no_mangle]
pub unsafe extern "C" fn canvas_export(path:*const c_char)->bool {
    guard(false,||{
        let path=unsafe{string(path)}?;
        session(|s|{canvas_core::save(path,s.editor.document())?; Ok(true)})
    })
}

#[no_mangle]
pub extern "C" fn canvas_asset_len(id:u64)->usize{
    guard(0,||session(|s|Ok(s.editor.document().asset(id).ok_or("missing asset")?.bytes.len())))
}
/// Caller provides a writable buffer of exactly len bytes.
#[no_mangle]
pub unsafe extern "C" fn canvas_asset_copy(id:u64,dst:*mut u8,len:usize)->bool{
    guard(false,||session(|s|{
        let bytes=&s.editor.document().asset(id).ok_or("missing asset")?.bytes;
        if dst.is_null()||bytes.len()!=len{return Ok(false);}
        unsafe{std::ptr::copy_nonoverlapping(bytes.as_ptr(),dst,len);}
        Ok(true)
    }))
}

/// # Safety
/// id must be valid NUL-terminated UTF-8.
#[no_mangle]
pub unsafe extern "C" fn canvas_context_menu(id:*const c_char,x:f64,y:f64,global:bool)->*mut c_char{
    result_string(||{let id=unsafe{string(id)}?;session(|s|Ok(serde_json::to_value(s.editor.routed_context_menu(&id,canvas_core::Point::new(x,y),global)?)?))})
}
#[no_mangle]
pub unsafe extern "C" fn canvas_menu(id:*const c_char)->*mut c_char{
    result_string(||{let id=unsafe{string(id)}?;session(|s|{
        let mut menu=serde_json::to_value(s.editor.menu(&id)?)?;
        if let Some(rows)=s.editor.row_panel(&id)?{menu["rows_panel"]=serde_json::to_value(rows)?;}
        if let Some(panel)=s.editor.parameter_panel(&id)?{
            menu["panel"]=serde_json::to_value(panel)?;
        }
        Ok(menu)
    })})
}
