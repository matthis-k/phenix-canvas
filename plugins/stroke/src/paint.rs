//! Samples in, paint out. Preview, commit and reload all use `paint`.
use crate::Stroke;
use canvas_core::{Color, PathCommand, Point, PointerSample, Primitive, RibbonSection};
use kurbo::{CubicBez, ParamCurve, Vec2};
use std::f64::consts::{FRAC_PI_2, PI, TAU};

/// One round contact of the pen with the paper.
#[derive(Clone, Copy)]
struct Nib {
    at: Point,
    radius: f64,
    alpha: f64,
}

pub(crate) fn paint(stroke: &Stroke) -> Primitive {
    let [r, g, b] = stroke.color;
    let color = Color(r, g, b);
    let samples = smooth(stroke);
    let curves: Vec<_> = (1..samples.len()).map(|i| curve(&samples, i, stroke.smoothing)).collect();
    let start = nib(stroke, samples[0].position, samples[0].pressure);

    // Constant ink is a plain stroked path; a dot is a tiny line with caps.
    if !stroke.pressure && stroke.pressure_opacity == 0. {
        let mut commands = vec![PathCommand::Move(start.at)];
        if samples.iter().all(|s| s.position == start.at) {
            commands.push(PathCommand::Line(start.at + Vec2::new(0.001, 0.)));
        } else {
            commands.extend(curves.iter().map(|c| PathCommand::Cubic(c.p1, c.p2, c.p3)));
        }
        let stroke = canvas_core::Stroke { color, width: stroke.width, opacity: start.alpha };
        return Primitive::Path { commands, fill: None, stroke: Some(stroke) };
    }

    let mut nibs = vec![start];
    for (c, ends) in curves.iter().zip(samples.windows(2)) {
        let steps = curve_steps(c, (stroke.width * 0.01).clamp(0.005, 0.1));
        for t in (1..=steps).map(|i| i as f64 / steps as f64) {
            let pressure = ends[0].pressure + (ends[1].pressure - ends[0].pressure) * t;
            place(&mut nibs, nib(stroke, c.eval(t), pressure));
        }
    }
    Primitive::Ribbon { sections: outline(&nibs), color }
}

/// Width of the contact at an effective pressure in [0, 1].
pub(crate) fn contact_width(stroke: &Stroke, pressure: f64) -> f64 {
    stroke.width * if stroke.pressure { 0.1 + 0.9 * pressure } else { 1. }
}

fn nib(stroke: &Stroke, at: Point, pressure: f64) -> Nib {
    let response = stroke.pressure_opacity;
    let fade = 1. - response + response * (0.06 + 0.94 * pressure);
    Nib { at, radius: contact_width(stroke, pressure) / 2., alpha: stroke.opacity * stroke.flow * fade }
}

/// Keep only contacts that add ink. A contact inside its neighbor changes
/// nothing, which covers dots, holds, pressure spikes and duplicate samples.
fn place(nibs: &mut Vec<Nib>, next: Nib) {
    while let Some(last) = nibs.last() {
        let gap = (next.at - last.at).hypot();
        if next.radius >= last.radius + gap {
            nibs.pop();
        } else if last.radius >= next.radius + gap {
            return;
        } else {
            break;
        }
    }
    nibs.push(next);
}

/// Remove jitter without moving the ends or delaying the pen.
fn smooth(stroke: &Stroke) -> Vec<PointerSample> {
    let raw = &stroke.samples;
    let [low, high] = stroke.pressure_range;
    (0..raw.len())
        .map(|i| {
            let mut sample = raw[i];
            if i > 0 && i + 1 < raw.len() {
                let (before, after) = (raw[i - 1].position, raw[i + 1].position);
                let left = (sample.position - before).hypot();
                let length = left + (after - sample.position).hypot();
                if length > 0. {
                    let chord = before.lerp(after, left / length);
                    sample.position = sample.position.lerp(chord, stroke.smoothing);
                }
            }
            sample.pressure = low + (high - low) * smooth_pressure(stroke, i);
            sample
        })
        .collect()
}

