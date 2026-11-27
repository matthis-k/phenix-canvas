//! Standard composition usage recipes; external tools can add ordinary scenarios.
use super::*;
/// Each tutorial step and its expectation live together. Existing focused
/// unit tests still cover edge cases independently of these walkthroughs.
pub fn scenarios()->Vec<Scenario>{
    use Check::*;
    let ellipse="phenix.geometry.ellipse-tool";
    let rectangle="phenix.geometry.rectangle-tool";
    let cubic="phenix.paths.cubic-tool";
    let circle="phenix.geometry.construct.circle";
    let table="phenix.table.create";
    let pen=canvas_ink::TOOL;
    let cal="phenix.geometry.calibrate";
    let frame="phenix.geometry.measurement-frame-tool";
    let mut arc=vec![];
    for (i,a) in (0..=90).step_by(5).chain((45..=85).rev().step_by(5)).enumerate(){
        let angle=(a as f64).to_radians();
        let pressure=if i<=18{0.2+0.4*a as f64/90.}else{1.};
        let mut s=PointerSample::new(point(240.+90.*angle.cos(),210.+90.*angle.sin()),pressure);
        s.time_ms=Some(i as f64*16.);arc.push(s);
    }
    // Explicit angle sequence: 0..90, then 85..45, all one gesture.
    let mut trace=gesture(pen,"Follow the circle, then retrace to shorten the arc.",arc,true,2)
        .check(LastPressure(1,0.4)).check(LastPoint(1,point(240.+90./2f64.sqrt(),210.+90./2f64.sqrt())));
    if let Action::Gesture{samples,checkpoints}=&mut trace.action{
        *checkpoints=vec![
            Checkpoint{count:19,description:"Trace forward to 90°",label:Some("90.00°")},
            Checkpoint{count:samples.len(),description:"Same stroke: retrace to 45°",label:Some("45.00°")},
        ];
    }
    let mut result=vec![
        Scenario{id:"ellipse-aligned",primary_tool:ellipse,mode:"Axis aligned",title:"Ellipse · axis aligned",goal:"Draw one diagonal of the enclosing rectangle.",steps:vec![
            drag(ellipse,"Drag between opposite corners of the bounds.",(100.,125.),(400.,325.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",100.))
                .check(WorldPoint(0,point(0.,0.),point(250.,225.))),
        ]},
        Scenario{id:"ellipse-rotated-radius",primary_tool:ellipse,mode:"Free orientation / radius",title:"Ellipse · free orientation (radius)",goal:"Set the first radius and orientation, then the perpendicular radius.",steps:vec![
            settings(ellipse,"Enable Free orientation; keep First axis uses diameter off.",json!({"free_orientation":true,"diameter":false}),0),
            drag(ellipse,"Stroke 1: center to first radius.",(220.,220.),(310.,340.),false,0).check(Pending(true)),
            drag(ellipse,"Stroke 2: choose perpendicular radius.",(156.,268.),(156.,268.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",80.))
                .check(WorldPoint(0,point(150.,0.),point(310.,340.))).check(Pending(false)),
        ]},
        Scenario{id:"ellipse-rotated-diameter",primary_tool:ellipse,mode:"Free orientation / diameter",title:"Ellipse · free orientation (diameter)",goal:"Choose both ends of the first diameter before setting the second radius.",steps:vec![
            settings(ellipse,"Enable Free orientation and First axis uses diameter.",json!({"free_orientation":true,"diameter":true}),0),
            drag(ellipse,"Stroke 1: drag across the complete first diameter.",(130.,130.),(310.,370.),false,0).check(Pending(true)),
            drag(ellipse,"Stroke 2: tap the perpendicular radius.",(156.,298.),(156.,298.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",80.))
                .check(WorldPoint(0,point(0.,0.),point(220.,250.))),
        ]},
        Scenario{id:"rectangle-quick",primary_tool:rectangle,mode:"Axis aligned",title:"Rectangle · quick drawing",goal:"Create an axis-aligned rectangle in a single gesture.",steps:vec![
            drag(rectangle,"Drag the bounding diagonal.",(105.,120.),(395.,345.),true,1)
                .check(Payload(0,"/start",json!({"x":105.,"y":120.})))
                .check(Payload(0,"/end",json!({"x":395.,"y":345.}))),
        ]},
        Scenario{id:"rectangle-boundaries",primary_tool:rectangle,mode:"Adjust four boundaries",title:"Rectangle · four boundaries",goal:"Start with rough bounds; align one edge without changing the others.",steps:vec![
            settings(rectangle,"Enable Adjust four boundaries.",json!({"boundaries":true}),0),
            drag(rectangle,"Stroke 1: draw rough bounds.",(120.,130.),(370.,330.),false,0).check(ConfirmAvailable),
            drag(rectangle,"Stroke 2: move the left line horizontally.",(120.,230.),(80.,250.),false,0).check(ConfirmAvailable),
            drag(rectangle,"Stroke 3: move the top line vertically.",(225.,130.),(240.,95.),false,0).check(ConfirmAvailable),
            Step{instruction:"Tap the confirmation checkmark to commit the rectangle.",tool:rectangle,action:Action::Confirm,changed:true,count:1,checks:vec![
                Payload(0,"/start",json!({"x":80.,"y":95.})),Payload(0,"/end",json!({"x":370.,"y":330.})),Pending(false)]},
        ]},
        Scenario{id:"rectangle-cancel",primary_tool:rectangle,mode:"Cancel draft",title:"Rectangle · cancel a draft",goal:"An unconfirmed construction must not become a document object.",steps:vec![
            settings(rectangle,"Enable Adjust four boundaries.",json!({"boundaries":true}),0),
            drag(rectangle,"Draw rough bounds.",(120.,130.),(370.,330.),false,0).check(ConfirmAvailable),
            Step{instruction:"Tap Cancel instead of Confirm.",tool:rectangle,action:Action::Cancel,changed:false,count:0,checks:vec![Pending(false)]},
        ]},
        Scenario{id:"bezier",primary_tool:cubic,mode:"Two tangents",title:"Bézier · two tangents",goal:"Draw two anchor-to-handle gestures; the second points inward toward the curve.",steps:vec![
            drag(cubic,"Stroke 1: drag the start anchor toward its tangent.",(85.,290.),(175.,95.),false,0).check(Pending(true)),
            drag(cubic,"Stroke 2: drag the end anchor toward its tangent.",(430.,290.),(345.,115.),true,1)
                .check(Payload(0,"/points",json!([{"x":85.,"y":290.},{"x":175.,"y":95.},{"x":345.,"y":115.},{"x":430.,"y":290.}])))
                .check(Pending(false)),
        ]},
        Scenario{id:"table-resize",primary_tool:table,mode:"Resize columns",title:"Table · create, write and resize",goal:"Change a column width while attached ink moves with its cell.",steps:vec![
            settings(table,"Set Rows and Columns to 2.",json!({"rows":2.,"columns":2.}),0),
            drag(table,"Stroke 1: drag the table bounds.",(100.,100.),(300.,300.),true,1).check(Number(0,"/columns/0/size",100.)),
            drag(pen,"Stroke 2: write inside the top-right cell.",(225.,125.),(250.,145.),true,2),
            drag(table,"Stroke 3: return to Table and drag the first divider right.",(200.,150.),(240.,150.),true,2)
                .check(Number(0,"/columns/0/size",140.)).check(AttachedShift(1,40.)),
        ]},
        Scenario{id:"guide-retrace",primary_tool:pen,mode:"Follow guides / reversible",title:"Construction circle · reversible tracing",goal:"The preview shrinks on retrace and retains original pressure.",steps:vec![
            drag(circle,"Stroke 1: drag from center to radius to create the guide.",(240.,210.),(330.,210.),true,1).label("R 90.00 u"),
            settings(pen,"Enable Follow construction guides and Retrace to shorten guided strokes.",json!({"follow_guides":true,"reversible_guides":true}),1),
            trace,
        ]},
        Scenario{id:"calibration",primary_tool:cal,mode:"Known length / frame",title:"Calibration · independent frame scale",goal:"A known distance calibrates the frame rather than the entire notebook.",steps:vec![
            panel(cal,"Choose Centimeters in Calibration.",Some(json!("cm")),None,None,true,0),
            panel(cal,"Set the document scale to 5 canvas units per cm.",Some(json!("document")),Some("Set canvas units per displayed unit"),Some("5"),true,0),
            drag(frame,"Draw a measurement frame.",(100.,100.),(400.,400.),true,1),
            drag(cal,"Drag a 100-unit known reference inside the frame.",(150.,150.),(250.,150.),false,1),
            panel(cal,"Enter the known reference length of 5 cm.",Some(json!("reference")),Some("Enter known length"),Some("5"),true,1)
                .check(Number(0,"/units_per_mm",2.)),
            drag(circle,"Draw a 40-unit radius inside the frame; read 2 cm.",(220.,250.),(260.,250.),true,2).label("R 2.00 cm"),
        ]},
        Scenario{id:"circle-quick",primary_tool:canvas_geometry::TOOL,mode:"Center and radius",title:"Circle · quick drawing",goal:"Drag from the center to the radius.",steps:vec![
            drag(canvas_geometry::TOOL,"Drag center to circumference.",(250.,220.),(350.,220.),true,1).check(Number(0,"/radius",100.)).check(Type(0,"phenix.geometry.circle")),
        ]},
        Scenario{id:"line-quick",primary_tool:"phenix.geometry.line-tool",mode:"Endpoints",title:"Line · endpoints",goal:"Draw a straight line between two points.",steps:vec![
            drag("phenix.geometry.line-tool","Drag start to end.",(100.,130.),(380.,300.),true,1).check(Payload(0,"/end",json!({"x":380.,"y":300.}))),
        ]},
        Scenario{id:"oval-aligned",primary_tool:"phenix.geometry.oval-tool",mode:"Axis aligned",title:"Oval · bounding diagonal",goal:"Draw the bounding rectangle of a capsule.",steps:vec![
            drag("phenix.geometry.oval-tool","Drag the bounding diagonal.",(90.,145.),(410.,305.),true,1).check(Type(0,"phenix.geometry.oval")).check(WorldPoint(0,point(0.,0.),point(250.,225.))),
        ]},
        Scenario{id:"oval-rotated",primary_tool:"phenix.geometry.oval-tool",mode:"Free orientation / radius",title:"Oval · rotated",goal:"Set the major direction, then the perpendicular radius.",steps:vec![
            settings("phenix.geometry.oval-tool","Enable Free orientation.",json!({"free_orientation":true}),0),
            drag("phenix.geometry.oval-tool","Drag center to end of long axis.",(220.,220.),(310.,340.),false,0).check(Pending(true)),
            drag("phenix.geometry.oval-tool","Tap to set the short radius.",(156.,268.),(156.,268.),true,1).check(Type(0,"phenix.geometry.oval")).check(Number(0,"/end/y",80.)),
        ]},
        Scenario{id:"rectangle-rotated",primary_tool:rectangle,mode:"Free orientation",title:"Rectangle · rotated",goal:"Set a first edge, then perpendicular height.",steps:vec![
            settings(rectangle,"Enable Free orientation.",json!({"free_orientation":true}),0),
            drag(rectangle,"Draw the first edge.",(140.,150.),(230.,270.),false,0).check(Pending(true)),
            drag(rectangle,"Choose the perpendicular height.",(76.,198.),(76.,198.),true,1).check(Number(0,"/end/x",150.)).check(Number(0,"/end/y",80.)),
        ]},
        Scenario{id:"table-alignment",primary_tool:table,mode:"Cell range alignment",title:"Table · cell-range alignment",goal:"Select a range and change its horizontal and vertical alignment.",steps:vec![
            settings(table,"Set Rows and Columns to 3.",json!({"rows":3.,"columns":3.}),0),
            drag(table,"Create the table.",(100.,100.),(400.,400.),true,1),
            drag(table,"Tap the alignment mode button below the table.",(162.5,425.),(162.5,425.),false,1),
            drag(table,"Drag across the top-left four cells.",(150.,150.),(250.,250.),false,1),
            drag(table,"Tap the lower-right region of the alignment selector.",(470.,220.),(470.,220.),true,1)
                .check(Payload(0,"/alignment/1:4/horizontal",json!("end"))).check(Payload(0,"/alignment/2:5/vertical",json!("end"))),
        ]},
        Scenario{id:"eraser",primary_tool:canvas_ink::ERASE,mode:"Whole ink stroke",title:"Eraser · erase ink, preserve geometry",goal:"Sweep across an ink stroke over a shape.",steps:vec![
            drag(canvas_geometry::TOOL,"Create a circle.",(230.,220.),(330.,220.),true,1),
            drag(pen,"Draw an ink stroke across the circle.",(100.,220.),(360.,220.),true,2),
            drag(canvas_ink::ERASE,"Sweep across the stroke.",(230.,190.),(230.,250.),true,1).check(Type(0,"phenix.geometry.circle")),
        ]},
        Scenario{id:"pan",primary_tool:"phenix.navigation.pan",mode:"Drag",title:"Pan · move the viewport",goal:"Move the canvas without changing document objects.",steps:vec![
            drag(canvas_geometry::TOOL,"Draw a circle.",(200.,210.),(260.,210.),true,1),
            drag("phenix.navigation.pan","Drag the canvas right and down.",(320.,120.),(380.,170.),false,1).check(ViewOffset(point(60.,50.))),
        ]},
        Scenario{id:"zoom",primary_tool:"phenix.navigation.zoom",mode:"Anchored drag",title:"Zoom · drag around an anchor",goal:"Zoom around the initial pointer position without editing the document.",steps:vec![
            drag(canvas_geometry::TOOL,"Draw a circle.",(230.,220.),(290.,220.),true,1),
            drag("phenix.navigation.zoom","Drag upward from the desired zoom anchor.",(230.,220.),(230.,130.),false,1)
                .check(Custom(|e,_,_|{near(e.view().scale,0.5f64.exp());near_point(e.view().to_document(point(230.,220.)),point(230.,220.));Ok(())})),
        ]},
        Scenario{id:"select-move",primary_tool:"phenix.selection.select",mode:"Select and move",title:"Select · move an object",goal:"Select a circle and translate it.",steps:vec![
            drag(canvas_geometry::TOOL,"Create a circle.",(200.,200.),(250.,200.),true,1),
            drag("phenix.selection.select","Tap the edge of the circle.",(250.,200.),(250.,200.),false,1).check(Selection(1)),
            drag("phenix.selection.select","Drag the selected circle from its interior.",(200.,200.),(260.,240.),true,1).check(WorldPoint(0,point(200.,200.),point(260.,240.))),
        ]},
        Scenario{id:"delete",primary_tool:"phenix.selection.delete",mode:"Delete selection",title:"Delete · selected object",goal:"Delete only the selected object.",steps:vec![
            drag(canvas_geometry::TOOL,"Create a circle.",(190.,200.),(240.,200.),true,1),
            drag(pen,"Draw a separate stroke.",(330.,160.),(390.,210.),true,2),
            drag("phenix.selection.select","Tap the circle edge.",(240.,200.),(240.,200.),false,2).check(Selection(1)),
            command("phenix.selection.delete","Invoke Delete.",Value::Null,true,1).check(Type(0,canvas_ink::TYPE)),
        ]},
        Scenario{id:"layers",primary_tool:"phenix.layers.manage",mode:"Add and hide",title:"Layers · isolate ink",goal:"Create a layer, draw into it, then hide it.",steps:vec![
            drag(pen,"Draw on the initial layer.",(100.,130.),(400.,130.),true,1),
            panel("phenix.layers.manage","Open Layers and choose Add layer.",None,Some("Add layer"),None,true,1),
            drag(pen,"Draw a second stroke on the new active layer.",(100.,300.),(400.,300.),true,2).check(Custom(|e,_,_|{assert_ne!(e.document().objects()[0].layer,e.document().objects()[1].layer);Ok(())})),
            panel("phenix.layers.manage","Hide the new layer.",Some(json!({"label":"Layer 2"})),Some("Hide"),None,true,2).check(Visible(1)),
            panel("phenix.layers.manage","Show the new layer again.",Some(json!({"label":"Layer 2"})),Some("Show"),None,true,2).check(Visible(2)),
        ]},
    ];
    // Same pressure sweep for every registered standard brush preset. The
    // actual tool id owns the settings and rendering; no per-brush drawing code.
    for (id,tool,title) in [
        ("ink-usage",canvas_ink::TOOL,"Ink pen"),
        ("fineliner-usage",canvas_ink::FINELINER,"Fineliner"),
        ("graphite-usage",canvas_ink::PENCIL,"Graphite"),
        ("grease-usage",canvas_ink::GREASE_PENCIL,"Grease pencil"),
        ("watercolor-usage",canvas_ink::WATERCOLOR_PENCIL,"Watercolor pencil"),
        ("highlighter-usage",canvas_ink::HIGHLIGHT,"Highlighter"),
    ]{
        let mut input=vec![];
        for i in 0..=72{
            let t=i as f64/72.;
            let mut p=PointerSample::new(point(85.+350.*t,225.+50.*(t*std::f64::consts::TAU).sin()),0.1+0.9*(t*std::f64::consts::PI).sin());
            p.time_ms=Some(i as f64*16.);input.push(p);
        }
        let mut stroke=gesture(tool,"Draw a curved stroke, increasing and then reducing pressure.",input,true,1)
            .check(Type(0,canvas_ink::TYPE)).check(PreviewEqualsCommit(0));
        if let Action::Gesture{samples,checkpoints}=&mut stroke.action{
            *checkpoints=vec![Checkpoint{count:37,description:"Mid-stroke",label:None},Checkpoint{count:samples.len(),description:"Before release",label:None}];
        }
        result.push(Scenario{id,primary_tool:tool,mode:"Default freehand",title,goal:"Draw with the current default brush settings.",steps:vec![stroke]});
    }
    result
}
