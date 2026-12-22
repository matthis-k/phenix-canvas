//! A plugin can change how existing pens draw without the pens knowing it.
use canvas_core::{
    Contributions, Document, Editor, ExtensionTarget, InteractionProfile, Parameter, Point, PointerSample, Result,
    StrokeInput, Tool, ToolExtension, ToolExtensionContribution, ToolRead,
};
use phenix_plugin::{Failure, PluginCatalog, PluginInstance, Registrar};
use serde_json::{json, Value};

/// Moves the samples a little, as an unsteady hand would.
struct Jitter;
impl Jitter {
    /// Repeatable value between -1 and 1 for a position along the stroke.
    fn noise(seed: u64, step: i64) -> f64 {
        let mut h = seed ^ (step as u64).wrapping_mul(0x9e37_79b9_7f4a_7c15);
        h = (h ^ (h >> 30)).wrapping_mul(0xbf58_476d_1ce4_e5b9);
        h = (h ^ (h >> 27)).wrapping_mul(0x94d0_49bb_1331_11eb);
        (h >> 11) as f64 / (1u64 << 52) as f64 - 1.
    }
}
impl ToolExtension for Jitter {
    fn id(&self) -> &'static str { "example.jitter" }
    // After guides, which decide the path as a whole.
    fn order(&self) -> i32 { 10 }
    fn offered_with(&self, tool: &dyn Tool) -> bool { tool.id() != canvas_ink::ERASE }
    fn parameters(&self, target: ExtensionTarget, _: InteractionProfile) -> Vec<Parameter> {
        if target == ExtensionTarget::Eraser { return vec![]; }
        vec![Parameter::number("jitter", "Jitter", 0., 0., 20., &[0., 2., 5.])]
    }
    fn stroke(&self, _: &ToolRead<'_>, settings: &Value, stroke: &mut StrokeInput) -> Result<()> {
        let amount = settings["jitter"].as_f64().unwrap_or(0.);
        if amount == 0. || stroke.exact { return Ok(()); }
        // Noise depends only on the way so far. A longer stroke therefore
        // keeps its beginning, and the preview equals the finished stroke.
        const WAVE: f64 = 6.;
        let first = stroke.samples[0].position;
        let seed = first.x.to_bits().rotate_left(17) ^ first.y.to_bits();
        let (mut way, mut last) = (0., first);
        for sample in &mut stroke.samples {
            way += (sample.position.x - last.x).hypot(sample.position.y - last.y);
            last = sample.position;
            let (step, t) = ((way / WAVE).floor(), (way / WAVE).fract());
            let at = |axis: u64| {
                let (a, b) = (Self::noise(seed ^ axis, step as i64), Self::noise(seed ^ axis, step as i64 + 1));
                amount * (a + (b - a) * t * t * (3. - 2. * t))
            };
            sample.position = Point::new(last.x + at(1), last.y + at(2));
        }
        Ok(())
    }
}
struct JitterPlugin;
impl PluginInstance for JitterPlugin {
    fn contribute(&self, into: &mut Registrar) -> std::result::Result<(), Failure> {
        into.add(ToolExtensionContribution(Box::new(Jitter)))
    }
}
fn pens(jitter: bool) -> Result<Contributions> {
    let mut catalog = PluginCatalog::new();
    let ink = catalog.register("phenix.ink", |()| Ok(canvas_ink::InkPlugin))?;
    let extra = catalog.register("example.jitter", |()| Ok(JitterPlugin))?;
    let mut set = catalog.instance();
    set.load(&ink, ())?;
    if jitter { set.load(&extra, ())?; }
    Contributions::resolve(&set)
}
fn straight(count: usize) -> Vec<PointerSample> {
    (0..count).map(|i| PointerSample::new(Point::new(20. + i as f64 * 3., 50.), 0.3 + i as f64 / 100.)).collect()
}

#[test]
fn one_plugin_extends_every_pen_without_touching_its_rendering() -> Result<()> {
    for pen in [canvas_ink::FINELINER, canvas_ink::HIGHLIGHT, canvas_ink::TOOL, canvas_ink::PENCIL] {
        let draw = |jitter: Option<f64>, count: usize| -> Result<(Editor, Value)> {
            let mut editor = Editor::new(Document::default(), pens(jitter.is_some())?)?;
            if let Some(amount) = jitter { editor.update_parameter(pen, "jitter", json!(amount))?; }
            let samples = straight(count);
            let preview = editor.preview(pen, &samples)?;
            editor.apply_gesture(pen, 0, &samples)?;
            assert_eq!(preview.paths, editor.render()?.groups[0].1, "{pen}: preview equals result");
            let payload = editor.document().objects().last().ok_or("no stroke")?.payload.as_ref().clone();
            Ok((editor, payload))
        };
        let (_, plain) = draw(None, 40)?;
        assert_eq!(draw(Some(0.), 40)?.1, plain, "{pen}: an unused option changes nothing");
        let (editor, uneven) = draw(Some(4.), 40)?;
        let samples = |v: &Value| v["samples"].as_array().cloned().unwrap_or_default();
        let ys: Vec<_> = samples(&uneven).iter().filter_map(|s| s["position"]["y"].as_f64()).collect();
        assert!(ys.iter().any(|y| (y - 50.).abs() > 0.5) && ys.iter().all(|y| (y - 50.).abs() <= 4.), "{pen}");
        for (a, b) in samples(&plain).iter().zip(samples(&uneven)) { assert_eq!(a["pressure"], b["pressure"]); }
        assert_eq!(samples(&draw(Some(4.), 25)?.1)[..], samples(&uneven)[..25], "{pen}: drawing on keeps the beginning");
        // The stroke stores its final shape and no longer needs the plugin.
        let without = Editor::new(editor.document().clone(), pens(false)?)?;
        assert_eq!(without.render()?.groups, editor.render()?.groups);
        assert!(without.parameter_panel(pen)?.ok_or("no options")?.parameters.iter().all(|p| p.key != "jitter"));
    }
    Ok(())
}
