//! Optional adapter: Core does not depend on the shaper.
use canvas_core::{PathCommand, Point};
use unicode_bidi::ParagraphBidiInfo;
use unicode_segmentation::UnicodeSegmentation;
use rustybuzz::Direction;
use ttf_parser::{GlyphId, OutlineBuilder};

pub struct LabelRun {
    pub advance: f64,

    commands: Vec<PathCommand>,
}
struct Builder<'a> {
    commands: &'a mut Vec<PathCommand>,
    x: f64,
    y: f64,
    current: Point,
}
impl Builder<'_> {
    fn point(&self, x: f32, y: f32) -> Point {
        Point::new(self.x + f64::from(x), self.y - f64::from(y))
    }
}
impl OutlineBuilder for Builder<'_> {
    fn move_to(&mut self, x: f32, y: f32) {
        self.current = self.point(x,y);
        self.commands.push(PathCommand::Move(self.current));
    }
    fn line_to(&mut self, x:f32, y:f32) {
        self.current = self.point(x,y);
        self.commands.push(PathCommand::Line(self.current));
    }
    fn quad_to(&mut self, x1:f32, y1:f32, x:f32, y:f32) {
        let q = self.point(x1,y1);
        let b = self.point(x,y);
        let toward = |p:Point| Point::new(p.x+(q.x-p.x)*2./3., p.y+(q.y-p.y)*2./3.);
        self.commands.push(PathCommand::Cubic(toward(self.current),toward(b),b));
        self.current = b;
    }
    fn curve_to(&mut self, x1:f32, y1:f32, x2:f32, y2:f32, x:f32, y:f32) {
        self.current = self.point(x,y);
        self.commands.push(PathCommand::Cubic(self.point(x1,y1),self.point(x2,y2),self.current));
    }
    fn close(&mut self) { self.commands.push(PathCommand::Close); }
}

/// Shapes a simple script/direction run. A missing glyph is a failed
/// coverage result so callers can fall back without silently dropping text.
fn shape(font: &[u8], text: &str, rtl: bool, outlines: bool) -> Option<LabelRun> {
    let font = rustybuzz::Face::from_slice(font,0)?;
    let mut buffer = rustybuzz::UnicodeBuffer::new();
    buffer.push_str(text);
    buffer.set_direction(if rtl {Direction::RightToLeft} else {Direction::LeftToRight});
    buffer.guess_segment_properties();
    let shaped = rustybuzz::shape(&font,&[],buffer);
    if shaped.glyph_infos().iter().any(|id| id.glyph_id == 0) { return None; }
    let units = f64::from(font.units_per_em());
    let mut commands = Vec::new();
    let (mut advance,mut y) = (0.,0.);
    for (glyph, pos) in shaped.glyph_infos().iter().zip(shaped.glyph_positions()) {
        let sy = y-f64::from(pos.y_offset);
        let mut builder = Builder{x:advance+f64::from(pos.x_offset),y:sy,current:Point::new(0.,0.),commands:&mut commands};
        if outlines { font.outline_glyph(GlyphId(glyph.glyph_id as u16),&mut builder); }
        advance += f64::from(pos.x_advance);
        y -= f64::from(pos.y_advance);
    }
    let point = |p:Point| Point::new(p.x/units,p.y/units);
    for command in &mut commands {
        *command = match *command {
            PathCommand::Move(p) => PathCommand::Move(point(p)),
            PathCommand::Line(p) => PathCommand::Line(point(p)),
            PathCommand::Cubic(a,b,c) => PathCommand::Cubic(point(a),point(b),point(c)),
            PathCommand::Close => PathCommand::Close,
        };
    }
    Some(LabelRun {advance:advance/units,commands})
}

