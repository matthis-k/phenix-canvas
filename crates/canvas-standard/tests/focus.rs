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
