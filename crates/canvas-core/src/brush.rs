//! Optional free-form adapter. Plugins own stroke semantics and rendering.
use super::*;

/// Document-space pressure samples, independent of the platform and brush.
pub fn document_samples(samples:&[PointerSample],view:Viewport)->Result<Vec<PointerSample>>{
    if samples.is_empty()||samples.len()>20000{return Err("invalid stroke sample count".into());}
    let mut result=Vec::with_capacity(samples.len());
    let origin=samples[0].time_ms;let mut previous:Option<PointerSample>=None;
    for sample in samples{
        let position=view.to_document(sample.position);
        sample.validate()?;
        if !position.x.is_finite()||!position.y.is_finite(){return Err("invalid document position".into());}
        let time_ms=match (origin,sample.time_ms){(Some(a),Some(b))=>Some((b-a).max(0.)),_=>None};
        let input_speed=previous.and_then(|p|{let dt=time_ms?-p.time_ms?;if dt>0.{Some((position.x-p.position.x).hypot(position.y-p.position.y)*1000./dt)}else{None}}).or(sample.input_speed);
        let next=PointerSample{position,time_ms,input_speed,..*sample};previous=Some(next);
        if result.last().is_some_and(|last:&PointerSample|last.position==position){continue;}
        result.push(next);
    }
    Ok(result)
}

