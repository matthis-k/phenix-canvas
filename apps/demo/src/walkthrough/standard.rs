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
            settings(ellipse,"Choose Radius first · free angle.",json!({"construction_mode":"radius"}),0),
            drag(ellipse,"Stroke 1: center to first radius.",(220.,220.),(310.,340.),false,0).check(Pending(true)),
            drag(ellipse,"Stroke 2: choose perpendicular radius.",(156.,268.),(156.,268.),true,1)
                .check(Number(0,"/axis/x",150.)).check(Number(0,"/minor",80.))
                .check(WorldPoint(0,point(150.,0.),point(310.,340.))).check(Pending(false)),
        ]},
        Scenario{id:"ellipse-rotated-diameter",primary_tool:ellipse,mode:"Free orientation / diameter",title:"Ellipse · free orientation (diameter)",goal:"Choose both ends of the first diameter before setting the second radius.",steps:vec![
            settings(ellipse,"Choose Diameter first · free angle.",json!({"construction_mode":"diameter"}),0),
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
            settings(rectangle,"Choose Four boundaries · rotatable draft.",json!({"construction_mode":"boundaries"}),0),
            drag(rectangle,"Stroke 1: draw rough bounds.",(120.,130.),(370.,330.),false,0).check(ConfirmAvailable),
            drag(rectangle,"Stroke 2: move the left line horizontally.",(120.,230.),(80.,250.),false,0).check(ConfirmAvailable),
            drag(rectangle,"Stroke 3: move the top line vertically.",(225.,130.),(240.,95.),false,0).check(ConfirmAvailable),
            Step{instruction:"Tap the confirmation checkmark to commit the rectangle.",tool:rectangle,action:Action::Confirm,changed:true,count:1,checks:vec![
                Payload(0,"/start",json!({"x":80.,"y":95.})),Payload(0,"/end",json!({"x":370.,"y":330.})),Pending(false)]},
        ]},
        Scenario{id:"rectangle-cancel",primary_tool:rectangle,mode:"Cancel draft",title:"Rectangle · cancel a draft",goal:"An unconfirmed construction must not become a document object.",steps:vec![
            settings(rectangle,"Choose Four boundaries · rotatable draft.",json!({"construction_mode":"boundaries"}),0),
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
            settings("phenix.geometry.oval-tool","Choose Radius first · free angle.",json!({"construction_mode":"radius"}),0),
            drag("phenix.geometry.oval-tool","Drag center to end of long axis.",(220.,220.),(310.,340.),false,0).check(Pending(true)),
            drag("phenix.geometry.oval-tool","Tap to set the short radius.",(156.,268.),(156.,268.),true,1).check(Type(0,"phenix.geometry.oval")).check(Number(0,"/end/y",80.)),
        ]},
        Scenario{id:"rectangle-rotated",primary_tool:rectangle,mode:"Free orientation",title:"Rectangle · rotated",goal:"Set a first edge, then perpendicular height.",steps:vec![
            settings(rectangle,"Choose Base and height · free angle.",json!({"construction_mode":"edge"}),0),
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
    result.extend([
        Scenario{id:"oval-rotated-diameter",primary_tool:"phenix.geometry.oval-tool",mode:"Free orientation / diameter",title:"Oval · diameter first",goal:"Set both ends of the first diameter, then the second radius.",steps:vec![
            settings("phenix.geometry.oval-tool","Choose Diameter first · free angle.",json!({"construction_mode":"diameter"}),0),
            drag("phenix.geometry.oval-tool","Stroke 1: drag across the full diameter.",(130.,130.),(310.,370.),false,0).check(Pending(true)),
            drag("phenix.geometry.oval-tool","Stroke 2: tap the perpendicular radius.",(156.,298.),(156.,298.),true,1).check(Number(0,"/end/x",150.)).check(Number(0,"/end/y",80.)),
        ]},
        Scenario{id:"measurement-frame",primary_tool:frame,mode:"Frame bounds",title:"Measurement frame · create",goal:"Create a local measurement region.",steps:vec![
            drag(frame,"Draw the bounding diagonal.",(100.,100.),(400.,350.),true,1).check(Type(0,"phenix.geometry.measurement-frame")).check(Payload(0,"/rect",json!([100.,100.,300.,250.]))),
        ]},
        Scenario{id:"lasso",primary_tool:"phenix.selection.lasso",mode:"Freeform enclosure",title:"Lasso · select one object",goal:"Enclose one mark without selecting the other.",steps:vec![
            drag(pen,"Draw a first stroke.",(110.,160.),(190.,160.),true,1),
            drag(pen,"Draw a second stroke.",(320.,280.),(390.,280.),true,2),
            gesture("phenix.selection.lasso","Draw a closed loop around the first stroke.",samples(&[(80.,120.),(230.,120.),(230.,210.),(80.,210.),(80.,120.)]),false,2).check(Selection(1)),
        ]},
        Scenario{id:"rotate",primary_tool:"phenix.selection.rotate",mode:"Rotate selected object",title:"Rotate · selected geometry",goal:"Rotate a rectangle around its center without changing its payload.",steps:vec![
            drag(rectangle,"Draw the rectangle.",(150.,180.),(350.,260.),true,1),
            drag("phenix.selection.select","Tap the rectangle.",(250.,180.),(250.,180.),false,1).check(Selection(1)),
            drag("phenix.selection.rotate","Drag around the selected center.",(250.,120.),(350.,220.),true,1).check(Custom(|e,b,_|{assert_eq!(e.document().objects()[0].payload,b.objects()[0].payload);assert_ne!(e.document().objects()[0].transform,b.objects()[0].transform);Ok(())})),
        ]},
        Scenario{id:"table-row-resize",primary_tool:table,mode:"Resize row",title:"Table · resize row",goal:"Move the first horizontal divider.",steps:vec![
            drag(table,"Create a two-by-two table.",(100.,100.),(350.,350.),true,1),
            drag(table,"Drag the first horizontal divider downward.",(220.,225.),(220.,260.),true,1).check(Number(0,"/rows/0/size",160.)),
        ]},
        Scenario{id:"table-column-count",primary_tool:table,mode:"Insert and remove columns",title:"Table · column structure",goal:"Add and remove a column through the structural controls.",steps:vec![
            drag(table,"Create a two-by-two table.",(100.,100.),(300.,300.),true,1),
            drag(table,"Tap Columns mode.",(137.5,325.),(137.5,325.),false,1),
            drag(table,"Tap plus at the middle boundary.",(200.,75.),(200.,75.),true,1).check(Custom(|e,_,_|{assert_eq!(e.document().objects()[0].payload["columns"].as_array().unwrap().len(),3);Ok(())})),
            drag(table,"Tap minus at the first column center.",(150.,75.),(150.,75.),true,1).check(Custom(|e,_,_|{assert_eq!(e.document().objects()[0].payload["columns"].as_array().unwrap().len(),2);Ok(())})),
        ]},
        Scenario{id:"table-row-count",primary_tool:table,mode:"Insert and remove rows",title:"Table · row structure",goal:"Add and remove a row through the structural controls.",steps:vec![
            drag(table,"Create a two-by-two table.",(100.,100.),(300.,300.),true,1),
            drag(table,"Tap Rows mode.",(112.5,325.),(112.5,325.),false,1),
            drag(table,"Tap plus at the middle row boundary.",(75.,200.),(75.,200.),true,1).check(Custom(|e,_,_|{assert_eq!(e.document().objects()[0].payload["rows"].as_array().unwrap().len(),3);Ok(())})),
            drag(table,"Tap minus at the first row center.",(75.,150.),(75.,150.),true,1).check(Custom(|e,_,_|{assert_eq!(e.document().objects()[0].payload["rows"].as_array().unwrap().len(),2);Ok(())})),
        ]},
    ]);
    for (id,tool,title) in [("ellipse-boundaries",ellipse,"Ellipse · four boundaries"),("oval-boundaries","phenix.geometry.oval-tool","Oval · four boundaries")]{
        result.push(Scenario{id,primary_tool:tool,mode:"Adjust four boundaries",title,goal:"Adjust independent bounds before confirming.",steps:vec![
            settings(tool,"Choose Four boundaries · rotatable draft.",json!({"construction_mode":"boundaries"}),0),
            drag(tool,"Draw rough bounds.",(120.,130.),(370.,330.),false,0).check(ConfirmAvailable),
            drag(tool,"Move the left boundary left.",(120.,230.),(80.,230.),false,0).check(ConfirmAvailable),
            drag(tool,"Move the top boundary upward.",(225.,130.),(225.,95.),false,0).check(ConfirmAvailable),
            Step{instruction:"Confirm the adjusted shape.",tool,action:Action::Confirm,changed:true,count:1,checks:vec![WorldPoint(0,point(0.,0.),point(225.,212.5)),Pending(false)]},
        ]});
    }
    // Reference tools delegate to the same capture policies. Reuse the actual
    // gesture recipes and check the extra nonprinting/reference behavior.
    for (source,id,tool,title,ty) in [
        ("circle-quick","construct-circle","phenix.geometry.construct.circle","Construct circle","phenix.geometry.guide.circle"),
        ("line-quick","construct-line","phenix.geometry.construct.line","Construct line","phenix.geometry.guide.line"),
        ("bezier","construct-bezier","phenix.paths.construct.cubic","Construct Bézier","phenix.paths.guide.cubic"),
        ("rectangle-quick","construct-rectangle-quick","phenix.geometry.construct.rectangle","Construct rectangle · AABB","phenix.geometry.guide.rectangle"),
        ("rectangle-rotated","construct-rectangle-rotated","phenix.geometry.construct.rectangle","Construct rectangle · rotated","phenix.geometry.guide.rectangle"),
        ("rectangle-boundaries","construct-rectangle-boundaries","phenix.geometry.construct.rectangle","Construct rectangle · boundaries","phenix.geometry.guide.rectangle"),
        ("ellipse-aligned","construct-ellipse-quick","phenix.geometry.construct.ellipse","Construct ellipse · AABB","phenix.geometry.guide.ellipse"),
        ("ellipse-rotated-radius","construct-ellipse-radius","phenix.geometry.construct.ellipse","Construct ellipse · radius","phenix.geometry.guide.ellipse"),
        ("ellipse-rotated-diameter","construct-ellipse-diameter","phenix.geometry.construct.ellipse","Construct ellipse · diameter","phenix.geometry.guide.ellipse"),
        ("ellipse-boundaries","construct-ellipse-boundaries","phenix.geometry.construct.ellipse","Construct ellipse · boundaries","phenix.geometry.guide.ellipse"),
        ("oval-aligned","construct-oval-quick","phenix.geometry.construct.oval","Construct oval · AABB","phenix.geometry.guide.oval"),
        ("oval-rotated","construct-oval-radius","phenix.geometry.construct.oval","Construct oval · radius","phenix.geometry.guide.oval"),
        ("oval-rotated-diameter","construct-oval-diameter","phenix.geometry.construct.oval","Construct oval · diameter","phenix.geometry.guide.oval"),
        ("oval-boundaries","construct-oval-boundaries","phenix.geometry.construct.oval","Construct oval · boundaries","phenix.geometry.guide.oval"),
    ]{
        let mut guide=result.iter().find(|s|s.id==source).unwrap().clone();
        guide.id=id;guide.primary_tool=tool;guide.title=title;
        guide.goal="Create an editable construction reference rather than visible document ink.";
        for step in &mut guide.steps{
            step.tool=tool;
            step.checks.retain(|c|!matches!(c,Type(..)));
        }
        let last=guide.steps.last_mut().unwrap();
        last.checks.push(Type(0,ty));last.checks.push(Custom(|e,_,tool|{
            assert!(e.render()?.groups.iter().all(|g|g.1.is_empty()),"reference must not render as document ink");
            assert!(!e.overlay(tool)?.is_empty(),"reference must be visible when editing");Ok(())
        }));
        result.push(guide);
    }
    result.push(Scenario{id:"oval-axis-crossing",primary_tool:"phenix.geometry.oval-tool",mode:"Resize across aspect ratio",title:"Oval · horizontal → circle → vertical",goal:"Keep the first and second construction axes stable while the rounded ends switch sides.",steps:vec![
        settings("phenix.geometry.oval-tool","Choose Radius first · free angle.",json!({"construction_mode":"radius"}),0),
        drag("phenix.geometry.oval-tool","Draw the first radius horizontally.",(250.,225.),(350.,225.),false,0),
        drag("phenix.geometry.oval-tool","Tap to set the second radius.",(250.,275.),(250.,275.),true,1).check(Number(0,"/end/x",100.)).check(Number(0,"/end/y",50.)),
        drag("phenix.geometry.oval-tool","Drag the second radius until both radii match.",(250.,275.),(250.,325.),true,1).check(Number(0,"/end/y",100.)),
        drag("phenix.geometry.oval-tool","Continue dragging that same axis to make the oval vertical.",(250.,325.),(250.,365.),true,1).check(Number(0,"/end/x",100.)).check(Number(0,"/end/y",140.)),
        drag("phenix.geometry.oval-tool","The same second-axis handle still works when moving back.",(250.,365.),(250.,275.),true,1).check(Number(0,"/end/y",50.)),
    ]});
    result.push(Scenario{id:"rectangle-conversion",primary_tool:rectangle,mode:"Convert representation",title:"Rectangle · diagonal → base/height → diagonal",goal:"Convert an aligned rectangle between diagonal and base/height representations without changing its outline.",steps:vec![
        drag(rectangle,"Draw an aligned rectangle.",(125.,160.),(375.,300.),true,1).check(Payload(0,"/mode",json!("aabb"))),
        Step{instruction:"Hold the rectangle and choose Convert to Base and height.",tool:rectangle,action:Action::Context{at:point(250.,160.),label:"Convert to Base and height"},changed:true,count:1,checks:vec![Payload(0,"/mode",json!("edge"))]},
        drag(rectangle,"Drag the height handle outward.",(250.,300.),(250.,320.),true,1).check(Number(0,"/end/y",320.)),
        Step{instruction:"Hold the rectangle and choose Convert to Diagonal bounds.",tool:rectangle,action:Action::Context{at:point(250.,220.),label:"Convert to Diagonal bounds"},changed:true,count:1,checks:vec![Payload(0,"/mode",json!("aabb"))]},
    ]});
    result.push(Scenario{id:"oval-aabb-crossing",primary_tool:"phenix.geometry.oval-tool",mode:"Resize diagonal across aspect ratio",title:"Oval · diagonal resize",goal:"Hold the opposite corner fixed while the capsule passes through a circle.",steps:vec![
        drag("phenix.geometry.oval-tool","Draw an oval from the bounds diagonal.",(110.,150.),(350.,250.),true,1).check(Payload(0,"/mode",json!("aabb"))),
        drag("phenix.geometry.oval-tool","Drag the lower-right corner down to make a square.",(350.,250.),(350.,390.),true,1).check(Custom(|e,_,_|{let o=&e.document().objects()[0];let v=&o.payload;near(v["end"]["y"].as_f64().unwrap()-v["start"]["y"].as_f64().unwrap(),240.);Ok(())})),
        drag("phenix.geometry.oval-tool","Drag the same corner farther down.",(350.,390.),(350.,430.),true,1).check(Custom(|e,_,_|{let o=&e.document().objects()[0];let v=&o.payload;near(v["end"]["y"].as_f64().unwrap()-v["start"]["y"].as_f64().unwrap(),280.);Ok(())})),
    ]});
    for (id,tool,title) in [
        ("rectangle-draft-rotation",rectangle,"Rectangle · rotate draft"),
        ("ellipse-draft-rotation",ellipse,"Ellipse · rotate draft"),
        ("oval-draft-rotation","phenix.geometry.oval-tool","Oval · rotate draft"),
        ("construct-rectangle-draft-rotation","phenix.geometry.construct.rectangle","Construct rectangle · rotate draft"),
        ("construct-ellipse-draft-rotation","phenix.geometry.construct.ellipse","Construct ellipse · rotate draft"),
        ("construct-oval-draft-rotation","phenix.geometry.construct.oval","Construct oval · rotate draft"),
    ]{
        result.push(Scenario{id,primary_tool:tool,mode:"Four boundaries / rotate before commit",title,goal:"Rotate the uncommitted frame, resize in its local axes, then confirm.",steps:vec![
            settings(tool,"Choose Four boundaries · rotatable draft.",json!({"construction_mode":"boundaries"}),0),
            drag(tool,"Draw the rough bounds.",(100.,150.),(300.,250.),false,0).check(ConfirmAvailable),
            drag(tool,"Drag the rotation handle a quarter turn.",(200.,126.),(274.,200.),false,0).check(ConfirmAvailable),
            drag(tool,"Drag the rotated right boundary outward.",(200.,300.),(215.,340.),false,0).check(ConfirmAvailable),
            Step{instruction:"Confirm the rotated draft.",tool,action:Action::Confirm,changed:true,count:1,checks:vec![Payload(0,"/mode",json!("boundaries")),Custom(|e,_,_|{near(e.document().objects()[0].transform.0[0],0.);near(e.document().objects()[0].transform.0[1],1.);Ok(())})]},
        ]});
    }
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
