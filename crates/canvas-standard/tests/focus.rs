//! The offered tools, independent of `PHENIX_CANVAS_TOOLS`.
use canvas_core::{Document, Editor, Point, PointerSample, Result};
use canvas_standard::{contributions_for, ACTIVE_TOOLS, FOCUS_TOOLS};
use std::collections::BTreeSet;

#[test]
fn hiding_tools_keeps_existing_content_visible_and_editable_with_the_rest() -> Result<()> {
    let drag = [(20., 20.), (60., 45.), (120., 90.)].map(|p| PointerSample::new(Point::from(p), 0.7));
    let mut all = Editor::new(Document::default(), contributions_for(ACTIVE_TOOLS)?)?;
    for tool in [canvas_ink::PENCIL, canvas_ink::TOOL, "phenix.geometry.rectangle-tool", canvas_diagram::TOOL] {
        all.apply_gesture(tool, 0, &drag)?;
    }
    let focus = contributions_for(FOCUS_TOOLS)?;
    assert_eq!(focus.tool_ids().collect::<BTreeSet<_>>(), FOCUS_TOOLS.iter().copied().collect());
    let mut opened = Editor::new(all.document().clone(), focus)?;
    let (before, after) = (all.render()?, opened.render()?);
    assert!(after.unavailable.is_empty());
    assert_eq!(after.groups, before.groups);
    for tool in [canvas_ink::FINELINER, canvas_ink::HIGHLIGHT, canvas_ink::TOOL, canvas_ink::PENCIL] {
        opened.apply_gesture(tool, 0, &drag)?;
    }
    assert_eq!(opened.document().objects().len(), all.document().objects().len() + 4);
    Ok(())
}

fn options(editor: &Editor, tool: &str) -> Result<Vec<&'static str>> {
    let panel = editor.parameter_panel(tool)?.ok_or("no options")?;
    Ok(panel.parameters.iter().map(|p| p.key).collect())
}

/// Guides and shapes are the business of geometry. Its options must not
/// appear on other tools before its own tools do.
#[test]
fn extensions_bring_their_options_only_with_their_tools() -> Result<()> {
    const GUIDED: [&str; 4] = ["follow_guides", "reversible_guides", "angle_radians", "snap_property"];
    let focus = Editor::new(Document::default(), contributions_for(FOCUS_TOOLS)?)?;
    let all = Editor::new(Document::default(), contributions_for(ACTIVE_TOOLS)?)?;
    for brush in [canvas_ink::FINELINER, canvas_ink::HIGHLIGHT, canvas_ink::TOOL, canvas_ink::PENCIL] {
        let (alone, extended) = (options(&focus, brush)?, options(&all, brush)?);
        assert!(GUIDED.iter().all(|key| !alone.contains(key) && extended.contains(key)), "{brush}");
        assert!(extended.starts_with(&alone), "a tool's own options come first and never change");
    }
    assert_eq!(options(&focus, canvas_ink::ERASE)?, ["radius", "mode"]);
    let selecting = [FOCUS_TOOLS, &[canvas_selection::SELECT]].concat();
    let selecting = Editor::new(Document::default(), contributions_for(&selecting)?)?;
    assert_eq!(options(&selecting, canvas_ink::ERASE)?, ["radius", "mode", "selection_only"]);
    let shapes = [FOCUS_TOOLS, &["phenix.geometry.rectangle-tool"]].concat();
    let shapes = Editor::new(Document::default(), contributions_for(&shapes)?)?;
    assert_eq!(options(&shapes, canvas_ink::ERASE)?, ["radius", "mode", "target"]);
    assert!(!options(&shapes, canvas_ink::TOOL)?.contains(&"follow_guides"));
    Ok(())
}

#[test]
fn every_offered_option_can_change_something() -> Result<()> {
    for tools in [FOCUS_TOOLS, ACTIVE_TOOLS] {
        let editor = Editor::new(Document::default(), contributions_for(tools)?)?;
        for tool in FOCUS_TOOLS {
            for p in editor.parameter_panel(tool)?.into_iter().flat_map(|panel| panel.parameters) {
                use canvas_core::ParameterKind::{Choice, IconChoice, Number, Range};
                assert!(match &p.kind {
                    Number { min, max, .. } | Range { min, max } => max > min,
                    Choice { choices } | IconChoice { choices, .. } => choices.len() > 1,
                    _ => true,
                }, "{tool}: {}", p.key);
            }
        }
    }
    Ok(())
}

#[test]
fn an_option_keeps_its_value_while_its_extension_is_not_offered() -> Result<()> {
    let own = [canvas_core::Parameter::toggle("own", "Own", false)];
    let stored = serde_json::json!({"own": false, "follow_guides": true});
    for update in [canvas_core::update_parameters, canvas_core::update_parameter_overrides] {
        assert_eq!(update(&own, &stored, &serde_json::json!({"own": true}))?, serde_json::json!({"own": true, "follow_guides": true}));
        assert!(update(&own, &stored, &serde_json::json!({"follow_guides": false})).is_err());
    }
    assert_eq!(canvas_core::known_settings(&own, &stored), serde_json::json!({"own": false}));
    Ok(())
}
