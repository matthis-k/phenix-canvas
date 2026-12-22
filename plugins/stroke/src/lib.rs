//! Freehand ink. A brush is a row in `BRUSHES`; `paint` draws all of them.
mod paint;

use canvas_core::{
    freehand_samples, parameter_choices, resolve_parameters, scenario_gesture, update_parameter_overrides,
    AuthoringContext, Color, GesturePreview, GestureTool, NamedColorBinding, ObjectContribution, ObjectType,
    Parameter, ParameterPanel, ParameterSettingsEdit, ParameterSweep, PathCommand, Point, PointerSample,
    PreviewHistory, Primitive, Result, ScenarioExpectation, ScenarioMethod, ScenarioStep, SweepViewport, Tool,
    ToolContext, ToolContribution, ToolGroup, ToolMenu, ToolRead, ToolScenario, POINTER_DEVICES,
    SIDEBAR_SURFACE, WHEEL_SURFACE,
};
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

pub const TYPE: &str = "phenix.ink.stroke";
pub const PEN: &str = "phenix.ink.pen";
pub const FINELINER: &str = "phenix.ink.fineline";
pub const HIGHLIGHT: &str = "phenix.ink.highlighter";

/// The saved stroke. Same type ID and schema as existing notebooks, whose
/// extra fields (texture, second pigment) are kept but not drawn.
#[derive(Clone, Debug, Serialize, Deserialize)]
pub struct Stroke {
    pub samples: Vec<PointerSample>,
    pub width: f64,
    #[serde(default = "default_color")]
    pub color: [u8; 3],
    #[serde(default = "one")]
    pub opacity: f64,
    #[serde(default)]
    pub smoothing: f64,
    #[serde(default = "yes")]
    pub pressure: bool,
    #[serde(default)]
    pub uniform_coverage: bool,
    // Read from existing strokes only; no brush sets these.
    #[serde(default = "one", skip_serializing)]
    flow: f64,
    #[serde(default, skip_serializing)]
    pressure_opacity: f64,
    #[serde(default = "full_range", skip_serializing)]
    pressure_range: [f64; 2],
}
fn default_color() -> [u8; 3] { [39, 72, 108] }
fn full_range() -> [f64; 2] { [0., 1.] }
fn one() -> f64 { 1. }
fn yes() -> bool { true }

impl Stroke {
    fn decode(schema: u32, payload: &Value) -> Result<Self> {
        if schema != 1 { return Err("unsupported ink schema".into()); }
        Self::deserialize(payload)?.checked()
    }
    fn checked(self) -> Result<Self> {
        let unit = 0. ..=1.;
        let [low, high] = self.pressure_range;
        let valid = !self.samples.is_empty()
            && self.width.is_finite() && self.width > 0.
            && (0.01..=1.).contains(&self.opacity)
            && (0.01..=1.).contains(&self.flow)
            && [self.smoothing, self.pressure_opacity, low, high].iter().all(|v| unit.contains(v))
            && low <= high;
        if !valid { return Err("invalid ink stroke".into()); }
        self.samples.iter().try_for_each(|s| s.validate())?;
        Ok(self)
    }
}

struct StrokeType;
impl ObjectType for StrokeType {
    fn id(&self) -> &'static str { TYPE }
    fn erasable(&self) -> bool { true }
    fn validate(&self, schema: u32, payload: &Value) -> Result<()> { Stroke::decode(schema, payload).map(drop) }
    fn render(&self, schema: u32, payload: &Value, out: &mut Vec<Primitive>) -> Result<()> {
        out.push(paint::paint(&Stroke::decode(schema, payload)?));
        Ok(())
    }
    fn uniform_coverage(&self, _: u32, payload: &Value) -> bool { payload["uniform_coverage"] == true }
    /// Existing strokes may follow a document swatch.
    fn named_color_binding<'a>(&self, _: u32, payload: &'a Value) -> Option<NamedColorBinding<'a>> {
        let fallback = Deserialize::deserialize(&payload["color"]).unwrap_or_else(|_| default_color());
        Some(NamedColorBinding { key: payload["color_slot"].as_str()?, fallback })
    }
}