/// A brush may use any codec and renderer; it does not need to be a standard
/// ink type. The adapter does not know any built-in brush names.
pub trait Brush:Send+Sync{
    fn tool_id(&self)->&'static str;
    fn label(&self)->&'static str;
    fn icon(&self)->Option<&'static str>{None}
    fn group(&self)->Option<ToolGroup>{None}
    fn object_type(&self)->&dyn ObjectType;
    fn parameters(&self)->Vec<Parameter>{vec![]}
    fn build(&self,samples:&[PointerSample],settings:&Value,ctx:&ToolRead<'_>)->Result<Value>;
    /// Preview from prepared samples. The default uses the ordinary payload
    /// codec; brushes with a typed renderer can avoid that round trip.
    fn preview_stroke(&self,samples:&[PointerSample],settings:&Value,ctx:&ToolRead<'_>,_previous:Option<&PreviewCache>,out:&mut Vec<Primitive>)->Result<Option<PreviewCache>>{
        let payload=self.build(samples,settings,ctx)?;
        self.object_type().validate(1,&payload)?;
        self.object_type().render(1,&payload,out)?;Ok(None)
    }
}
pub struct BrushTool<B:Brush>(pub B);
impl<B:Brush> BrushTool<B>{
    fn parameters(&self)->Vec<Parameter>{
        let mut p=self.0.parameters();
        p.push(Parameter::toggle("follow_guides","Follow construction guides",false));
        p.push(Parameter::toggle("reversible_guides","Retrace to shorten guided strokes",true));
        p.push(Parameter::toggle("angle_radians","Angles in radians",false));
        p
    }
}
impl<B:Brush> Tool for BrushTool<B>{
    fn id(&self)->&'static str{self.0.tool_id()}
    fn label(&self)->&'static str{self.0.label()}
    fn icon(&self)->Option<&'static str>{self.0.icon()}
    fn group(&self)->Option<ToolGroup>{self.0.group()}
    fn gesture(&self)->Option<&dyn GestureTool>{Some(self)}
    fn has_menu(&self)->bool{true}
    fn parameter_panel(&self,ctx:&ToolRead<'_>)->Result<Option<ParameterPanel>>{
        ParameterPanel::new(self.parameters(),ctx.settings)
    }
    fn menu(&self,ctx:&ToolRead<'_>)->Result<Option<ToolMenu>>{
        Ok(Some(ToolMenu{title:format!("{} settings",self.0.label()),choices:parameter_choices(&self.parameters(),ctx.settings)?}))
    }
    fn overlay(&self,ctx:&ToolRead<'_>,out:&mut Vec<Primitive>)->Result<()>{
        if ctx.settings["follow_guides"].as_bool().unwrap_or(false){ctx.reference_overlay(out)?;}
        Ok(())
    }
    fn apply(&self,ctx:&mut ToolContext<'_>,input:Value)->Result<()>{
        if let Some(settings)=input.get("settings"){
            *ctx.settings=resolve_parameters(&self.parameters(),settings)?;return Ok(());
        }
        let provider=self.0.object_type();
        provider.validate(1,&input)?;ctx.document.insert(ctx.layer,provider.id(),1,input)?;Ok(())
    }
}
/// Retained parameter-domain traversal, independent of brush payloads.
/// Only an unchanged input prefix may reuse this state. Reversible tracing
/// keeps original dynamics on the retained path, not on discarded motion.
struct TraceState {
    raw:Vec<PointerSample>,
    step:f64,
    object_id:u64,
    reversible:bool,
    view:Viewport,
    last_t:f64,
    origin:f64,
    direction:f64,
    stack:Vec<(f64,PointerSample)>,
}
impl TraceState {
    fn new(guide:&CurveGuide<'_>,first:PointerSample,view:Viewport,step:f64,reversible:bool)->Result<Self>{
        let p=guide.project(first.position).ok_or("curve projection failed")?;
        if !p.parameter.is_finite(){return Err("invalid curve parameter".into());}
        Ok(Self{raw:vec![first],step,object_id:guide.object_id,reversible,view,last_t:p.parameter,origin:p.parameter,direction:0.,stack:vec![(p.parameter,PointerSample{position:p.point,..first})]})
    }
    fn extend(&mut self,guide:&CurveGuide<'_>,samples:&[PointerSample])->Result<()>{
        let start=self.raw.len()-1;
    for w in samples[start..].windows(2){
        let len=(w[1].position.x-w[0].position.x).hypot(w[1].position.y-w[0].position.y);
        let count=(len/self.step).ceil().max(1.) as usize;
        for i in 1..=count{
            let mut s=w[0].interpolate(w[1],i as f64/count as f64);
            let p=guide.project(s.position).ok_or("curve projection failed")?;
            if !p.parameter.is_finite(){return Err("invalid curve parameter".into());}
            let t=if guide.closed(){self.last_t+(p.parameter-self.last_t+0.5).rem_euclid(1.)-0.5}else{p.parameter};
            self.last_t=t;s.position=p.point;
            if !self.reversible{if self.stack.len()<20000{self.stack.push((t,s));}continue;}
            if (t-self.origin).abs()<1e-9{self.stack.truncate(1);continue;}
            let sign=(t-self.origin).signum();
            if self.direction==0.||self.direction!=sign{self.stack.truncate(1);self.direction=sign;}
            let origin=self.origin;let direction=self.direction;
            let progress=|u:f64|(u-origin)*direction;
            let target=progress(t);
            if target>progress(self.stack.last().unwrap().0)+1e-9{
                if self.stack.len()<20000{self.stack.push((t,s));}
            }else{
                let mut removed=None;
                while self.stack.len()>1&&progress(self.stack.last().unwrap().0)>target+1e-9{removed=self.stack.pop();}
                if let Some((u,old))=removed{
                    let (v,base)=*self.stack.last().unwrap();
                    if (t-v).abs()>1e-9&&(u-v).abs()>1e-9{
                        let mut tip=base.interpolate(old,((t-v)/(u-v)).clamp(0.,1.));tip.position=guide.point_at(t);self.stack.push((t,tip));
                    }
                }
            }
        }
    }

        self.raw.extend_from_slice(&samples[start+1..]);Ok(())
    }
}
fn trace(guide:&CurveGuide<'_>,samples:&[PointerSample],view:Viewport,reversible:bool,cache:&mut Option<TraceState>)->Result<(Vec<PointerSample>,f64,f64)>{
    let length:f64=samples.windows(2).map(|w|(w[1].position.x-w[0].position.x).hypot(w[1].position.y-w[0].position.y)).sum();
    if !length.is_finite(){return Err("invalid stroke length".into());}
    let step=(2./view.scale).max(length/(20000usize.saturating_sub(samples.len()).max(1) as f64));
    let reuse=cache.as_ref().is_some_and(|c|c.step==step&&c.view==view&&c.object_id==guide.object_id&&c.reversible==reversible&&samples.starts_with(&c.raw));
    // The provider/curve order is stable within the uninterrupted gesture.
    // Host invalidates the cache when the document or viewport changes.
    if !reuse{*cache=Some(TraceState::new(guide,samples[0],view,step,reversible)?);}
    let state=cache.as_mut().unwrap();
    if let Err(e)=state.extend(guide,samples){*cache=None;return Err(e);}
    let end=state.stack.last().unwrap().0;
    Ok((state.stack.iter().map(|(_,s)|*s).collect(),state.origin,end))
}
#[derive(Default)]
struct BrushPreviewState {
    trace:Option<TraceState>,
    brush:Option<PreviewCache>,
}
struct PreparedStroke {
    samples:Vec<PointerSample>,
    settings:Value,
    details:Presentation,
    format:MeasurementFormat,
}
impl<B:Brush> BrushTool<B>{
    fn prepare(&self,raw:&[PointerSample],ctx:&ToolRead<'_>,preview:bool,trace_state:&mut Option<TraceState>)->Result<Option<PreparedStroke>>{
        let mut settings=resolve_parameters(&self.parameters(),ctx.settings)?;
        let mut samples=document_samples(raw,ctx.view)?;
        let mut details=Presentation::default();
        let radians=settings["angle_radians"].as_bool().unwrap_or(false);
        let m=ctx.document.measurement();
        let mut format=m.format(m.units_per_mm,radians);
        if settings["follow_guides"].as_bool().unwrap_or(false){
            if let Some(guide)=ctx.nearest_curve(samples[0].position,20./ctx.view.scale)?{
                let reversible=settings["reversible_guides"].as_bool().unwrap_or(true);
                let moved=samples.len()>1;
                let (projected,start,end)=trace(&guide,&samples,ctx.view,reversible,trace_state)?;
                samples=projected;
                if reversible&&(end-start).abs()<=1e-8&&moved{return Ok(None);}
                if preview&&reversible&&(end-start).abs()>1e-8{
                    format=ctx.measurement_format_at(samples[0].position,radians)?;
                    guide.traversal_details(start,end,ctx.view,&mut details);
                }
            }else{*trace_state=None;settings["follow_guides"]=serde_json::json!(false);}
        }else{*trace_state=None;}
        Ok(Some(PreparedStroke{samples,settings,details,format}))
    }
}
impl<B:Brush> GestureTool for BrushTool<B>{
    fn input(&self,samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<Option<Value>>{
        let Some(s)=self.prepare(samples,ctx,false,&mut None)? else{return Ok(None);};
        Ok(Some(self.0.build(&s.samples,&s.settings,ctx)?))
    }
    fn commit_input(&self,samples:&[PointerSample],ctx:&ToolRead<'_>,previous:Option<&PreviewHistory>)->Result<Option<Value>>{
        // A busy or absent preview cache is never a reason to delay commit.
        if let Some(cache)=previous.and_then(|h|h.cache.as_ref()).and_then(|c|c.downcast_ref::<std::sync::Mutex<BrushPreviewState>>()){
            if let Ok(mut state)=cache.try_lock(){
                let Some(s)=self.prepare(samples,ctx,false,&mut state.trace)? else{return Ok(None);};
                return Ok(Some(self.0.build(&s.samples,&s.settings,ctx)?));
            }
        }
        self.input(samples,ctx)
    }
    fn preview_samples(&self,ctx:&ToolRead<'_>,samples:&[PointerSample],previous:Option<&PreviewHistory>)->Result<GesturePreview>{
        let mut p=GesturePreview::new(ctx.view);
        let cache=previous.and_then(|h|h.cache.as_ref()).and_then(|c|c.clone().downcast::<std::sync::Mutex<BrushPreviewState>>().ok())
            .unwrap_or_else(||std::sync::Arc::new(std::sync::Mutex::new(BrushPreviewState::default())));
        {
            let mut state=cache.lock().map_err(|_|"poisoned brush preview cache")?;
            if let Some(s)=self.prepare(samples,ctx,true,&mut state.trace)?{
                state.brush=self.0.preview_stroke(&s.samples,&s.settings,ctx,state.brush.as_ref(),&mut p.paths)?;
                s.details.emit(ctx.view,s.format,&mut p.paths);
            }
        }
        p.cache=Some(cache);Ok(p)
    }
    fn preview(&self,ctx:&ToolRead<'_>,input:&Value)->Result<GesturePreview>{
        let mut p=GesturePreview::new(ctx.view);
        self.0.object_type().validate(1,input)?;
        self.0.object_type().render(1,input,&mut p.paths)?;
        Ok(p)
    }
}