/// Average pressure over nearby travelled distance, not time, so a slow pen
/// does not get rough edges.
fn smooth_pressure(stroke: &Stroke, i: usize) -> f64 {
    let raw = &stroke.samples;
    let reach = (stroke.width * 0.22).clamp(0.5, 20.);
    let (mut sum, mut total) = (raw[i].pressure, 1.);
    let mut add = |neighbors: &mut dyn Iterator<Item = &PointerSample>| {
        let (mut at, mut travelled) = (raw[i].position, 0.);
        for s in neighbors.take(4) {
            travelled += (s.position - at).hypot();
            at = s.position;
            let weight = (1. - travelled / reach).max(0.).powi(2);
            sum += weight * s.pressure;
            total += weight;
        }
    };
    add(&mut raw[..i].iter().rev());
    add(&mut raw[i + 1..].iter());
    raw[i].pressure + (sum / total - raw[i].pressure) * 0.85 * stroke.smoothing
}

/// Curve from sample `i - 1` to `i`. Neighboring curves share a tangent;
/// zero smoothing leaves straight segments.
fn curve(samples: &[PointerSample], i: usize, smoothing: f64) -> CubicBez {
    let at = |i: usize| samples[i.min(samples.len() - 1)].position;
    let tangent = |before: Point, mid: Point, after: Point| {
        let length = (mid - before).hypot() + (after - mid).hypot();
        if length > 0. { (after - before) / length } else { Vec2::ZERO }
    };
    let (a, b) = (at(i - 1), at(i));
    let handle = smoothing * (1.15 - 0.15 * smoothing) * (b - a).hypot() / 3.;
    let start = a + tangent(at(i.saturating_sub(2)), a, b) * handle;
    let end = b - tangent(a, b, at(i + 1)) * handle;
    CubicBez::new(a, start, end, b)
}

/// Straight pieces needed to stay within `error` of the curve.
fn curve_steps(c: &CubicBez, error: f64) -> usize {
    let bend = |a: Point, b: Point, c: Point| ((a - b) + (c - b)).hypot();
    let bend = bend(c.p0, c.p1, c.p2).max(bend(c.p1, c.p2, c.p3));
    (0.75 * bend / error).sqrt().ceil().clamp(1., 512.) as usize
}

/// Sweep the round nib along its contacts.
fn outline(nibs: &[Nib]) -> Vec<RibbonSection> {
    let heading = |i: usize| {
        let i = i.min(nibs.len().saturating_sub(2));
        nibs.get(i + 1).map_or(0., |next| (next.at - nibs[i].at).atan2())
    };
    let mut out = Vec::with_capacity(nibs.len() + 48);
    // `along` moves the section towards a cap's tip, where it narrows.
    let mut section = |nib: Nib, heading: f64, along: f64| {
        let direction = Vec2::from_angle(heading);
        let side = Vec2::new(-direction.y, direction.x) * nib.radius * along.cos();
        let middle = nib.at + direction * nib.radius * along.sin();
        out.push(RibbonSection { left: middle + side, right: middle - side, opacity: nib.alpha });
    };
    let last = nibs.len() - 1;
    let cap = arc_steps(nibs[0].radius, FRAC_PI_2);
    for i in 0..=cap {
        section(nibs[0], heading(0), (i as f64 / cap as f64 - 1.) * FRAC_PI_2);
    }
    for i in 1..last {
        let from = heading(i - 1);
        let turn = (heading(i) - from + PI).rem_euclid(TAU) - PI;
        if turn.abs() < PI / 8. {
            section(nibs[i], from + turn / 2., 0.);
        } else {
            let steps = arc_steps(nibs[i].radius, turn);
            for step in 0..=steps {
                section(nibs[i], from + turn * step as f64 / steps as f64, 0.);
            }
        }
    }
    let cap = arc_steps(nibs[last].radius, FRAC_PI_2);
    for i in 0..=cap {
        section(nibs[last], heading(last), i as f64 / cap as f64 * FRAC_PI_2);
    }
    out
}

fn arc_steps(radius: f64, angle: f64) -> usize {
    let step = (2. * (1. - 0.02 / radius.max(0.02)).acos()).min(PI / 12.);
    (angle.abs() / step).ceil().clamp(1., 64.) as usize
}