struct Brush {
    id: &'static str,
    label: &'static str,
    icon: &'static str,
    color_sample: &'static str,
    width: f64,
    color: [u8; 3],
    opacity: f64,
    smoothing: f64,
    pressure: bool,
    /// Overlapping marks of one color do not darken.
    uniform: bool,
}

static BRUSHES: [Brush; 3] = [
    Brush {
        id: PEN, label: "Ink pen", icon: "M 8 17 Q 8.9 14.7 8.6 11.2 L 12 6.4 L 18 2.6 L 22.5 7.1 L 18.7 13.1 L 13.9 16.5 Q 10.6 16.2 8 17 Z M 12 6.4 L 18.7 13.1 M 8 17 L 11.9 13.1 M 12 11.3 Q 13 10.3 14 11.3 Q 15 12.3 14 13.3 Q 13 14.3 12 13.3 Q 11 12.3 12 11.3 Z", color_sample: "M 8.2 16.7 C 7.8 18 6.7 16.8 5.6 18.4 C 4.3 20.2 6.1 21.3 8 20.1 C 9.2 19.4 10.1 19 11.6 19.4 C 10.1 19.5 9.7 20 8.7 20.8 C 5.4 23.3 1.8 21.8 3.5 19 C 4.6 17.1 6.9 17.8 8.2 16.7 Z",
        width: 4., color: [39, 72, 108], opacity: 1., smoothing: 0.75, pressure: true, uniform: false,
    },
    Brush {
        id: FINELINER, label: "Fineliner", icon: "M 8.10 16.35 L 10.72 13.73 M 9.90 12.92 L 11.95 10.87 10.96 9.88 12.70 8.15 13.09 6.20 16.13 3.16 Q 16.76 2.53 17.43 3.20 L 21.25 7.02 Q 21.92 7.69 21.29 8.32 L 18.25 11.36 16.30 11.75 14.57 13.49 13.58 12.50 11.53 14.55 Z", color_sample: "M 8.8 16.7 Q 6.5 19.3 3.4 21.9 Q 2.8 22.45 2.3 21.85 Q 1.85 21.3 2.45 20.8 Q 5.4 18.35 7.7 15.8 Z",
        width: 1.5, color: [39, 72, 108], opacity: 1., smoothing: 0.75, pressure: false, uniform: false,
    },
    Brush {
        id: HIGHLIGHT, label: "Highlight", icon: "M 5.25 12.39 L 8.65 9.00 13.24 6.52 15.93 3.83 Q 16.64 3.13 17.35 3.83 L 20.32 6.80 Q 21.02 7.51 20.32 8.22 L 17.63 10.91 15.15 15.50 11.76 18.90 Q 11.44 19.21 10.89 18.92 L 4.97 13.73 Q 4.40 13.25 5.25 12.39 Z M 8.83 8.90 L 15.25 15.32", color_sample: "M 4.48 13.41 L 11.31 19.06 9.32 19.71 3.88 20.42 1.40 20.27 1.90 16.39 Z",
        width: 16., color: [244, 207, 45], opacity: 0.32, smoothing: 0.35, pressure: false, uniform: true,
    },
];

