//! Draw the same input with the earlier and the current brushes: one SVG each.
//! Also times a preview frame. Run: cargo run --release --example compare_ink -- OUT_DIR
use canvas_core::{svg, Document, Editor, Point, PointerSample, Result, Viewport};
use canvas_stroke::{FINELINER, HIGHLIGHT, PEN};
use std::time::Instant;

fn stroke(n: usize, at: impl Fn(f64) -> (f64, f64, f64)) -> Vec<PointerSample> {
    (0..=n).map(|i| {
        let (x, y, p) = at(i as f64 / n as f64);
        let jitter = |k: f64| 0.35 * (i as f64 * k).sin();
        PointerSample::new(Point::new(x + jitter(2.1), y + jitter(3.7)), p.clamp(0., 1.))
    }).collect()
}

fn main() -> Result<()> {
    use std::f64::consts::{PI, TAU};
    let out = std::env::args().nth(1).ok_or("missing output directory")?;
    let loops = stroke(260, |t| (40. + 330. * t + 26. * (t * 9. * TAU).sin(), 60. + 26. * (t * 9. * TAU).cos(), 0.55 + 0.4 * (t * 9. * TAU).sin()));
    let input = [
        (PEN, loops),
        (PEN, stroke(60, |t| (40. + 330. * t, 125., (PI * t).sin()))),
        (PEN, stroke(80, |t| (40. + 330. * t, 170. + 18. * (2. * ((t * 7.) % 1.) - 1.).abs(), 0.6))),
        (PEN, stroke(14, |t| (40. + 330. * t, 220. + 14. * (t * TAU * 2.).sin(), 0.2 + 0.8 * t))),
        (PEN, stroke(10, |t| (400. + 0.2 * t, 125., t))),
        (PEN, stroke(30, |t| (400. + 6. * (t * TAU).cos(), 175. + 6. * (t * TAU).sin(), 0.9))),
        (FINELINER, stroke(120, |t| (40. + 330. * t, 260. + 12. * (t * 5. * TAU).sin(), 0.5))),
        (HIGHLIGHT, stroke(60, |t| (40. + 330. * t, 300. + 4. * (t * TAU).sin(), 0.5))),
        (HIGHLIGHT, stroke(20, |t| (200., 280. + 40. * t, 0.5))),
    ];
    for (name, contributions) in [("old", canvas_standard::extended_contributions()?), ("new", canvas_standard::core_contributions()?)] {
        let mut editor = Editor::new(Document::default(), contributions)?;
        editor.set_view(Viewport { scale: 1., ..Default::default() })?;
        for (tool, samples) in &input { editor.apply_gesture(tool, 0, samples)?; }
        std::fs::write(format!("{out}/{name}.svg"), svg(&editor.render()?, 430, 340))?;
        for n in [500, 5_000, 60_000] {
            let long = stroke(n, |t| (40. + n as f64 * 0.8 * t, 60. + 40. * (t * n as f64 / 40.).sin(), 0.5 + 0.4 * (t * n as f64 / 25.).sin()));
            let start = Instant::now();
            for _ in 0..5 { std::hint::black_box(editor.preview(PEN, &long)?); }
            println!("{name}: full preview of {n} samples {:.2} ms", start.elapsed().as_secs_f64() * 200.);
            // Incremental, as during a real stroke: 4 new samples after a prefix.
            let first = editor.preview(PEN, &long[..n - 4])?;
            let start = Instant::now();
            std::hint::black_box(editor.preview_incremental(PEN, &long, Some(&first.history(n - 4)))?);
            println!("{name}: next live frame at {n} samples {:.2} ms", start.elapsed().as_secs_f64() * 1000.);
        }
    }
    Ok(())
}
