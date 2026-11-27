//! Reproducible real brush output: every mark goes through the registered
//! tool gesture, committed payload and scene renderer. Same local input and
//! texture seed across settings; translate only after rendering/commit.
use canvas_core::{Document,Editor,Point,PointerSample,PenTilt,Result,Transform};
use serde_json::{json,Value};
use std::{path::Path,fmt::Write};
const WIDTH:u32=960;
const HEIGHT:u32=840;
struct Case{label:&'static str,settings:Value,pattern:u8,pressure:f64,tilt:f64}
fn case(label:&'static str,settings:Value,pattern:u8,pressure:f64,tilt:f64)->Case{Case{label,settings,pattern,pressure,tilt}}
fn input(c:&Case)->Vec<PointerSample>{
    let n=if c.pattern==2{27}else{100};
    (0..=n).map(|i|{
        let t=i as f64/n as f64;
        let (x,y)=match c.pattern{
            1=>(125.+85.*(t*std::f64::consts::TAU*2.).sin(),48.+29.*(t*std::f64::consts::TAU).cos()),
            2=>(15.+220.*t,48.+22.*(t*std::f64::consts::TAU).sin()+if i%2==0{3.}else{-3.}),
            3=>(15.+220.*(1.-(2.*t-1.).abs()),48.),
            4=>(125.,48.),
            _=>(15.+220.*t,48.+27.*(t*std::f64::consts::TAU).sin()),
        };
        let pressure=if c.pressure<0.{0.08+0.92*(std::f64::consts::PI*t).sin()}else{c.pressure};
        let mut s=PointerSample::new(Point::new(x,y),pressure);
        s.tilt=Some(PenTilt{inclination:c.tilt.to_radians(),azimuth:Some(std::f64::consts::FRAC_PI_2)});
        s.time_ms=Some(i as f64*8.);s
    }).collect()
}
fn cases(textured:bool,graphite:bool)->Vec<Case>{
    let mut v=vec![
        case("Default / pressure ramp",json!({}),0,-1.,0.),
        case("Light pressure / 0.15",json!({}),0,0.15,0.),
        case("Full pressure / 1.0",json!({}),0,1.,0.),
        case("Size 16",json!({"width":16.}),0,-1.,0.),
        case("Opacity 25%",json!({"opacity":0.25}),0,-1.,0.),
        if textured{case("Flow 25%",json!({"flow":0.25}),0,-1.,0.)}else{case("Size 0.5",json!({"width":0.5}),0,-1.,0.)},
        case("Pressure to opacity 0%",json!({"pressure_opacity":0.}),0,-1.,0.),
        case("Pressure to opacity 100%",json!({"pressure_opacity":1.}),0,-1.,0.),
        case("Smoothing 0 / noisy input",json!({"smoothing":0.,"width":6.}),2,0.7,0.),
        case("Smoothing 1 / same input",json!({"smoothing":1.,"width":6.}),2,0.7,0.),
        case("Self crossing",json!({"width":12.}),1,-1.,0.),
        case("Retrace / one continuous gesture",json!({"width":12.}),3,0.7,0.),
        case("Single dot / size 16",json!({"width":16.}),4,0.8,0.),
        case("Red / size 10",json!({"color":[178,48,52],"width":10.}),0,-1.,0.),
    ];
    if textured{
        v.extend([
            case("Texture strength 25%",json!({"texture_strength":0.25,"width":12.}),0,0.8,0.),
            case("Grain 0.2 / size 12",json!({"grain":0.2,"width":12.}),0,0.8,0.),
            case("Grain 2 / size 12",json!({"grain":2.,"width":12.}),0,0.8,0.),
            case("Coverage 25%",json!({"coverage":0.25,"width":12.}),0,0.8,0.),
            case("Edge pigment 100%",json!({"edge":1.,"width":12.}),0,0.8,0.),
            case("Variation 0%",json!({"variation":0.,"width":12.}),0,0.8,0.),
            case("Buildup 0% / retrace",json!({"accumulation":0.,"width":12.}),3,0.7,0.),
            case("Buildup 100% / retrace",json!({"accumulation":1.,"width":12.}),3,0.7,0.),
            case("Tilt 60 degrees / gain 0",json!({"tilt_gain":0.,"width":12.}),0,0.8,60.),
            case("Tilt 60 degrees / gain 3",json!({"tilt_gain":3.,"width":12.}),0,0.8,60.),
        ]);
        if !graphite{v.extend([case("Smooth base 0%",json!({"base":0.,"width":12.}),0,0.8,0.),case("Smooth base 100%",json!({"base":1.,"width":12.}),0,0.8,0.)]);}
    }v
}
fn main()->Result<()>{
    let arg=std::env::args().nth(1).unwrap_or_else(||"brush-specimens".into());
    let dir=Path::new(&arg);std::fs::create_dir_all(dir)?;
    let mut manifest=vec![];
    for (name,title,tool,textured,graphite) in [
        ("ink","Ink pen",canvas_ink::TOOL,false,false),
        ("fineliner","Fineliner",canvas_ink::FINELINER,false,false),
        ("graphite","Graphite",canvas_ink::PENCIL,true,true),
        ("grease","Grease pencil",canvas_ink::GREASE_PENCIL,true,false),
        ("watercolor","Watercolor pencil",canvas_ink::WATERCOLOR_PENCIL,true,false),
        ("highlighter","Highlighter",canvas_ink::HIGHLIGHT,false,false),
    ]{
        let all=cases(textured,graphite);
        for (page,chunk) in all.chunks(15).enumerate(){
            let stem=format!("{name}-{}",page+1);
            let mut document=Document::default();let mut labels=vec![];
            let mut annotation=String::new();
            writeln!(annotation,"<rect width=\"{WIDTH}\" height=\"{HEIGHT}\" fill=\"white\"/><text x=\"30\" y=\"39\" font-family=\"sans-serif\" font-size=\"26\" font-weight=\"bold\">{title} — {}/{}</text>",page+1,all.len().div_ceil(15))?;
            writeln!(annotation,"<text x=\"30\" y=\"63\" font-family=\"sans-serif\" font-size=\"13\" fill=\"#666\">Actual committed renderer geometry · only named settings overridden · same input and pigment seed</text>")?;
            for (i,c) in chunk.iter().enumerate(){
                let x=30.+(i%3) as f64*305.;let y=85.+(i/3) as f64*145.;
                let mut e=Editor::new(Document::default(),canvas_standard::contributions()?)?;
                if c.settings.as_object().is_some_and(|v|!v.is_empty()){e.apply(tool,0,json!({"settings":c.settings}))?;}
                let samples=input(c);
                let preview=e.preview(tool,&samples)?;
                assert!(e.apply_gesture(tool,0,&samples)?);
                let scene=e.render()?;
                assert_eq!(preview.paths,scene.groups[0].1,"{name}: {}",c.label);
                let o=&e.document().objects()[0];
                let id=document.insert(0,&o.type_id,o.schema,(*o.payload).clone())?;
                document.set_transform(id,Transform::translation(Point::new(x+20.,y+32.)))?;
                writeln!(annotation,"<rect x=\"{x}\" y=\"{y}\" width=\"285\" height=\"130\" rx=\"6\" fill=\"none\" stroke=\"#ddd\"/><text x=\"{}\" y=\"{}\" font-family=\"sans-serif\" font-size=\"14\" fill=\"#333\">{}</text>",x+10.,y+20.,c.label)?;
                labels.push(json!({"label":c.label,"x":x,"y":y,"settings":c.settings,"pressure":c.pressure,"tilt_degrees":c.tilt,"pattern":c.pattern}));
            }
            let notebook=dir.join(format!("{stem}.canvas"));
            if notebook.exists(){std::fs::remove_file(&notebook)?;}
            canvas_core::save(&notebook,&document)?;
            let e=Editor::new(document,canvas_standard::contributions()?)?;
            let svg=canvas_core::svg(&e.render()?,WIDTH,HEIGHT);
            let at=svg.find('>').ok_or("invalid svg")?+1;
            std::fs::write(dir.join(format!("{stem}.svg")),format!("{}\n{}{}",&svg[..at],annotation,&svg[at..]))?;
            manifest.push(json!({"stem":stem,"title":title,"width":WIDTH,"height":HEIGHT,"labels":labels}));
        }
    }
    std::fs::write(dir.join("manifest.json"),serde_json::to_string_pretty(&manifest)?)?;
    println!("Generated {} real renderer specimen pages",manifest.len());
    Ok(())
}