impl Brush {
    fn parameters(&self) -> Vec<Parameter> {
        vec![
            Parameter::number("width", "Size", self.width, 0.1, 100., &[0.5, 1., 1.5, 2.5, 4., 7., 12., 16., 24., 40.])
                .logarithmic().slider_style("width").quick("M 4 6 H 20 M 6 12 H 18 M 8 18 H 16"),
            Parameter::color("color", "Color", self.color).quick("M 20 12 A 8 8 0 1 1 4 12 A 8 8 0 1 1 20 12 Z"),
            Parameter::number("opacity", "Opacity", self.opacity, 0.01, 1., &[0.1, 0.25, 0.5, 0.75, 1.])
                .percent().slider_style("opacity").quick("M 12 3.5 C 15 8.1 18.5 11.4 18.5 15 C 18.5 18.6 15.6 21 12 21 C 8.4 21 5.5 18.6 5.5 15 C 5.5 11.4 9 8.1 12 3.5 Z M 8.5 15 C 8.5 16.8 9.6 18 11 18.3"),
            Parameter::number("smoothing", "Smoothing", self.smoothing, 0., 1., &[0., 0.35, 0.6, 0.75, 1.])
                .percent().quick("M 4 16 C 7 16 7.5 8 11 8 C 14.5 8 15.5 16 19.5 11 L 20 10.5"),
        ]
    }
    fn stroke(&self, samples: Vec<PointerSample>, settings: &Value) -> Result<Stroke> {
        let mut payload = resolve_parameters(&self.parameters(), settings)?;
        payload["samples"] = json!([]);
        payload["pressure"] = json!(self.pressure);
        payload["uniform_coverage"] = json!(self.uniform);
        let mut stroke: Stroke = serde_json::from_value(payload)?;
        stroke.samples = samples;
        stroke.checked()
    }
}

