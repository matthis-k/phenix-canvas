//! The shipped composition, independent of `PHENIX_CANVAS_TOOLS`.
use canvas_core::{run_tool_scenario, Document, Editor, Point, PointerSample, Primitive, Result, ScenarioStep};
use canvas_standard::{core_contributions, extended_contributions, CORE_TOOLS};
use canvas_stroke::{FINELINER, HIGHLIGHT, PEN, TYPE};
use serde_json::json;
use std::collections::BTreeSet;

fn core() -> Result<Editor> { Editor::new(Document::default(), core_contributions()?) }

fn wave(n: usize) -> Vec<PointerSample> {
    (0..n).map(|i| {
        let t = i as f64;
        PointerSample::new(Point::new(20. + t, 80. + 30. * (t / 15.).sin()), 0.5 + 0.4 * (t / 9.).sin())
    }).collect()
}

#[test]
fn only_core_tools_are_offered_and_every_scenario_passes() -> Result<()> {
    let composition = core_contributions()?;
    assert_eq!(composition.tool_ids().collect::<BTreeSet<_>>(), CORE_TOOLS.iter().copied().collect());
    assert_eq!(composition.object_ids().collect::<Vec<_>>(), [TYPE]);
    for tool in composition.tools() {
        for case in tool.scenarios()? {
            // The eraser can be limited to a selection; there is no Select tool yet.
            let disabled = |step: &ScenarioStep| matches!(step, ScenarioStep::Gesture { tool: Some(id), .. } if !CORE_TOOLS.contains(&id.as_str()));
            if case.steps.iter().any(disabled) { continue; }
            run_tool_scenario(&mut core()?, tool.id(), &case)
                .map_err(|e| format!("{} {} {}: {e}", tool.id(), case.method, case.device))?;
        }
    }
    Ok(())
}

#[test]
fn preview_is_the_committed_stroke_at_every_prefix() -> Result<()> {
    let samples = wave(120);
    for tool in [PEN, FINELINER, HIGHLIGHT] {
        for n in [1, 2, 3, 40, 120] {
            let mut editor = core()?;
            let preview = editor.preview(tool, &samples[..n])?.paths;
            assert!(editor.document().objects().is_empty(), "a preview never touches the document");
            editor.apply_gesture(tool, 0, &samples[..n])?;
            assert_eq!(editor.render()?.groups[0].1, preview, "{tool} at {n} samples");
            assert!(editor.undo());
            assert!(editor.document().objects().is_empty());
        }
    }
    Ok(())
}

#[test]
fn notebooks_from_the_extended_app_stay_intact() -> Result<()> {
    let mut old = Editor::new(Document::default(), extended_contributions()?)?;
    for tool in [PEN, FINELINER, HIGHLIGHT, canvas_ink::PENCIL] { old.apply_gesture(tool, 0, &wave(60))?; }
    old.apply_gesture(canvas_diagram::TOOL, 0, &[PointerSample::new(Point::new(300., 300.), 1.), PointerSample::new(Point::new(400., 380.), 1.)])?;
    let opened = Editor::new(old.document().clone(), core_contributions()?)?;
    assert_eq!(opened.document(), old.document());
    let hidden = opened.render()?.unavailable;
    let ink: Vec<_> = opened.document().objects().iter().filter(|o| o.type_id == TYPE).map(|o| o.id).collect();
    assert_eq!(ink.len(), 4);
    assert!(!hidden.is_empty() && ink.iter().all(|id| !hidden.contains(id)));
    Ok(())
}

#[test]
fn new_strokes_open_in_the_extended_app_and_can_be_erased_in_parts() -> Result<()> {
    let mut editor = core()?;
    editor.apply_gesture(PEN, 0, &wave(120))?;
    Editor::new(editor.document().clone(), extended_contributions()?)?.render()?;
    editor.apply(canvas_ink::ERASE, 0, json!({"settings": {"mode": "partial"}}))?;
    let cut = [(80., 20.), (80., 140.)].map(|p| PointerSample::new(p.into(), 1.));
    editor.apply_gesture(canvas_ink::ERASE, 0, &cut)?;
    assert_eq!(editor.document().objects().len(), 2);
    assert!(editor.render()?.groups.iter().all(|g| matches!(g.1[0], Primitive::Ribbon { .. })));
    Ok(())
}