#[derive(Clone,Copy,PartialEq,Eq)]
enum Font { Hand, Sans, Han }
impl Font {
    fn bytes(self)->&'static [u8]{
        match self {
            Self::Hand=>include_bytes!("../fonts/FuzzyBubbles-Regular.ttf"),
            Self::Sans=>include_bytes!("../fonts/DejaVuSans.ttf"),
            Self::Han=>include_bytes!("../fonts/PhenixHanFallback-Regular.otf"),
        }
    }
    fn covers(self,text:&str)->bool{
        use std::sync::LazyLock;
        use ttf_parser::Face;
        static HAND:LazyLock<Face<'static>>=LazyLock::new(||Face::parse(Font::Hand.bytes(),0).expect("bundled writing font"));
        static SANS:LazyLock<Face<'static>>=LazyLock::new(||Face::parse(Font::Sans.bytes(),0).expect("bundled sans fallback"));
        static HAN:LazyLock<Face<'static>>=LazyLock::new(||Face::parse(Font::Han.bytes(),0).expect("bundled Han fallback"));
        let face=match self { Self::Hand=>&*HAND, Self::Sans=>&*SANS, Self::Han=>&*HAN };
        text.chars().all(|c|face.glyph_index(c).is_some())
    }
}
pub const LEADING:f64=1.38;
fn line_layout(text:&str)->LabelRun { layout_with_font(text,Font::Hand,true) }
pub fn plain_label(text:&str)->LabelRun { layout_with_font(text,Font::Sans,true) }
pub fn plain_label_advance(text:&str)->f64 { layout_with_font(text,Font::Sans,false).advance }
fn layout_with_font(text:&str, primary:Font, outlines:bool)->LabelRun {
    let mut result=LabelRun{advance:0.,commands:vec![]};
    if text.is_empty(){return result;}
    let bidi=ParagraphBidiInfo::new(text,None);
    let (levels,runs)=bidi.visual_runs(0..text.len());
    for r in runs{
        let rtl=levels[r.start].is_rtl();
        let mut spans:Vec<(Font,String)>=Vec::new();
        for g in text[r].graphemes(true){
            let face=[primary,Font::Sans,Font::Han].into_iter().find(|font|font.covers(g));
            let (face,g)=face.map(|font|(font,g)).unwrap_or((Font::Sans,"\u{fffd}"));
            if let Some((_,span))=spans.last_mut().filter(|(font,_)|*font==face){span.push_str(g);}
            else{spans.push((face,g.to_owned()));}
        }
        if rtl{spans.reverse();}
        for (face,s) in spans{
            if let Some(span)=shape(face.bytes(),&s,rtl,outlines){
                let shift=canvas_core::Transform::translation(Point::new(result.advance,0.));
                result.commands.extend(span.commands.into_iter().map(|p|p.transformed(shift)));
                result.advance+=span.advance;
            }
        }
    }
    result
}
pub fn lines(text:&str,max_em:f64)->Vec<LabelRun>{
    let mut lines=vec![];
    for paragraph in text.split('\n'){
        let paragraph=paragraph.replace('\t',"    ");
        let mut content=String::new();
        let mut count=0.;
        let mut pending_space=String::new();
        for token in paragraph.split_inclusive(char::is_whitespace){
            let word=token.trim_end_matches(char::is_whitespace);
            if word.is_empty(){pending_space.push_str(token);continue;}
            let space_advance=line_layout(&pending_space).advance;
            let run=line_layout(word);
            if !content.is_empty() && count+space_advance+run.advance>max_em{
                lines.push(line_layout(&content));content.clear();count=0.;pending_space.clear();
            }
            if run.advance>max_em{
                for cluster in word.graphemes(true){
                    let w=line_layout(cluster).advance;
                    if !content.is_empty()&&count+w>max_em{
                        lines.push(line_layout(&content));content.clear();count=0.;
                    }
                    content.push_str(cluster);count+=w;
                }
            }else{
                content.push_str(&pending_space);content.push_str(word);count+=space_advance+run.advance;
            }
            pending_space=token[word.len()..].to_owned();
        }
        lines.push(line_layout(&content));
    }
    lines
}
impl LabelRun{
 pub fn at(self,x:f64,baseline:f64,size:f64)->Vec<PathCommand>{
    let t=canvas_core::Transform([size,0.,0.,size,x,baseline]);
    self.commands.into_iter().map(|p|p.transformed(t)).collect()
 }
}