impl Tool for &'static Brush {
    fn id(&self) -> &'static str { self.id }
    fn label(&self) -> &'static str { self.label }
    fn icon(&self) -> Option<&'static str> { Some(self.icon) }
    fn icon_color_sample(&self) -> Option<&'static str> { Some(self.color_sample) }
    fn palette_foreground(&self) -> Option<&'static str> { (!self.uniform).then_some("color") }
    fn surfaces(&self) -> &'static [&'static str] { &[WHEEL_SURFACE, SIDEBAR_SURFACE] }
    fn group(&self) -> Option<ToolGroup> { Some(ToolGroup { id: "phenix.ink.brushes", label: "Brushes" }) }
    fn authoring_context(&self) -> Option<AuthoringContext> { Some(AuthoringContext::Artwork) }
    fn gesture(&self) -> Option<&dyn GestureTool> { Some(self) }
    fn requires_finger_ink(&self) -> bool { true }
    fn uniform_preview_coverage(&self, _: &ToolRead<'_>) -> usize { self.uniform.into() }

    fn apply(&self, ctx: &mut ToolContext<'_>, input: Value) -> Result<()> {
        if let Some(patch) = input.get("settings") {
            *ctx.settings = update_parameter_overrides(&self.parameters(), ctx.settings, patch)?;
        } else {
            StrokeType.validate(1, &input)?;
            ctx.document.insert(ctx.layer, TYPE, 1, input)?;
        }
        Ok(())
    }

    fn has_menu(&self) -> bool { true }
    fn menu(&self, ctx: &ToolRead<'_>) -> Result<Option<ToolMenu>> {
        let choices = parameter_choices(&self.parameters(), ctx.settings)?;
        Ok(Some(ToolMenu { title: format!("{} settings", self.label), choices }))
    }
    fn parameter_panel(&self, ctx: &ToolRead<'_>) -> Result<Option<ParameterPanel>> {
        ParameterPanel::new(self.parameters(), ctx.settings)
    }
    fn parameter_settings_edit(&self, ctx: &ToolRead<'_>, patch: &Value) -> Result<Option<ParameterSettingsEdit>> {
        let settings = update_parameter_overrides(&self.parameters(), ctx.settings, patch)?;
        Ok(Some(ParameterSettingsEdit { settings, refresh_scene: false }))
    }
    /// The settings panel shows one reference stroke drawn by the real brush.
    fn parameter_sweep(&self, ctx: &ToolRead<'_>, key: &str, values: &Value, area: SweepViewport) -> Result<Option<ParameterSweep>> {
        area.validate()?;
        if !key.is_empty() { return Ok(None); }
        let mut stroke = self.stroke(vec![PointerSample::new(Point::ZERO, 1.)], if values.is_null() { ctx.settings } else { values })?;
        let scale = (area.height * 0.45 / stroke.width).min(ctx.view.scale);
        let (width, height) = (area.width / scale, area.height / scale);
        let margin = (stroke.width / 2. + 2. / scale).min(width * 0.2);
        stroke.samples = (0..=64).map(|i| {
            let t = i as f64 / 64.;
            let y = height * (0.5 + 0.18 * (t * std::f64::consts::TAU).sin());
            PointerSample::new(Point::new(margin + (width - 2. * margin) * t, y), (std::f64::consts::PI * t).sin().abs())
        }).collect();
        Ok(Some(ParameterSweep { scale, paths: vec![paint::paint(&stroke)], contacts: vec![] }))
    }
    /// Outline the widest mark the pen can make here.
    fn pointer_hover(&self, ctx: &ToolRead<'_>, sample: PointerSample, out: &mut Vec<Primitive>) -> Result<()> {
        let radius = paint::contact_width(&self.stroke(vec![sample], ctx.settings)?, 1.) / 2.;
        let commands = (0..=48).map(|i| {
            let p = sample.position + kurbo::Vec2::from_angle(i as f64 / 48. * std::f64::consts::TAU) * radius;
            if i == 0 { PathCommand::Move(p) } else { PathCommand::Line(p) }
        }).collect();
        let stroke = canvas_core::Stroke { color: Color(90, 90, 90), width: 1. / ctx.view.scale, opacity: 0.85 };
        out.push(Primitive::Path { commands, fill: None, stroke: Some(stroke) });
        Ok(())
    }

    fn scenario_methods(&self) -> Result<Vec<ScenarioMethod>> { Ok(["stroke", "dot"].map(ScenarioMethod::pointer).into()) }
    fn scenarios(&self) -> Result<Vec<ToolScenario>> {
        let stroke = [(20., 40.), (40., 55.), (75., 35.), (110., 70.)].map(Point::from);
        let dot = [Point::new(50., 50.)];
        Ok([("stroke", &stroke[..]), ("dot", &dot[..])].iter().flat_map(|(method, points)| {
            POINTER_DEVICES.iter().map(move |device| ToolScenario {
                method: (*method).into(),
                device: (*device).into(),
                steps: vec![
                    scenario_gesture(device, points),
                    ScenarioStep::Expect(ScenarioExpectation { objects: Some(1), object_type: Some(TYPE.into()), ..Default::default() }),
                ],
            })
        }).collect())
    }
}

impl GestureTool for &'static Brush {
    fn input(&self, samples: &[PointerSample], ctx: &ToolRead<'_>) -> Result<Option<Value>> {
        let stroke = self.stroke(freehand_samples(samples, ctx.view)?, ctx.settings)?;
        Ok(Some(serde_json::to_value(stroke)?))
    }
    /// Draw the live stroke without encoding it as a payload on every frame.
    fn preview_samples(&self, ctx: &ToolRead<'_>, samples: &[PointerSample], _: Option<&PreviewHistory>) -> Result<GesturePreview> {
        let stroke = self.stroke(freehand_samples(samples, ctx.view)?, ctx.settings)?;
        let mut preview = GesturePreview::new(ctx.view);
        preview.paths.push(paint::paint(&stroke));
        Ok(preview)
    }
}

pub struct StrokePlugin;
impl phenix_plugin::PluginInstance for StrokePlugin {
    fn contribute(&self, into: &mut phenix_plugin::Registrar) -> std::result::Result<(), phenix_plugin::Failure> {
        into.add(ObjectContribution(Box::new(StrokeType)))?;
        for brush in &BRUSHES { into.add(ToolContribution(Box::new(brush)))?; }
        Ok(())
    }
}
