//! The tool every construction shares: panel, status, preview and commit.
use super::*;

impl<S:Construction> Tool for ConstructionTool<S>{
    fn authoring_context(&self)->Option<AuthoringContext>{
        Some(if self.0.shows_references(){AuthoringContext::Construction}else{AuthoringContext::Artwork})
    }
    fn id(&self)->&'static str{self.0.tool_id()}
    fn label(&self)->&'static str{self.0.label()}
    fn icon(&self)->Option<&'static str>{self.0.icon()}
    fn surfaces(&self)->&'static [&'static str]{self.0.surfaces()}
    fn group(&self)->Option<ToolGroup>{self.0.group()}
    fn tags(&self)->Vec<&'static str>{self.0.tags()}
    fn gesture(&self)->Option<&dyn GestureTool>{Some(self)}
    fn scenario_methods(&self)->Result<Vec<ScenarioMethod>>{
        let mut rows=vec![];
        let mut acceptance_added=false;
        for (method,settings,modes) in self.scenario_variants()?{
            if modes.iter().all(|m|*m==0){
                let full=resolve_parameters(&self.parameters_for(InteractionProfile::Normal),&settings)?;
                if self.0.confirm_required(&full){
                    for operation in ["cancel-draft","back-and-recapture"]{rows.push(ScenarioMethod::pointer(format!("{}/{}",method.id,operation)));}
                    // Providers explicitly expose rotatable pre-commit drafts.
                    if let Some(points)=self.0.scenario_points(&full){
                        if self.0.draft_rotation_bounds(&points,&full).is_some(){rows.push(ScenarioMethod::pointer(format!("{}/rotate-draft",method.id)));}
                    }
                }else if self.0.capture_flow(&full).steps().len()>1{
                    for operation in ["cancel-partial","back-and-recapture-partial"]{
                        rows.push(ScenarioMethod::pointer(format!("{}/{}",method.id,operation)));
                    }
                }
            }
            if !acceptance_added&&modes.iter().all(|m|*m==0){
                let full=resolve_parameters(&self.parameters_for(InteractionProfile::Normal),&settings)?;
                if let Some(points)=self.0.scenario_points(&full){
                    if self.scenario_acceptance_point(&self.0.build(&points,&full)?)?.is_some(){
                        rows.push(ScenarioMethod::pointer(format!("{}/outside-acceptance",method.id)));
                        acceptance_added=true;
                    }
                }
            }
            rows.push(method);
        }
        Ok(rows)
    }
    fn scenarios(&self)->Result<Vec<ToolScenario>>{
        let mut cases=vec![];
        let mut acceptance_added=false;
        for (method,settings,modes) in self.scenario_variants()?{
            let full=resolve_parameters(&self.parameters_for(InteractionProfile::Normal),&settings)?;
            let Some(points)=self.0.scenario_points(&full)else{continue;};
            let captures=self.0.capture_flow(&full).steps();
            if points.len()!=captures.iter().map(|c|c.arity()).sum::<usize>(){return Err(format!("invalid scenario point count: {}",method.id).into());}
            let expected=self.0.build(&points,&full)?;
            let acceptance=if !acceptance_added&&modes.iter().all(|m|*m==0){self.scenario_acceptance_point(&expected)?}else{None};
            if acceptance.is_some(){acceptance_added=true;}
            let linked=!self.0.shows_references()&&self.0.linked_reference_type().is_some();
            let flow=self.0.capture_flow(&full);
            let committed_objects=1+(if linked{1}else{0})+if (self.0.shows_references()||linked)&&flow.defining_point.is_some(){flow.bindings().len()}else{0};
            for device in &method.devices{
                let fixture_device=if self.0.scenario_position_only(){"mouse"}else{device.as_str()};
                let mut steps=vec![ScenarioStep::Action{tool:None,input:json!({"settings":settings})}];
                let mut i=0;
                for (capture,mode) in captures.iter().zip(&modes){
                    let a=points[i];
                    match capture{
                        Capture::Point=>steps.push(scenario_gesture(fixture_device,&[a])),
                        Capture::Endpoints if *mode!=0=>{
                            let b=points[i+1];
                            steps.push(scenario_gesture(fixture_device,&[a]));
                            steps.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(0),pending:Some(true),..Default::default()}));
                            if *mode==1{steps.push(scenario_gesture(fixture_device,&[b]));}
                            else{steps.push(scenario_gesture(fixture_device,&[a,b]));}
                        }
                        _=>steps.push(scenario_gesture(fixture_device,&[a,points[i+1]])),
                    }
                    i+=capture.arity();
                }
                if self.0.confirm_required(&full){
                    if modes.iter().all(|m|*m==0){
                        let mut canceled=steps.clone();
                        canceled.push(ScenarioStep::Action{tool:None,input:json!({"construction":Command::Cancel})});
                        canceled.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(0),pending:Some(false),..Default::default()}));
                        cases.push(ToolScenario{method:format!("{}/cancel-draft",method.id),device:device.clone(),steps:canceled});
                        let mut back=steps.clone();
                        back.push(ScenarioStep::Action{tool:None,input:json!({"construction":Command::Back})});
                        back.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(0),..Default::default()}));
                        let n=captures.last().ok_or("empty construction")?.arity();
                        back.push(scenario_gesture(fixture_device,&points[points.len()-n..]));
                        back.push(ScenarioStep::Confirm);
                        back.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(committed_objects),payload:Some(expected.payload.clone()),transform:Some(expected.transform),pending:Some(false),..Default::default()}));
                        cases.push(ToolScenario{method:format!("{}/back-and-recapture",method.id),device:device.clone(),steps:back});
                        if let Some(bounds)=self.0.draft_rotation_bounds(&points,&full){
                            let frame=SelectionFrame{bounds,transform:Transform::default()};
                            let a=frame.rotation_handle(Viewport::default());let pivot=frame.pivot();
                            let b=Point::new(pivot.x-(a.y-pivot.y),pivot.y+(a.x-pivot.x));
                            let angle=Transform::angle_between(pivot,a,b).ok_or("invalid scenario rotation")?;
                            let mut rotate=steps.clone();
                            rotate.push(scenario_gesture(fixture_device,&[a,b]));
                            rotate.push(ScenarioStep::Confirm);
                            rotate.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(committed_objects),payload:Some(expected.payload.clone()),transform:Some(expected.transform.then(Transform::rotation_about(pivot,angle))),pending:Some(false),..Default::default()}));
                            cases.push(ToolScenario{method:format!("{}/rotate-draft",method.id),device:device.clone(),steps:rotate});
                        }
                    }
                    steps.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(0),pending:Some(true),..Default::default()}));
                    steps.push(ScenarioStep::Confirm);
                }
                // Non-confirming multi-stage tools (e.g. Bézier and rotated
                // shapes) must also be reversible before the final gesture.
                if !self.0.confirm_required(&full)&&captures.len()>1&&modes.iter().all(|m|*m==0){
                    let first=steps[..2].to_vec();
                    let pending=ScenarioStep::Expect(ScenarioExpectation{objects:Some(0),pending:Some(true),..Default::default()});
                    let cleared=ScenarioStep::Expect(ScenarioExpectation{objects:Some(0),pending:Some(false),..Default::default()});
                    let mut canceled=first.clone();
                    canceled.push(pending.clone());
                    canceled.push(ScenarioStep::Action{tool:None,input:json!({"construction":Command::Cancel})});
                    canceled.push(cleared.clone());
                    cases.push(ToolScenario{method:format!("{}/cancel-partial",method.id),device:device.clone(),steps:canceled});
                    let mut back=first;
                    back.push(pending);
                    back.push(ScenarioStep::Action{tool:None,input:json!({"construction":Command::Back})});
                    back.push(cleared);
                    back.extend(steps[1..].iter().cloned());
                    back.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(committed_objects),payload:Some(expected.payload.clone()),transform:Some(expected.transform),pending:Some(false),..Default::default()}));
                    cases.push(ToolScenario{method:format!("{}/back-and-recapture-partial",method.id),device:device.clone(),steps:back});
                }
                steps.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(committed_objects),object_type:Some(self.0.object().id().into()),construction:Some(settings.clone()),payload:Some(expected.payload.clone()),transform:Some(expected.transform),pending:Some(false),..Default::default()}));
                if let Some(at)=acceptance{
                    let mut accept=steps.clone();
                    accept.push(ScenarioStep::Expect(ScenarioExpectation{selection:Some(1),..Default::default()}));
                    accept.push(scenario_gesture(fixture_device,&[at]));
                    accept.push(ScenarioStep::Expect(ScenarioExpectation{objects:Some(committed_objects),selection:Some(0),pending:Some(false),payload:Some(expected.payload.clone()),transform:Some(expected.transform),..Default::default()}));
                    cases.push(ToolScenario{method:format!("{}/outside-acceptance",method.id),device:device.clone(),steps:accept});
                }
                cases.push(ToolScenario{method:method.id.clone(),device:device.clone(),steps});
            }
        }
        Ok(cases)
    }
    fn has_menu(&self)->bool{true}
    fn parameter_panel(&self,ctx:&ToolRead<'_>)->Result<Option<ParameterPanel>>{
        let (parameters,style)=self.panel_spec(ctx);
        let Some(mut panel)=ParameterPanel::new(parameters,&style)?else{return Ok(None);};
        // A draw method may project its inputs rather than retaining
        // their exact feature positions. Do not promise attachment there.
        if !self.can_attach(&panel.values){panel.parameters.retain(|p|p.key!="lock_snaps");}
        let representations=self.0.representations();
        let icons=self.0.representation_icons();
        if !icons.is_empty()&&icons.len()==representations.len(){
            let spec=self.0.construction_parameters();
            for ((label,settings),icon) in representations.into_iter().zip(icons){
                let settings=resolve_parameters(&spec,&settings)?;
                let selected=spec.iter().all(|p|panel.values[p.key]==settings[p.key]);
                panel.construction_modes.push(ConstructionMode{label,settings,icon,selected});
            }
            // The mode strip replaces the underlying representation controls.
            // Keep their values and descriptors available to other clients.
        }
        Ok(Some(panel))
    }
    fn menu(&self,ctx:&ToolRead<'_>)->Result<Option<ToolMenu>>{
        let (parameters,style)=self.panel_spec(ctx);
        let mut choices=parameter_choices(&parameters,&style)?;
        if points(ctx)?.is_empty(){
            for &id in ctx.selection{if let Some(o)=editable(ctx,id){if self.editable_target(ctx,o)?{
                let source=ctx.document.object(geometry_edit_target(ctx.contributions,ctx.document,id)?).ok_or("missing geometry target")?;
                for handle in visible_binding_handles(source){choices.push(MenuChoice{label:format!("Unlock {handle}"),input:json!({"construction":Command::Unlock{id,handle:handle.clone()}})});}
                // Representation conversion remains owned by the active
                // shape provider; removing a binding is generic.
                if o.type_id==self.0.object().id(){
                    for (label,method) in self.0.representations(){let method=resolve_parameters(&self.0.construction_parameters(),&method)?;if o.construction.as_ref()!=Some(&method){choices.push(MenuChoice{label:format!("Convert selected {}: {}",self.0.label(),label),input:json!({"construction":Command::Convert{id,method}})});}}
                }
            }}}}
        choices.push(MenuChoice{label:"Cancel pending construction / selection".into(),input:json!({"construction":Command::Cancel})});
        Ok(Some(ToolMenu{title:format!("{} construction",self.0.label()),choices}))
    }
    fn interaction_status(&self,ctx:&ToolRead<'_>)->Result<Option<InteractionStatus>>{
        let points=points(ctx)?;
        if points.is_empty() && ctx.selection.len()==1 {
            if let Some(selected)=ctx.selection.first().and_then(|id|editable(ctx,*id)){
                if (self.0.shows_references()&&self.pending_reference(ctx)?.is_some())
                    ||(!self.0.shows_references()&&self.editable_target(ctx,selected)?){
                    let attached=selected.intersection.is_some();
                    let axis=has_attached_axis(selected);
                    let direction=if selected.construction.as_ref().is_some_and(|m|m.get("attached_direction").is_some()){
                        let source=ctx.document.object(geometry_edit_target(ctx.contributions,ctx.document,selected.id)?).ok_or("missing geometry target")?;
                        DirectionBinding::of(source)?
                    }else{None};
                    let hint=if direction.as_ref().is_some_and(|d|d.through_point){"Drag the through point or adjust the length"}
                        else if direction.is_some(){"Drag the contact along the guide or adjust the length"}
                        else if axis{"Follows the base segment"}
                        else if attached{"Follows both guides"}
                        else if !self.places_point(){"Adjust the shape or tap away to finish"}
                        else if selected.geometry_bindings.values().any(|b|!b.feature.coordinate.is_null()){"Drag along the guide, or tap away to finish"}
                        else{"Drag the point to adjust it, or tap away to finish"};
                    return Ok(Some(InteractionStatus{hint:hint.into(),pending:false,
                        cancel:None,back:None,confirm:None,
                        secondary:if let Some(direction)=direction{Some(MenuChoice{label:if direction.through_point{"Detach direction".into()}else{"Detach from curve".into()},
                            input:json!({"construction":Command::Unlock{id:selected.id,handle:direction.source_key().to_owned()}})})}
                            else if axis{Some(MenuChoice{label:"Detach base".into(),
                            input:json!({"construction":Command::Unlock{id:selected.id,handle:BASE_HANDLE.into()}})})}
                            else{attached.then(||MenuChoice{label:"Detach".into(),
                                input:json!({"construction":Command::DetachIntersection{id:selected.id}})})},
                        accept_adjustment:Some(json!({"construction":Command::Accept}))}));
                }
            }
        }
        let anchors=captured_anchors(ctx.settings)?;
        if points.len()==2&&borrowed_baseline(&anchors).is_some(){
            let settings=self.settings_for(ctx.settings,ctx.profile)?;
            return Ok(Some(InteractionStatus{hint:self.0.capture_flow(&settings).baseline_hint().into(),
                pending:true,cancel:Some(json!({"construction":Command::Cancel})),
                back:Some(json!({"construction":Command::Back})),confirm:None,accept_adjustment:None,
                secondary:Some(MenuChoice{label:"Position only".into(),
                    input:json!({"construction":Command::PositionOnly})})}));
        }
        let mut offset=0;
        let captures=self.captures(ctx.settings,ctx.profile)?;
        for (step,capture) in captures.iter().enumerate(){
            let end=offset+capture.arity();
            if points.len()<end{
                let hint=if *capture==Capture::Endpoints&&points.len()>offset{
                        if self.0.capture_flow(&self.settings_for(ctx.settings,ctx.profile)?).baseline_mode()==Some(BaselineReuse::Direction)&&ctx.settings["position_only"]!=true{
                            "Draw the first direction or tap a guide through this point"
                        }else if let Some((pointer,_,_))=self.0.capture_flow(&self.settings_for(ctx.settings,ctx.profile)?).curve_direction{
                            if pointer.through_point(){"Tap the through point · drag to set length or side"}else{"Tap or drag to set the length"}
                        }else{"Tap the second point"}
                    }else{
                    self.0.capture_hint(step,&self.settings_for(ctx.settings,ctx.profile)?).unwrap_or(match capture{
                        Capture::Point=>"Tap to place a point",Capture::Endpoints=>"Drag between endpoints or tap each one",Capture::Tangent=>"Drag from the anchor along the tangent"
                    })
                };
                let pending=!points.is_empty();
                let hint=if captures.len()>1{format!("Step {} of {} · {}",step+1,captures.len(),hint)}else{hint.into()};
                return Ok(Some(InteractionStatus{hint,pending,
                    cancel:pending.then(||json!({"construction":Command::Cancel})),
                    back:pending.then(||json!({"construction":Command::Back})),confirm:None,accept_adjustment:None,secondary:None}));
            }
            offset=end;
        }
        if !points.is_empty()&&self.needs_confirm(ctx.settings,ctx.profile)?{
            let valid=self.shape(&points,ctx.settings,ctx.profile).is_ok();
            let hint=if valid{"Adjust draft · Done to confirm"}
                else if self.draft_controls(&points,ctx,self.draft_transform(ctx.settings))?.is_empty(){"Invalid draft · Go Back and place the points again"}
                else{"Invalid draft · Move a handle or go Back"};
            return Ok(Some(InteractionStatus{hint:hint.into(),pending:true,
                cancel:Some(json!({"construction":Command::Cancel})),back:Some(json!({"construction":Command::Back})),
                confirm:valid.then(||json!({"construction":Command::Confirm})),
                accept_adjustment:valid.then(||json!({"construction":Command::ConfirmAndAccept})),secondary:None}));
        }
        Ok(None)
    }
    fn selection_pivot_frame(&self,ctx:&ToolRead<'_>)->Result<Option<SelectionFrame>>{
        if self.0.shows_references()||!points(ctx)?.is_empty()||ctx.selection.len()!=1{return Ok(None);}
        let Some(o)=ctx.selection.iter().find_map(|id|editable(ctx,*id))else{return Ok(None);};
        if !self.editable_target(ctx,o)?{return Ok(None);}
        object_frame(ctx,o)
    }
    fn touch_target(&self,ctx:&ToolRead<'_>,at:Point)->Result<bool>{
        let p=points(ctx)?;
        if p.is_empty(){
            if let Some(o)=self.pending_reference(ctx)?{
                return Ok(nearest_geometry_handle(ctx,o,&handle_positions(ctx,o)?,at).is_some());
            }
        }
        let t=self.draft_transform(ctx.settings);
        Ok(self.rotation_frame(&p,ctx,t)?.is_some_and(|f|dist(at,f.rotation_handle(ctx.view))<=ctx.control_tolerance(8.))
            ||draft_control_at_with_precision(&self.draft_controls(&p,ctx,t)?,at,ctx.view,ctx.input_precision).is_some())
    }
    fn pointer_hover(&self,ctx:&ToolRead<'_>,sample:PointerSample,out:&mut Vec<Primitive>)->Result<()>{
        // Hover uses the same document-space semantic query and tolerance
        // as capture. Selected edit controls take precedence over capture.
        let prior=points(ctx)?;
        if prior.is_empty(){
            if let Some(o)=self.pending_reference(ctx)?{
                let handles=handle_positions(ctx,o)?;
                if let Some((_,at))=nearest_geometry_handle(ctx,o,&handles,sample.position){
                    if !self.places_point()||!ctx.draw_point_link_hover(sample.position,out)?{
                        SnapHit{point:at,distance:dist(at,sample.position),kind:SnapKind::Anchor}.draw(ctx.view,out);
                    }
                }
                return Ok(());
            }
        }
        if prior.is_empty()&&!self.0.shows_references(){
            for &id in ctx.selection{
                if let Some(o)=editable(ctx,id){
                    if !self.editable_target(ctx,o)?{continue;}
                    let handles=handle_positions(ctx,o)?;
                    if let Some((_,at))=handles.iter().filter_map(|h|h.contact_with_precision(o.transform,sample.position,ctx.view,ctx.input_precision)).min_by(|a,b|a.0.total_cmp(&b.0)){
                        SnapHit{point:at,distance:dist(at,sample.position),kind:SnapKind::Anchor}.draw(ctx.view,out);
                        return Ok(());
                    }
                }
            }
        }
        if prior.is_empty()&&self.places_point(){
            if ctx.draw_point_link_hover(sample.position,out)?{return Ok(());}
            // The input resolver owns snap priority, locked intersections, reuse,
            // and the precise landing position. Hover is not a second solver.
            let screen_sample=PointerSample{position:ctx.view.to_screen(sample.position),..sample};
            let samples=[screen_sample];
            match self.capture(ctx,&samples,prior)?{
                Command::Capture{snap:Some(hit),..}|Command::ReusePoint{snap:Some(hit),..}=>ctx.draw_snap_marker(hit,out)?,
                Command::Capture{points,..}=>{if let Some(&at)=points.first(){draw_capture_cross(at,ctx.view,Color(25,95,190),6.,false,out);}},
                _=>{}
            }
            return Ok(());
        }
        let settings=self.settings_for(ctx.settings,ctx.profile)?;
        let tolerance=settings["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance())/ctx.view.scale;
        let paper=self.paper_mode(&settings);
        if let Some((direction,_,_))=self.0.capture_flow(&settings).curve_direction.filter(|_|prior.len()<2){
            let screen=PointerSample{position:ctx.view.to_screen(sample.position),..sample};
            if let Some(command)=self.direction_capture(ctx,&[screen],&prior,&settings,direction,true)?{
                if let Command::Capture{points,snap,anchors,..}=command{
                    draw_direction_source(ctx,&anchors,out)?;
                    self.draw_capture_guides(&points,ctx,out)?;
                    if let Some(hit)=snap{ctx.draw_snap_marker(hit,out)?;}
                }
            }
            return Ok(());
        }
        if self.0.capture_flow(&settings).baseline_mode().is_some()&&prior.len()<self.count(ctx.settings,ctx.profile)?{
            let screen=PointerSample{position:ctx.view.to_screen(sample.position),..sample};
            if prior.is_empty()&&!self.0.shows_references()&&self.selected_adjustment_accepts(ctx,&[screen])?{return Ok(());}
            let was_borrowed=borrowed_baseline(&captured_anchors(ctx.settings)?).is_some();
            if let Command::Capture{points,snap,anchors,..}=self.capture(ctx,&[screen],prior.clone())?{
                if borrowed_baseline(&anchors).is_some(){
                    if !was_borrowed{draw_borrowed_baseline(ctx,&anchors,out)?;}
                    if was_borrowed&&points.len()==self.count(ctx.settings,ctx.profile)?{
                        if let Ok(shape)=self.shape(&points,ctx.settings,ctx.profile){
                            self.draw_capture_guides(&points,ctx,out)?;
                            present_details(self.0.object(),PresentationSubject{schema:1,payload:&shape.payload,
                                transform:shape.transform},ctx,self.radians(ctx.settings),out)?;
                        }
                    }
                    if let Some(hit)=snap{ctx.draw_snap_marker(hit,out)?;}
                    return Ok(());
                }
            }
        }
        if self.0.shows_references()&&prior.is_empty(){
            if let Some(id)=ctx.nearest_editable_reference(sample.position,8./ctx.view.scale)?{
                if let Some(o)=editable(ctx,id){highlight_reference(ctx,o,Color(61,155,205),2.5,out)?;}
            }
        }
        // Capture candidates remain separate from the reference highlight.
        if tolerance>0.{if let Some(m)=capture_match(ctx,sample.position,tolerance,paper,false)?{ctx.draw_snap_marker(m.hit,out)?;}}
        Ok(())
    }
    fn overlay(&self,ctx:&ToolRead<'_>,out:&mut Vec<Primitive>)->Result<()>{
        let points=points(ctx)?;
        let complete=!points.is_empty()&&points.len()==self.count(ctx.settings,ctx.profile)?&&self.needs_confirm(ctx.settings,ctx.profile)?;
        if self.profile(ctx.profile).is_construction()&&!complete{ctx.reference_overlay(out)?;}
        if points.is_empty(){
            let pending=self.pending_reference(ctx)?.map(|o|o.id);
            for &id in ctx.selection{
                if self.0.shows_references()&&pending!=Some(id){continue;}
                if let Some(o)=editable(ctx,id){
                    if !self.editable_target(ctx,o)?{continue;}
                    adjustment_overlay(ctx,id,out)?;
                    if self.profile(ctx.profile).is_construction(){if let Some(p)=provider(ctx,o){present_details(p,PresentationSubject{schema:o.schema,payload:&o.payload,transform:o.transform},ctx,self.radians(ctx.settings),out)?;}}
                }
            }
        }else if complete{
            let p=self.preview(ctx,&json!({"construction":Command::Capture{points,snap:None,anchors:Vec::new(),intersection:None}}))?;
            for (t,paths) in p.groups{for primitive in paths{if let Primitive::Path{commands,fill,stroke}=primitive{out.push(Primitive::Path{commands:commands.iter().map(|p|p.transformed(t)).collect(),fill,stroke});}}}
            out.extend(p.paths);
        }else{
            let anchors=captured_anchors(ctx.settings)?;
            draw_borrowed_baseline(ctx,&anchors,out)?;
            if self.0.capture_flow(&self.settings_for(ctx.settings,ctx.profile)?).curve_direction.is_some(){
                draw_direction_source(ctx,&anchors,out)?;
            }
            self.draw_capture_guides(&points,ctx,out)?;
        }
        Ok(())
    }
    fn context_menu(&self,_ctx:&ToolRead<'_>,_at:Point)->Result<Option<ToolMenu>>{Ok(None)}
    fn diagnostic_action(&self,input:&Value)->bool{
        // Construction commands are pure document/editor operations. Reject
        // unknown fields at the envelope rather than treating them as actions.
        let Some(fields)=input.as_object()else{return false;};
        if fields.len()!=1{return false;}
        if let Some(command)=fields.get("construction"){
            return serde_json::from_value::<Command>(command.clone()).is_ok();
        }
        // Settings are validated against the contributing shape's descriptors
        // during apply; this action cannot load a resource or run host code.
        fields.get("settings").is_some_and(Value::is_object)
    }
    fn apply(&self,ctx:&mut ToolContext<'_>,input:Value)->Result<()>{
        if let Some(settings)=input.get("settings"){
            if let Some(key)=settings.get("snap_to_paper").and_then(Value::as_str){
                let mode=paper::PaperSnap::from_key(key);
                if !ctx.paper_grid.pattern.available_snaps().contains(&mode){
                    return Err("paper pattern does not support this snap mode".into());
                }
            }
            let old=self.settings_for(ctx.settings,ctx.profile)?;
            let spec=self.parameters_for(ctx.profile);
            let overrides=update_parameter_overrides(&spec,ctx.settings.get("style").unwrap_or(&Value::Null),settings)?;
            let style=resolve_parameters(&spec,&overrides)?;
            let mode_changed=self.0.construction_parameters().iter().any(|p|old[p.key]!=style[p.key]);
            if mode_changed&&self.pending_reference(&ctx.read())?.is_some(){
                // Switching construction methods accepts the previous result;
                // it does not swallow the first source pick of the new method.
                ctx.selection.clear();
                if let Some(s)=ctx.settings.as_object_mut(){s.remove("edit_reference");s.remove("adjust_reference");}
            }
            if ctx.settings.is_null(){*ctx.settings=json!({});}
            if mode_changed{ctx.settings.as_object_mut().unwrap().remove("position_only");ctx.settings.as_object_mut().unwrap().remove("points");ctx.settings.as_object_mut().unwrap().remove("draft_transform");ctx.settings.as_object_mut().unwrap().remove("anchors");}
            if style["lock_snaps"].as_bool()==Some(false){
                let mut anchors=captured_anchors(ctx.settings)?;
                let explicit_baseline=borrowed_baseline(&anchors).is_some();
                let direction=self.0.capture_flow(&style).curve_direction.is_some();
                anchors.retain(|(slot,_)|explicit_baseline&&*slot<2||direction&&*slot==0);
                ctx.settings["anchors"]=serde_json::to_value(anchors)?;
            }
            ctx.settings["style"]=overrides;
            return Ok(());
        }
        if let Some(command)=input.get("construction"){
            match serde_json::from_value::<Command>(command.clone())?{
                Command::Unlock{id,handle}=>{
                    {
                        let read=ctx.read();
                        let Some(o)=editable(&read,id)else{return Err("not a selected compatible object".into());};
                        if !points(&read)?.is_empty()||!read.selection.contains(&id)||!self.editable_target(&read,o)?{return Err("not a selected compatible object".into());}
                    }
                    detach_geometry_handle(ctx,id,&handle)
                }
                Command::DetachIntersection{id}=>{
                    let read=ctx.read();
                    let point=editable(&read,id).ok_or("select an attached point")?;
                    if !self.places_point()||read.selection.len()!=1||!read.selection.contains(&id)
                        ||!points(&read)?.is_empty()||!self.editable_target(&read,point)?
                        ||point.intersection.is_none(){
                        return Err("select an attached point".into());
                    }
                    ctx.document.unbind_intersection(id)?;
                    Ok(())
                }
                Command::Convert{id,method}=>{
                    if !points(&ctx.read())?.is_empty()||!ctx.selection.contains(&id)||!ctx.document.objects().iter().any(|o|o.id==id&&o.type_id==self.0.object().id()){return Err("not a selected compatible object".into());}
                    let spec=self.0.construction_parameters();let method=resolve_parameters(&spec,&method)?;
                    if !self.0.representations().into_iter().any(|(_,m)|resolve_parameters(&spec,&m).ok().as_ref()==Some(&method)){return Err("unsupported representation".into());}
                    let target=geometry_edit_target(ctx.contributions,ctx.document,id)?;
                    ctx.document.set_construction(target,method)
                }
                Command::RotateDraft{transform}=>{
                    let p=points(&ctx.read())?;if !self.needs_confirm(ctx.settings,ctx.profile)?||self.rotation_frame(&p,&ctx.read(),transform)?.is_none()||transform.inverse().is_none(){return Err("invalid draft rotation".into());}
                    ctx.settings["draft_transform"]=serde_json::to_value(transform)?;ctx.settings.as_object_mut().unwrap().remove("anchors");Ok(())
                }
                variant @ (Command::Confirm|Command::ConfirmAndAccept)=>{
                    let p=points(&ctx.read())?;
                    if !self.needs_confirm(ctx.settings,ctx.profile)?||p.len()!=self.count(ctx.settings,ctx.profile)?{
                        return Err("no complete draft".into());
                    }
                    let shape=self.shape(&p,ctx.settings,ctx.profile)?;
                    let anchors=captured_anchors(ctx.settings)?;
                    self.insert(ctx,shape,true,!ctx.quick_draw&&matches!(variant,Command::Confirm),anchors,None)
                }
                Command::Accept|Command::Cancel=>{if let Some(s)=ctx.settings.as_object_mut(){s.remove("points");s.remove("draft_transform");s.remove("anchors");s.remove("position_only");s.remove("edit_reference");s.remove("adjust_reference");}ctx.selection.clear();Ok(())}
                Command::PositionOnly=>{
                    let settings=self.settings_for(ctx.settings,ctx.profile)?;
                    let mut prior=points(&ctx.read())?;
                    let mut anchors=captured_anchors(ctx.settings)?;
                    if self.0.capture_flow(&settings).baseline_mode().is_none()||prior.len()!=2||borrowed_baseline(&anchors).is_none(){
                        return Err("no borrowed baseline".into());
                    }
                    prior.truncate(1);
                    anchors.retain(|(index,_)|*index==0);
                    ctx.settings["points"]=serde_json::to_value(prior)?;
                    ctx.settings["anchors"]=serde_json::to_value(anchors)?;
                    ctx.settings["position_only"]=json!(true);
                    Ok(())
                }
                Command::Back=>{
                    let mut prior=points(&ctx.read())?;
                    let mut offset=0;
                    for capture in self.captures(ctx.settings,ctx.profile)?{
                        let end=offset+capture.arity();
                        if prior.len()<=end{prior.truncate(offset);break;}
                        offset=end;
                    }
                    let mut anchors=captured_anchors(ctx.settings)?;anchors.retain(|(index,_)|*index<prior.len());
                    if let Some(s)=ctx.settings.as_object_mut(){
                        if prior.is_empty(){s.remove("points");s.remove("draft_transform");s.remove("anchors");s.remove("position_only");}else{s.insert("points".into(),serde_json::to_value(prior)?);s.insert("anchors".into(),serde_json::to_value(anchors)?);}
                    }
                    Ok(())
                }
                Command::ReusePoint{id,..}=>{
                    let o=ctx.document.editable_object(id).ok_or("point not editable")?;
                    if o.type_id!=self.0.object().id()||self.0.object().geometry().and_then(|g|g.independent_point_handle()).is_none(){return Err("not a reusable point".into());}
                    ctx.selection.clear();if !ctx.quick_draw{ctx.selection.insert(id);}
                    if let Some(s)=ctx.settings.as_object_mut(){s.remove("edit_reference");s.remove("adjust_reference");}
                    if !ctx.quick_draw{
                        if ctx.settings.is_null(){*ctx.settings=json!({});}
                        ctx.settings["adjust_reference"]=json!(id);
                    }
                    Ok(())
                }
                Command::Select{id}|Command::Remove{id}=>{
                    {
                        let read=ctx.read();
                        let Some(o)=editable(&read,id)else{return Err("not an editable reference".into());};
                        if !self.0.shows_references()||!is_editable_reference(&read,o)?{return Err("not an editable reference".into());}
                    }
                    if matches!(serde_json::from_value::<Command>(command.clone())?,Command::Remove{..}){ctx.document.remove(id)?;ctx.selection.clear();if let Some(s)=ctx.settings.as_object_mut(){s.remove("edit_reference");s.remove("adjust_reference");}}
                    else{
                        ctx.selection.clear();ctx.selection.insert(id);
                        if ctx.settings.is_null(){*ctx.settings=json!({});}
                        ctx.settings.as_object_mut().unwrap().remove("adjust_reference");
                        ctx.settings["edit_reference"]=json!(id);
                    }
                    Ok(())
                }
                Command::Adjust{edit,..}=>{
                    {
                        let read=ctx.read();
                        let Some(o)=editable(&read,edit.id)else{return Err("wrong adjustment type".into());};
                        if !self.editable_target(&read,o)?{return Err("wrong adjustment type".into());}
                    }
                    apply_adjustment(ctx,&edit)
                }
                Command::Capture{points,anchors,intersection,..}=>{
                    if points.len()>self.count(ctx.settings,ctx.profile)?||points.is_empty()||!points.iter().copied().all(finite){return Err("invalid capture".into());}
                    if points.len()==self.count(ctx.settings,ctx.profile)?&&!self.needs_confirm(ctx.settings,ctx.profile)?{let shape=self.shape(&points,ctx.settings,ctx.profile)?;self.insert(ctx,shape,true,!ctx.quick_draw,anchors,intersection)}
                    else{if ctx.settings.is_null(){*ctx.settings=json!({});}ctx.settings["points"]=serde_json::to_value(points)?;ctx.settings["anchors"]=serde_json::to_value(anchors)?;ctx.settings.as_object_mut().unwrap().remove("edit_reference");ctx.selection.clear();Ok(())}
                }
            }
        }else{
            // Programmatic insertion uses the exact same object codec.
            let shape=if input.get("payload").is_some()&&input.get("transform").is_some(){serde_json::from_value(input)?}else{ObjectDraft::local(input)};
            self.insert(ctx,shape,false,false,Vec::new(),None)
        }
    }
}

impl<S:Construction> GestureTool for ConstructionTool<S>{
    fn input(&self,samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<Option<Value>>{
        let prior=points(ctx)?;
        if prior.len()==self.count(ctx.settings,ctx.profile)?&&self.needs_confirm(ctx.settings,ctx.profile)?{
            let(a,b)=gesture_points(samples,ctx)?;let t=self.draft_transform(ctx.settings);
            if let Some(frame)=self.rotation_frame(&prior,ctx,t)?{if dist(a,frame.rotation_handle(ctx.view))<=ctx.control_tolerance(8.){
                let pivot=frame.pivot();let angle=snapped_rotation(ctx,frame,a,b,None,&self.settings_for(ctx.settings,ctx.profile)?)?;
                return Ok(Some(json!({"construction":Command::RotateDraft{transform:t.then(Transform::rotation_about(pivot,angle))}})));
            }}
            let controls=self.draft_controls(&prior,ctx,t)?;
            // A completed draft can be accepted with a tap away from its
            // adjustment affordances, without requiring the confirm button.
            if self.profile(ctx.profile).is_construction()&&is_tap(samples,8.*ctx.input_precision)
                &&draft_control_at_with_precision(&controls,a,ctx.view,ctx.input_precision).is_none()
                &&self.shape(&prior,ctx.settings,ctx.profile).is_ok(){
                return Ok(Some(json!({"construction":Command::Confirm})));
            }
            let mut snap=None;
            let next=if let Some((control,anchor))=draft_control_at_with_precision(&controls,a,ctx.view,ctx.input_precision){
                if let Some(mut motion)=control.command(Transform::default(),anchor,a,b,ctx.view){
                    match (control.gesture,control.target){
                        (ControlGesture::DragAlong{axis},ControlTarget::Segment{end})=>{
                            let shift=Transform::translation(motion);
                            let tolerance=self.settings_for(ctx.settings,ctx.profile)?["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance())/ctx.view.scale;
                            if let Some((correction,hit))=if tolerance>0.{ctx.snap_segment_along(shift.apply(control.position),shift.apply(end),axis,tolerance)?}else{None}{
                                motion=Point::new(motion.x+correction.x,motion.y+correction.y);snap=Some(hit);
                            }
                        }
                        (ControlGesture::Drag,_)=>{
                            let target=Point::new(anchor.x+motion.x,anchor.y+motion.y);
                            let tolerance=self.settings_for(ctx.settings,ctx.profile)?["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance())/ctx.view.scale;
                            snap=if tolerance>0.{ctx.snap_hit(target,tolerance)?}else{None};
                            if let Some(hit)=snap{motion=delta(anchor,hit.point);}
                        }
                        _=>{}
                    }
                    {let inv=t.inverse().ok_or("invalid draft transform")?;let local=delta(inv.apply(Point::new(0.,0.)),inv.apply(motion));self.0.edit_draft(&prior,&control.key,local,&self.settings_for(ctx.settings,ctx.profile)?)?}
                }else{return Ok(None);}
            }else{return Ok(None);};
            if next==prior{return Ok(None);}
            let mut anchors=captured_anchors(ctx.settings)?;
            anchors.retain(|(index,_)|prior.get(*index)==next.get(*index)&&next.get(*index).is_some());
            return Ok(Some(json!({"construction":Command::Capture{points:next,snap,anchors,intersection:None}})));
        }
        let settings=self.settings_for(ctx.settings,ctx.profile)?;
        let direction=self.0.capture_flow(&settings).curve_direction.filter(|_|prior.len()<2);
        // Resolve the whole gesture from its initial contact. A pending
        // reference can be adjusted or accepted, but this gesture must
        // never start a second construction (even if it is a drag).
        if prior.is_empty(){
            if let Some(o)=self.pending_reference(ctx)?{
                let (a,b)=gesture_points(samples,ctx)?;
                let command=match adjustment_with_feedback_mode(ctx,a,b,Some(&o.type_id),self.0.snap_translation_anchors(),
                    settings["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance()))?{
                    Some((edit,feedback))=>Command::Adjust{edit,feedback},
                    None=>Command::Accept,
                };
                return Ok(Some(json!({"construction":command})));
            }
        }
        // The first step in an explicit two-tap method picks a source.
        if let Some((pointer,_,_))=direction.filter(|(pointer,_,_)|pointer.through_point()){
            return Ok(self.direction_capture(ctx,samples,&prior,&settings,pointer,false)?.map(|command|json!({"construction":command})));
        }
        if prior.is_empty()&&!self.0.shows_references()&&self.selected_adjustment_accepts(ctx,samples)?{
            return Ok(Some(json!({"construction":Command::Accept})));
        }
        if prior.is_empty(){
            let (a,b)=gesture_points(samples,ctx)?;
            if !self.0.shows_references(){
                let only_type=Some(self.0.object().id());
                if let Some((edit,feedback))=adjustment_with_feedback_mode(ctx,a,b,only_type,self.0.snap_translation_anchors(),self.settings_for(ctx.settings,ctx.profile)?["geometry_snap_distance"].as_f64().unwrap_or(self.profile(ctx.profile).snap_distance()))?{return Ok(Some(json!({"construction":Command::Adjust{edit,feedback}})));}
            }
        }
        if let Some((pointer,_,_))=direction{
            return Ok(self.direction_capture(ctx,samples,&prior,&settings,pointer,false)?.map(|command|json!({"construction":command})));
        }
        Ok(Some(json!({"construction":self.capture(ctx,samples,prior)?})))
    }
    fn preview(&self,ctx:&ToolRead<'_>,input:&Value)->Result<GesturePreview>{
        let command:Command=serde_json::from_value(input["construction"].clone())?;
        let mut draft_transform=self.draft_transform(ctx.settings);
        let command=match command{Command::RotateDraft{transform}=>{draft_transform=transform;Command::Capture{points:points(ctx)?,snap:None,anchors:Vec::new(),intersection:None}},other=>other};
        let mut preview=GesturePreview::new(ctx.view);preview.replace_overlay=true;
        match command{
            Command::Adjust{edit,feedback}=>{
                let mut p=preview_adjustment_with_references(ctx,&edit,self.profile(ctx.profile).is_construction())?;
                feedback.draw(ctx.view,&mut p.paths);
                if self.profile(ctx.profile).is_construction(){if let Some(o)=ctx.document.objects().iter().find(|o|o.id==edit.id){
                    if let Some(provider)=provider(ctx,o){present_details(provider,PresentationSubject{schema:o.schema,payload:edit.payload.as_ref().unwrap_or(o.payload.as_ref()),transform:edit.transform},ctx,self.radians(ctx.settings),&mut p.paths)?;}
                }}return Ok(p);
            },
            Command::Accept|Command::Cancel=>{
                if self.profile(ctx.profile).is_construction(){ctx.reference_overlay(&mut preview.paths)?;}
            }
            Command::ReusePoint{snap,..}=>{
                if self.profile(ctx.profile).is_construction(){ctx.reference_overlay(&mut preview.paths)?;}
                if let Some(hit)=snap{ctx.draw_snap_marker(hit,&mut preview.paths)?;}
            }
            Command::Unlock{..}|Command::DetachIntersection{..}|Command::Convert{..}|Command::RotateDraft{..}|Command::Back|Command::PositionOnly|Command::Confirm|Command::ConfirmAndAccept|Command::Select{..}|Command::Remove{..}=>{},
            Command::Capture{points:proposed,snap,anchors,..}=>{
                let mut invalid_review=false;
                if proposed.len()==self.count(ctx.settings,ctx.profile)?{
                    // Invalid intermediate geometry (e.g. zero radius) still
                    // displays the construction guides and can be corrected.
                    if let Ok(mut shape)=self.shape(&proposed,ctx.settings,ctx.profile){
                        let inv=self.draft_transform(ctx.settings).inverse().ok_or("invalid draft transform")?;
                        shape.transform=shape.transform.then(inv).then(draft_transform);
                        let mut paths=vec![];
                        if let Some(reference)=reference_world_paths(self.0.object(),1,&shape.payload,shape.transform,ctx.view,ctx.screen_extent,0.65)?{
                            preview.paths.extend(reference);
                        }else{self.0.object().render(1,&shape.payload,&mut paths)?;}
                        if let Some(style)=self.outline(ctx.settings,ctx.profile)?{style.apply(&mut paths);}
                        preview.groups.push((shape.transform,paths));
                        if self.profile(ctx.profile).is_construction()||self.needs_confirm(ctx.settings,ctx.profile)?{present_details(self.0.object(),PresentationSubject{schema:1,payload:&shape.payload,transform:shape.transform},ctx,self.radians(ctx.settings),&mut preview.paths)?;}
                    }else{
                        invalid_review=self.needs_confirm(ctx.settings,ctx.profile)?&&points(ctx)?.len()==proposed.len();
                    }
                }
                if self.profile(ctx.profile).is_construction(){ctx.reference_overlay(&mut preview.paths)?;}
                draw_borrowed_baseline(ctx,&anchors,&mut preview.paths)?;
                if self.0.capture_flow(&self.settings_for(ctx.settings,ctx.profile)?).curve_direction.is_some(){
                    draw_direction_source(ctx,&anchors,&mut preview.paths)?;
                }
                let controls=self.draft_controls(&proposed,ctx,draft_transform)?;
                if let Some(frame)=self.rotation_frame(&proposed,ctx,draft_transform)?{frame.draw(ctx.view,&mut preview.paths);}
                if controls.is_empty(){if self.profile(ctx.profile).is_construction()||self.captures(ctx.settings,ctx.profile)?.len()>1{self.draw_capture_guides(&proposed,ctx,&mut preview.paths)?;}}else{draw_draft_controls(&controls,ctx.view,&mut preview.paths);}
                if invalid_review{
                    for (i,&p) in proposed.iter().enumerate(){
                        if proposed[..i].contains(&p){continue;}
                        draw_capture_cross(draft_transform.apply(p),ctx.view,Color(178,45,38),5.,true,&mut preview.paths);
                    }
                    let locations:Vec<_>=proposed.iter().map(|&p|draft_transform.apply(p)).collect();
                    crate::construction_ink::invalid_edges(&locations,ctx.view,&mut preview.paths);
                }
                if let Some(hit)=snap{ctx.draw_snap_marker(hit,&mut preview.paths)?;}
                else if self.places_point(){if let Some(&at)=proposed.first(){draw_capture_cross(at,ctx.view,Color(25,95,190),6.,false,&mut preview.paths);}}
            }
        }
        Ok(preview)
    }
}
pub fn gesture_points(samples:&[PointerSample],ctx:&ToolRead<'_>)->Result<(Point,Point)>{
    Ok((ctx.view.to_document(samples.first().ok_or("empty gesture")?.position),ctx.view.to_document(samples.last().ok_or("empty gesture")?.position)))
}
