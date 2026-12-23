//! Optional free-form adapter. Plugins own stroke semantics and rendering.
use super::*;

const INTERACTION_INPUT_BUDGET:usize=20_000;
// Bound freehand work without imposing the lasso and guide subdivision
// budget on a stroke that stores and renders its full input.
const FREEHAND_SAMPLE_BUDGET:usize=64*1024;

/// Document-space pressure samples for a bounded, general interaction.
pub fn document_samples(samples:&[PointerSample],view:Viewport)->Result<Vec<PointerSample>>{
    normalize_samples(samples,view,INTERACTION_INPUT_BUDGET,"invalid stroke sample count")
}

fn normalize_samples(samples:&[PointerSample],view:Viewport,budget:usize,budget_error:&'static str)->Result<Vec<PointerSample>>{
    if samples.is_empty(){return Err("invalid stroke sample count".into());}
    if samples.len()>budget{return Err(budget_error.into());}
    let mut result=Vec::new();
    result.try_reserve_exact(samples.len())?;
    let origin=samples[0].time_ms;let mut previous:Option<PointerSample>=None;
    for sample in samples{
        sample.validate()?;
        let document_sample=view.document_sample(*sample);
        let position=document_sample.position;
        if !position.x.is_finite()||!position.y.is_finite(){return Err("invalid document position".into());}
        let time_ms=match (origin,sample.time_ms){(Some(a),Some(b))=>Some((b-a).max(0.)),_=>None};
        let input_speed=previous.and_then(|p|{let dt=time_ms?-p.time_ms?;if dt>0.{Some((position.x-p.position.x).hypot(position.y-p.position.y)*1000./dt)}else{None}}).or(sample.input_speed);
        let next=PointerSample{position,time_ms,input_speed,..document_sample};previous=Some(next);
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
    fn icon_color_sample(&self)->Option<&'static str>{None}
    fn palette_foreground(&self)->Option<&'static str>{None}
    fn surfaces(&self)->&'static [&'static str]{&[]}
    fn group(&self)->Option<ToolGroup>{None}
    fn tags(&self)->Vec<&'static str>{vec!["brush"]}
    fn uniform_coverage(&self,_settings:&Value)->bool{false}
    /// An instrument for precise lines rather than free writing.
    fn drafting(&self)->bool{false}
    /// Adapt the settings of one stroke whose samples already follow an exact
    /// path. A brush that filters its input must leave these samples alone.
    fn exact_path(&self,_settings:&mut Value){}
    fn object_type(&self)->&dyn ObjectType;
    fn hover_footprint(&self,_sample:PointerSample,_settings:&Value,_ctx:&ToolRead<'_>,_out:&mut Vec<Primitive>)->Result<()>{Ok(())}
    fn parameters(&self)->Vec<Parameter>{vec![]}
    fn scenario_methods(&self)->Vec<ScenarioMethod>{vec![ScenarioMethod::pointer("stroke")]}
    fn scenarios(&self)->Vec<ToolScenario>{vec![]}
    fn build(&self,samples:&[PointerSample],settings:&Value,ctx:&ToolRead<'_>)->Result<Value>;
    /// Optional typed alternate contact preview, avoiding payload encoding
    /// and decoding for every pointer update. Portable default stays generic.
    fn contact_samples(&self,samples:&[PointerSample],settings:&Value,ctx:&ToolRead<'_>,_previous:Option<&PreviewState>)->Result<Option<(Vec<canvas_render::textured::Contact>,Option<PreviewState>)>>{
        let payload=self.build(samples,settings,ctx)?;
        Ok(self.object_type().contact_segments(1,&payload)?.map(|contacts|(contacts,None)))
    }
    fn render_preview(&self,ctx:&ToolRead<'_>,input:&Value,out:&mut Vec<Primitive>)->Result<()>{
        let _=ctx;self.object_type().render(1,input,out)
    }
    /// Brushes may render their typed, transient representation directly.
    /// The default uses the same validated payload as a committed object.
    fn render_samples(&self,samples:&[PointerSample],settings:&Value,ctx:&ToolRead<'_>,out:&mut Vec<Primitive>)->Result<()>{
        let payload=self.build(samples,settings,ctx)?;
        self.object_type().validate(1,&payload)?;
        self.render_preview(ctx,&payload,out)
    }
    /// Optional typed transient computation. The adapter manages the
    /// lifetime of its state; the default is exact stateless rendering.
    /// Optional continuous reference stroke using the tool's normal evaluator.
    fn parameter_sweep(&self,_parameter:&Parameter,_settings:&Value,_viewport:SweepViewport,_ctx:&ToolRead<'_>)->Result<Option<ParameterSweep>>{Ok(None)}
    /// Single reference stroke at the current settings, not a parameter sweep.
    fn settings_preview(&self,_settings:&Value,_viewport:SweepViewport,_ctx:&ToolRead<'_>)->Result<Option<ParameterSweep>>{Ok(None)}
    fn render_samples_incremental(&self,samples:&[PointerSample],settings:&Value,ctx:&ToolRead<'_>,_previous:Option<&PreviewState>,out:&mut Vec<Primitive>)->Result<Option<PreviewState>>{
        self.render_samples(samples,settings,ctx,out)?;Ok(None)
    }
}
pub struct BrushTool<B:Brush>(pub B);
impl<B:Brush> BrushTool<B>{
    fn target(&self)->ExtensionTarget{ExtensionTarget::Brush{drafting:self.0.drafting()}}
    fn parameters(&self,ctx:&ToolRead<'_>)->Vec<Parameter>{ctx.extended_parameters(self.target(),self.0.parameters())}
    fn settings(&self,ctx:&ToolRead<'_>)->Result<Value>{
        let parameters=self.parameters(ctx);
        resolve_parameters(&parameters,&known_settings(&parameters,ctx.settings))
    }
}
fn brush_settings_patch(parameters:&[Parameter],patch:&Value)->Value{
    let mut patch=patch.clone();
    if let Some(fields)=patch.as_object_mut(){
        if fields.contains_key("color")&&parameters.iter().any(|p|matches!(p.kind,ParameterKind::NamedColorSlot)){
            fields.entry("color_slot").or_insert_with(||Value::String(String::new()));
        }
    }
    patch
}
impl<B:Brush> Tool for BrushTool<B>{
    fn authoring_context(&self)->Option<crate::AuthoringContext>{Some(crate::AuthoringContext::Artwork)}
    fn id(&self)->&'static str{self.0.tool_id()}
    fn label(&self)->&'static str{self.0.label()}
    fn icon(&self)->Option<&'static str>{self.0.icon()}
    fn icon_color_sample(&self)->Option<&'static str>{self.0.icon_color_sample()}
    fn palette_foreground(&self)->Option<&'static str>{self.0.palette_foreground()}
    fn surfaces(&self)->&'static [&'static str]{self.0.surfaces()}
    fn group(&self)->Option<ToolGroup>{self.0.group()}
    fn tags(&self)->Vec<&'static str>{self.0.tags()}
    fn gesture(&self)->Option<&dyn GestureTool>{Some(self)}
    fn requires_finger_ink(&self)->bool{true}
    fn uniform_preview_coverage(&self,ctx:&ToolRead<'_>)->usize{
        let Ok(settings)=self.settings(ctx)else{return 0;};
        usize::from(self.0.uniform_coverage(&settings))
    }
    fn scenario_methods(&self)->Result<Vec<ScenarioMethod>>{Ok(self.0.scenario_methods())}
    fn scenarios(&self)->Result<Vec<ToolScenario>>{Ok(self.0.scenarios())}
    fn has_menu(&self)->bool{true}
    fn parameter_panel(&self,ctx:&ToolRead<'_>)->Result<Option<ParameterPanel>>{
        let parameters=self.parameters(ctx);
        let settings=known_settings(&parameters,ctx.settings);
        ParameterPanel::new(parameters,&settings)
    }
    fn parameter_sweep(&self,ctx:&ToolRead<'_>,key:&str,values:&Value,viewport:SweepViewport)->Result<Option<ParameterSweep>>{
        viewport.validate()?;
        let parameters=self.parameters(ctx);
        let settings=if values.is_null(){self.settings(ctx)?}else{resolve_parameters(&parameters,values)?};
        // The preview transport uses an empty property key for a reference
        // sample; real parameter keys select the independent help sweep.
        if key.is_empty(){return self.0.settings_preview(&settings,viewport,ctx);}
        let Some(parameter)=parameters.iter().find(|p|p.key==key)else{return Ok(None);};
        if parameter.sweep_value(0.).is_none(){return Ok(None);}
        self.0.parameter_sweep(parameter,&settings,viewport,ctx)
    }
    fn menu(&self,ctx:&ToolRead<'_>)->Result<Option<ToolMenu>>{
        Ok(Some(ToolMenu{title:format!("{} settings",self.0.label()),choices:parameter_choices(&self.parameters(ctx),&self.settings(ctx)?)?}))
    }
    fn pointer_hover(&self,ctx:&ToolRead<'_>,sample:PointerSample,out:&mut Vec<Primitive>)->Result<()>{
        self.0.hover_footprint(sample,&self.settings(ctx)?,ctx,out)
    }
    fn overlay(&self,ctx:&ToolRead<'_>,out:&mut Vec<Primitive>)->Result<()>{
        let settings=self.settings(ctx)?;
        for extension in ctx.extensions(){extension.overlay(self.target(),ctx,&settings,out)?;}
        ctx.brush_replication_overlay(out)?;
        Ok(())
    }
    fn parameter_settings_edit(&self,ctx:&ToolRead<'_>,patch:&Value)->Result<Option<ParameterSettingsEdit>>{
        let parameters=self.parameters(ctx);
        let before=self.settings(ctx)?;
        let settings=update_parameter_overrides(&parameters,ctx.settings,&brush_settings_patch(&parameters,patch))?;
        let after=resolve_parameters(&parameters,&known_settings(&parameters,&settings))?;
        // Only extensions draw a committed overlay. The transient hover
        // footprint is invalidated by the host.
        let own=self.0.parameters();
        let refresh_scene=parameters.iter().any(|p|before[p.key]!=after[p.key]&&own.iter().all(|o|o.key!=p.key));
        Ok(Some(ParameterSettingsEdit{settings,refresh_scene}))
    }
    fn apply(&self,ctx:&mut ToolContext<'_>,input:Value)->Result<()>{
        if let Some(settings)=input.get("settings"){
            let parameters=self.parameters(&ctx.read());
            *ctx.settings=update_parameter_overrides(&parameters,ctx.settings,&brush_settings_patch(&parameters,settings))?;return Ok(());
        }
        let provider=self.0.object_type();
        provider.validate(1,&input)?;
        if let Some(copies)=ctx.initial_brush_copies()?{
            let payload=std::sync::Arc::new(input);
            for placement in std::iter::once(crate::Transform::default()).chain(copies.iter().copied()){
                ctx.document.insert_shared(ctx.layer,provider.id(),1,payload.clone(),vec![],placement)?;
            }
        }else{ctx.document.insert(ctx.layer,provider.id(),1,input)?;}
        Ok(())
    }
}
impl<B:Brush> BrushTool<B>{
    fn prepare(&self,raw:&[PointerSample],ctx:&ToolRead<'_>)->Result<(Option<(Vec<PointerSample>,Value)>,Presentation,MeasurementFormat)>{
        let mut settings=self.settings(ctx)?;
        let measurement=ctx.document.measurement();
        let mut stroke=StrokeInput{
            samples:normalize_samples(raw,ctx.view,FREEHAND_SAMPLE_BUDGET,"freehand stroke exceeds sample budget")?,
            details:Presentation::default(),format:measurement.format(measurement.units_per_mm,false),exact:false,empty:false,
        };
        for extension in ctx.extensions(){extension.stroke(ctx,&settings,&mut stroke)?;}
        if stroke.exact{self.0.exact_path(&mut settings);}
        Ok(((!stroke.empty).then_some((stroke.samples,settings)),stroke.details,stroke.format))
    }
}
impl<B:Brush> GestureTool for BrushTool<B>{
    fn contact_preview(&self,ctx:&ToolRead<'_>,samples:&[PointerSample],previous:Option<&PreviewHistory>)->Result<Option<GesturePreview>>{
        let samples_origin=samples.first().map(|s|ctx.view.to_document(s.position));
        let (input,details,format)=self.prepare(samples,ctx)?;
        let Some((samples,settings))=input else{return Ok(None);};
        let Some((mesh,state))=self.0.contact_samples(&samples,&settings,ctx,previous.and_then(|h|h.state.as_ref()))?else{return Ok(None);};
        let mut preview=GesturePreview::new(ctx.view);
        preview.state=state;
        details.emit(ctx.view,format,&mut preview.paths);
        if let Some(copies)=ctx.brush_copies(samples_origin)?{
            preview.contact_groups.extend(copies.iter().map(|t|crate::ContactPreviewGroup{source:None,transform:*t,contacts:mesh.clone()}));
        }
        preview.contact_groups.insert(0,crate::ContactPreviewGroup{source:None,transform:crate::Transform::default(),contacts:mesh});
        Ok(Some(preview))
    }
    fn input(&self,samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<Option<Value>>{
        let Some((samples,settings))=self.prepare(samples,ctx)?.0 else{return Ok(None);};
        let payload=self.0.build(&samples,&settings,ctx)?;
        self.0.object_type().validate(1,&payload)?;
        Ok(Some(payload))
    }
    fn preview_samples(&self,ctx:&ToolRead<'_>,samples:&[PointerSample],previous:Option<&PreviewHistory>)->Result<GesturePreview>{
        let samples_origin=samples.first().map(|s|ctx.view.to_document(s.position));
        let (input,details,format)=self.prepare(samples,ctx)?;
        let mut p=GesturePreview::new(ctx.view);
        if let Some((samples,settings))=input{
            p.state=self.0.render_samples_incremental(&samples,&settings,ctx,previous.and_then(|h|h.state.as_ref()),&mut p.paths)?;
            place_preview(&mut p,ctx,samples_origin,self.0.uniform_coverage(&settings))?;
        }
        details.emit(ctx.view,format,&mut p.paths);Ok(p)
    }
    fn preview(&self,ctx:&ToolRead<'_>,input:&Value)->Result<GesturePreview>{
        let mut p=GesturePreview::new(ctx.view);
        self.0.render_preview(ctx,input,&mut p.paths)?;
        let settings=self.settings(ctx)?;
        place_preview(&mut p,ctx,None,self.0.uniform_coverage(&settings))?;
        Ok(p)
    }
}

/// Measure only the original gesture and keep the original paint order.
fn place_preview(preview:&mut GesturePreview,ctx:&ToolRead<'_>,origin:Option<Point>,uniform:bool)->Result<()> {
    let Some(copies)=ctx.brush_copies(origin)? else{return Ok(());};
    let paths=std::mem::take(&mut preview.paths);
    if paths.is_empty(){return Ok(());}
    let count=preview.groups.len();
    let mut extra=copies.iter().map(|t|(*t,paths.clone())).collect::<Vec<_>>();
    preview.groups.push((crate::Transform::default(),paths));
    preview.groups.append(&mut extra);
    if uniform{preview.uniform_groups.extend(count..preview.groups.len());}
    Ok(())
}
