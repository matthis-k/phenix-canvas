use canvas_core::{Document,Point,SemanticCommand,SemanticRecorder,SemanticRecording,Viewport,scenario_samples};

#[test]
fn semantic_diagnostic_roundtrip_preserves_pen_dynamics_and_history()->canvas_core::Result<()>{
    let initial=Document::default();
    let mut recorder=SemanticRecorder::new(initial.clone(),canvas_standard::contributions()?,"test-build".into())?;
    let samples=scenario_samples("pen",&[Point::new(10.123456789012345,20.),Point::new(110.,55.),Point::new(160.,31.)]);
    recorder.execute(SemanticCommand::Gesture{tool:canvas_ink::TOOL.into(),samples})?;
    assert_eq!(recorder.editor().document().objects().len(),1);
    recorder.execute(SemanticCommand::Undo)?;
    recorder.execute(SemanticCommand::Redo)?;
    recorder.execute(SemanticCommand::View{view:Viewport{offset:Point::new(20.,40.),scale:1.75,rotation:0.2}})?;
    let expected=recorder.editor().document().clone();
    let trace=recorder.finish();
    assert_eq!(trace.event_count(),4);
    let mut bytes=vec![];trace.write(&mut bytes)?;
    let imported=SemanticRecording::read(bytes.as_slice())?;
    assert!(imported.replay("different-build",canvas_standard::contributions()?).is_err());
    let replayed=imported.replay("test-build",canvas_standard::contributions()?)?;
    assert_eq!(replayed.document(),&expected);
    assert_eq!(initial,Document::default());
    let mut value:serde_json::Value=serde_json::from_slice(&bytes)?;
    value["events"][0]["revision"]=serde_json::json!(999);
    let bad=SemanticRecording::read(serde_json::to_vec(&value)?.as_slice())?;
    let err=bad.replay("test-build",canvas_standard::contributions()?).err().expect("expected divergence");
    assert!(err.to_string().contains("event 0"));
    value["events"][0]["sequence"]=serde_json::json!(1);
    assert!(SemanticRecording::read(serde_json::to_vec(&value)?.as_slice()).is_err());
    assert!(SemanticRecording::read(&bytes[..bytes.len()/2]).is_err());
    Ok(())
}
