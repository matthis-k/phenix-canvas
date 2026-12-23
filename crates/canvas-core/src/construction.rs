//! Optional construction adapter. Plugins define geometry, not pointer lifecycles.
use super::*;
use serde_json::json;
mod capture;
pub use capture::*;
mod tool;
pub use tool::*;
mod frame;
pub use frame::*;
mod adjust;
pub use adjust::*;
mod draw;
pub use draw::*;

/// Closed input vocabulary, not a list of shapes. Endpoint strokes may also
/// be entered with two taps; tangent strokes preserve the raw direction.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub enum Capture { Point, Endpoints, Tangent }

impl Capture { fn arity(self)->usize {if self==Self::Point{1}else{2}} }
#[derive(Clone,Debug,Serialize,Deserialize)]
pub struct ObjectDraft {pub payload:Value,pub transform:Transform}

impl ObjectDraft {
    pub fn local(payload:Value)->Self{Self{payload,transform:Transform::default()}}

}

/// Reusable geometric interpretation of a first axis capture. The
/// provider selects center-to-extent or end-to-end semantics; all
/// subsequent perpendicular captures use the same local coordinate frame.
#[derive(Clone,Copy,Debug,PartialEq,Eq,Serialize,Deserialize)]
#[serde(rename_all="snake_case")]
pub enum AxisCaptureOrigin{Center,Diameter,Base}
#[derive(Clone,Copy,Debug)]
pub struct CapturedAxis{pub frame:Transform,pub extent:f64,pub origin:AxisCaptureOrigin}

impl CapturedAxis{
    pub fn new(a:Point,b:Point,origin:AxisCaptureOrigin)->Result<Self>{
        let center=if origin==AxisCaptureOrigin::Diameter{Point::new(a.x/2.+b.x/2.,a.y/2.+b.y/2.)}else{a};
        let d=b-center;let extent=d.hypot();
        if !extent.is_finite()||extent<=0.{return Err("invalid captured axis".into());}
        let frame=Transform::axis_frame(center,Point::new(d.x,d.y)).ok_or("invalid captured axis")?;
        Ok(Self{frame,extent,origin})
    }
    pub fn center(&self)->Point{self.frame.apply(Point::new(0.,0.))}
    pub fn signed_extent(&self,p:Point)->f64{self.frame.rigid_local(p).y}
    pub fn perpendicular_mapping(&self,format:MeasurementFormat)->CaptureSnap{
        CaptureSnap::extent(self.center(),Point::new(self.frame.0[2],self.frame.0[3]),format)
    }
    /// Uniform two-stage feedback: first axis, then the actual signed
    /// perpendicular extent, not the unconstrained pointer trajectory.
    pub fn guides(&self,a:Point,b:Point,q:Option<Point>,v:Viewport)->Vec<Primitive>{
        let stroke=|commands,width|Primitive::Path{commands,fill:None,stroke:Some(Stroke{color:Color(70,140,230),width,opacity:1.})};
        let mut out=vec![stroke(vec![PathCommand::Move(a),PathCommand::Line(b)],2./v.scale)];
        if let Some(q)=q{
            let h=self.signed_extent(q);let d=(7./v.scale).min(h.abs()/2.);let sign=h.signum();
            let x=if self.origin==AxisCaptureOrigin::Base{self.extent/2.}else{0.};
            let at=|x,y|self.frame.apply(Point::new(x,y));
            out.push(stroke(vec![PathCommand::Move(at(x,0.)),PathCommand::Line(at(x,h)),PathCommand::Move(at(x-d,h-sign*d)),PathCommand::Line(at(x,h)),PathCommand::Line(at(x+d,h-sign*d))],1./v.scale));
        }
        out
    }
}
const DIRECTION_SOURCE:&str="direction";
pub(crate) const BASE_ORIGIN:&str="base-origin";
pub(crate) const BASE_DIRECTION:&str="base-direction";
pub(crate) const BASE_HANDLE:&str="base";

/// What the selected construction method can take from a straight feature.
#[derive(Clone,Copy,Debug,PartialEq,Eq)]
enum BaselineReuse {
    /// The tapped vertex and a short oriented arm (e.g. Angle).
    Direction,
    /// The actual two endpoints of a finite segment.
    Segment,
    /// The midpoint and a tip of a finite segment for center+extent capture.
    CenteredSegment,
}

/// A first endpoint pair that can come from an existing guide instead of
/// a manual drag. The constructor determines how the input stays live.
#[derive(Clone,Copy,Debug)]
pub struct BaselineInput {
    mode:BaselineReuse,
    frame:Option<AxisCaptureOrigin>,
    hint:&'static str,
}

impl BaselineInput {
    /// Borrow an origin and direction. Bind both positions to native handles.
    pub const fn direction(hint:&'static str)->Self{
        Self{mode:BaselineReuse::Direction,frame:None,hint}
    }

    /// Borrow the two ends of a finite segment. Bind both positions to handles.
    pub const fn segment(hint:&'static str)->Self{
        Self{mode:BaselineReuse::Segment,frame:None,hint}
    }

    /// Borrow an axis as a unit. The core retains both ends and resolves the
    /// frame; the plugin rebuilds its local dimensions via apply_attached_axis.
    pub const fn axis(origin:AxisCaptureOrigin,hint:&'static str)->Self{
        let mode=match origin{
            AxisCaptureOrigin::Center=>BaselineReuse::CenteredSegment,
            AxisCaptureOrigin::Base|AxisCaptureOrigin::Diameter=>BaselineReuse::Segment,
        };
        Self{mode,frame:Some(origin),hint}
    }
}

/// An angle from the tangent at one persistent point of a contributed curve.
fn curve_axis(tangent:kurbo::Vec2,degrees:f64)->kurbo::Vec2{
    let (sin,cos)=degrees.to_radians().sin_cos();
    kurbo::Vec2::new(tangent.x*cos-tangent.y*sin,tangent.x*sin+tangent.y*cos)
}
#[derive(Clone,Debug,Serialize,Deserialize)]
pub(crate) struct DirectionBinding {
    pub from:String,
    pub to:String,
    pub degrees:f64,
    pub length:f64,
    #[serde(default,skip_serializing_if="std::ops::Not::not")]
    pub through_point:bool,
    /// Legacy through-point lines used `from` for their direction guide;
    /// a snapped origin needs a separate slot for that same guide.
    #[serde(default,skip_serializing_if="Option::is_none")]
    pub source:Option<String>,
}

impl DirectionBinding {
    pub(crate) fn source_key(&self)->&str{self.source.as_deref().unwrap_or(&self.from)}
    pub(crate) fn axis(&self,tangent:kurbo::Vec2)->kurbo::Vec2{curve_axis(tangent,self.degrees)}
    pub(crate) fn of(object:&Object)->Result<Option<Self>>{
        let Some(value)=object.construction.as_ref().and_then(|v|v.get("attached_direction"))else{return Ok(None);};
        let binding:Self=serde_json::from_value(value.clone())?;
        if binding.from==binding.to||binding.to.is_empty()
            ||binding.source.as_ref().is_some_and(|s|!binding.through_point||s!=DIRECTION_SOURCE||s==&binding.from||s==&binding.to)||!binding.degrees.is_finite()||!binding.length.is_finite()||binding.length==0.{
            return Err("invalid attached direction".into());
        }
        // Clipboard or a detach can deliberately omit the parent binding.
        Ok(object.geometry_bindings.contains_key(binding.source_key()).then_some(binding))
    }
}
// The placement changes where the origin comes from, not how the
// direction is defined. Both placements use the same signed guide angle.
#[derive(Clone,Copy,Debug)]
pub(crate) struct CurvePointer {
    degrees: f64,
    through_point: bool,
}

impl CurvePointer {
    fn through_point(self)->bool{self.through_point}
}

/// Declarative gesture and source rules for one construction method.
/// The adapter owns tap/drag arbitration, source lookup, preview, and commit.
#[derive(Clone,Copy,Debug)]
pub struct CaptureFlow {
    steps:&'static [Capture],
    bindings:&'static [(usize,&'static str)],
    baseline:Option<BaselineInput>,
    curve_direction:Option<(CurvePointer,&'static str,&'static str)>,
    defining_point:Option<&'static str>,
    crossing_point:Option<&'static str>,
}

impl CaptureFlow {
    pub const fn new(steps:&'static [Capture])->Self{
        Self{steps,bindings:&[],baseline:None,curve_direction:None,defining_point:None,crossing_point:None}
    }

    /// Map flattened capture slots to native geometry handles.
    pub const fn bind(mut self,bindings:&'static [(usize,&'static str)])->Self{
        self.bindings=bindings;self
    }

    pub const fn reuse_baseline(mut self,input:BaselineInput)->Self{
        self.baseline=Some(input);self
    }

    /// Capture one endpoint on a curve and constrain the second to its direction.
    pub const fn along_curve(mut self,degrees:f64,from:&'static str,to:&'static str)->Self{
        self.curve_direction=Some((CurvePointer{degrees,through_point:false},from,to));self
    }

    /// Pick a straight reference, then set the origin independently. The
    /// output borrows direction (and an initial length), not position.
    pub const fn through_point_offset(mut self,degrees:f64,from:&'static str,to:&'static str)->Self{
        self.curve_direction=Some((CurvePointer{degrees,through_point:true},from,to));self
    }

    /// Materialize an independent point only for a captured crossing.
    pub const fn crossing_point(mut self,type_id:&'static str)->Self{
        self.crossing_point=Some(type_id);self
    }

    /// Use a point provider for defining positions, even if not snapped.
    pub const fn defining_points(mut self,type_id:&'static str)->Self{
        self.defining_point=Some(type_id);self
    }

    pub const fn steps(&self)->&'static [Capture]{self.steps}

    pub const fn bindings(&self)->&'static [(usize,&'static str)]{self.bindings}

    fn baseline_mode(&self)->Option<BaselineReuse>{self.baseline.map(|b|b.mode)}

    fn attached_axis_origin(&self)->Option<AxisCaptureOrigin>{self.baseline.and_then(|b|b.frame)}

    fn baseline_hint(&self)->&'static str{
        self.baseline.map_or("Choose the next point",|b|b.hint)
    }

    fn crossing_type(&self)->Option<&'static str>{self.crossing_point.or(self.defining_point)}

    fn can_attach(&self)->bool{!self.bindings.is_empty()||self.baseline.is_some()||self.curve_direction.is_some()}

    fn validate(&self)->Result<()>{
        let slots:usize=self.steps.iter().map(|c|c.arity()).sum();
        if slots==0{return Err("construction flow has no captures".into());}
        for (i,(slot,key)) in self.bindings.iter().enumerate(){
            if *slot>=slots||key.is_empty()||matches!(*key,BASE_ORIGIN|BASE_DIRECTION|DIRECTION_SOURCE)
                ||self.bindings[..i].iter().any(|(s,k)|s==slot||k==key){
                return Err("invalid construction flow binding".into());
            }
        }
        if let Some((pointer,from,to))=self.curve_direction{
            if !pointer.degrees.is_finite()||
                self.steps.first()!=Some(&Capture::Endpoints)||self.baseline.is_some()||
                self.bindings.iter().any(|(slot,key)|*slot<2||*key==from||*key==to)||
                from.is_empty()||to.is_empty()||from==to||[from,to].iter().any(|k|matches!(*k,BASE_ORIGIN|BASE_DIRECTION|DIRECTION_SOURCE)){
                return Err("curve direction requires the first pair and its two dedicated handles".into());
            }
        }
        if let Some(b)=self.baseline{
            if self.steps.first()!=Some(&Capture::Endpoints){
                return Err("baseline requires an initial endpoint pair".into());
            }
            if b.frame.is_none()&&![0,1].iter().all(|index|self.bindings.iter().any(|(slot,_)|slot==index)){
                return Err("a borrowed baseline must have two defining handles".into());
            }
            if b.frame.is_some()&&self.bindings.iter().any(|(slot,_)|*slot<2){
                return Err("an attached axis already owns its first two capture slots".into());
            }
        }
        Ok(())
    }
}

/// Open behavior. No shape registry or privileged builtin implementation.
pub trait Construction: Send + Sync {
    fn object(&self)->&dyn ObjectType;
    /// A draft may remain editable after its initial capture. Controls use the
    /// same point/segment vocabulary as ordinary object editing.
    fn confirm_required(&self,_settings:&Value)->bool{false}
    fn draft_rotation_bounds(&self,_points:&[Point],_settings:&Value)->Option<[f64;4]>{None}
    fn draft_controls(&self,_points:&[Point],_settings:&Value,_view:Viewport)->Vec<CanvasControl>{vec![]}
    fn edit_draft(&self,_points:&[Point],_key:&str,_delta:Point,_settings:&Value)->Result<Vec<Point>>{Err("unknown draft control".into())}
    /// Method-specific capture guides in document coordinates; default to raw capture marks.
    fn capture_guides(&self,_points:&[Point],_settings:&Value,_view:Viewport)->Option<Vec<Primitive>>{None}
    /// Explicit lossless representation alternatives, with plugin-owned labels and settings.
    fn representations(&self)->Vec<(&'static str,Value)>{vec![]}
    /// Static vector assets in the same order as representations.
    fn representation_icons(&self)->Vec<ChoiceIcon>{vec![]}
    fn construction_parameters(&self)->Vec<Parameter>{vec![]}
    /// Gesture preferences do not become part of the persisted construction representation.
    fn capture_parameters(&self)->Vec<Parameter>{vec![]}
    /// Plugin-owned profile defaults for optional gesture-specific parameters.
    fn interaction_defaults(&self,_profile:InteractionProfile,_parameters:&mut [Parameter]){}
    /// Select a mathematical property mapping for this capture. A provider
    /// can supply data for a standard mapping or its own open implementation.
    /// Existing geometry targets take precedence over scalar quantization.
    fn capture_mapping(&self,_index:usize,_prior:&[Point],_settings:&Value,_format:MeasurementFormat)->Option<CaptureSnap>{None}
    /// Gesture-local tangent constraint. The snapped anchor is independent
    /// of whether a persistent position attachment is requested.
    fn constrain_tangent(&self,_index:usize,anchor:Point,raw:Point,_target:Option<&GeometryAnchor>,_samples:&[PointerSample],_ctx:&ToolRead<'_>,_settings:&Value)->Result<Point>{let _=anchor;Ok(raw)}
    /// Valid capture coordinates for a representation, owned by the shape.
    /// The adapter expands these into every supported capture gesture/device.
    /// None leaves the cells visibly missing rather than inventing geometry.
    fn scenario_points(&self,_settings:&Value)->Option<Vec<Point>>{None}
    /// Opt in only when all capture behavior, including tangent constraints,
    /// ignores pressure, tilt and timing. Unknown providers retain dynamics.
    fn scenario_position_only(&self)->bool{false}
    fn tool_id(&self)->&'static str;
    fn label(&self)->&'static str;
    fn icon(&self)->Option<&'static str>{None}
    fn surfaces(&self)->&'static [&'static str]{&[]}
    fn group(&self)->Option<ToolGroup>{None}
    fn tags(&self)->Vec<&'static str>{Vec::new()}
    fn capture_flow(&self,settings:&Value)->CaptureFlow;
    /// Optional semantic instruction per capture; generic wording is the fallback.
    fn capture_hint(&self,_step:usize,_settings:&Value)->Option<&'static str>{None}
    fn build(&self,points:&[Point],settings:&Value)->Result<ObjectDraft>;
    /// Finalize shape-owned semantics for an attached baseline. Preview
    /// geometry is identical; this only controls future constraint updates.
    fn finish_attached_baseline(&self,_shape:&mut ObjectDraft)->Result<()>{Ok(())}
    /// Optional paired reference codec for a quick shape. The visual
    /// provider, not the core or a brush, owns its appearance.
    fn linked_reference_type(&self)->Option<&'static str>{None}
    /// Optional outline controls, not a requirement for arbitrary objects.
    fn outline_color(&self)->Option<[u8;3]>{None}
    fn outline_parameters(&self)->Vec<Parameter>{
        self.outline_color().map_or_else(Vec::new, OutlineStyle::parameters)
    }
    /// Closed artwork providers may expose the shared solid drawing style.
    fn offers_solid_fill(&self)->bool{false}
    fn shows_references(&self)->bool{false}
    /// Whether this artwork tool offers explicit capture against paper.
    fn paper_snap_opt_in(&self)->bool{false}
    /// Reuse semantic anchor snapping for rigid translation of guides.
    fn snap_translation_anchors(&self)->bool{self.shows_references()}
}

/// Reusable adapter: an ordinary shape definition can instead be placed
/// as a reference, with its own contribution IDs and no visible paint.
pub struct ReferenceConstruction<S>{
    pub shape:S,pub object_id:&'static str,pub tool_id:&'static str,pub label:&'static str,
}

impl<S:Construction> ObjectType for ReferenceConstruction<S>{
    fn id(&self)->&'static str{self.object_id}
    fn reference_only(&self)->bool{true}
    fn validate(&self,s:u32,v:&Value)->Result<()>{self.shape.object().validate(s,v)}
    fn render(&self,_:u32,_:&Value,_:&mut Vec<Primitive>)->Result<()>{Ok(())}
    fn geometry(&self)->Option<&dyn GeometryProvider>{self.shape.object().geometry()}
    fn editing(&self)->Option<&dyn PayloadEditing>{self.shape.object().editing()}
    fn present(&self,s:PresentationSubject<'_>,out:&mut Presentation)->Result<()>{self.shape.object().present(s,out)}
    fn reference_paths(&self,s:u32,v:&Value)->Result<Option<Vec<Primitive>>>{
        let mut paths=vec![];self.shape.object().render(s,v,&mut paths)?;Ok(Some(paths))
    }
    fn source_paths(&self,s:u32,v:&Value)->Result<Option<Vec<Vec<PathCommand>>>>{
        if let Some(exact)=self.shape.object().source_paths(s,v)?{return Ok(Some(exact));}
        Ok(self.reference_paths(s,v)?.map(|paths|paths.into_iter().filter_map(|p|match p{
            Primitive::Path{commands,..}=>Some(commands),_=>None,
        }).collect()))
    }
}

impl<S:Construction> Construction for ReferenceConstruction<S>{
    fn object(&self)->&dyn ObjectType{self}
    fn confirm_required(&self,s:&Value)->bool{self.shape.confirm_required(s)}
    fn draft_rotation_bounds(&self,p:&[Point],s:&Value)->Option<[f64;4]>{self.shape.draft_rotation_bounds(p,s)}
    fn draft_controls(&self,p:&[Point],s:&Value,v:Viewport)->Vec<CanvasControl>{self.shape.draft_controls(p,s,v)}
    fn edit_draft(&self,p:&[Point],k:&str,d:Point,s:&Value)->Result<Vec<Point>>{self.shape.edit_draft(p,k,d,s)}
    fn capture_guides(&self,p:&[Point],s:&Value,v:Viewport)->Option<Vec<Primitive>>{self.shape.capture_guides(p,s,v)}
    fn representations(&self)->Vec<(&'static str,Value)>{self.shape.representations()}
    fn representation_icons(&self)->Vec<ChoiceIcon>{self.shape.representation_icons()}
    fn construction_parameters(&self)->Vec<Parameter>{self.shape.construction_parameters()}
    fn capture_parameters(&self)->Vec<Parameter>{self.shape.capture_parameters()}
    fn interaction_defaults(&self,profile:InteractionProfile,parameters:&mut [Parameter]){self.shape.interaction_defaults(profile,parameters)}
    fn capture_mapping(&self,index:usize,prior:&[Point],s:&Value,format:MeasurementFormat)->Option<CaptureSnap>{self.shape.capture_mapping(index,prior,s,format)}
    fn constrain_tangent(&self,index:usize,anchor:Point,raw:Point,target:Option<&GeometryAnchor>,samples:&[PointerSample],ctx:&ToolRead<'_>,s:&Value)->Result<Point>{self.shape.constrain_tangent(index,anchor,raw,target,samples,ctx,s)}
    fn scenario_points(&self,s:&Value)->Option<Vec<Point>>{self.shape.scenario_points(s)}
    fn scenario_position_only(&self)->bool{self.shape.scenario_position_only()}
    fn capture_flow(&self,s:&Value)->CaptureFlow{self.shape.capture_flow(s)}
    fn capture_hint(&self,step:usize,s:&Value)->Option<&'static str>{self.shape.capture_hint(step,s)}
    fn build(&self,p:&[Point],s:&Value)->Result<ObjectDraft>{self.shape.build(p,s)}
    fn finish_attached_baseline(&self,shape:&mut ObjectDraft)->Result<()>{self.shape.finish_attached_baseline(shape)}
    fn tool_id(&self)->&'static str{self.tool_id}
    fn label(&self)->&'static str{self.label}
    fn icon(&self)->Option<&'static str>{self.shape.icon()}
    fn surfaces(&self)->&'static [&'static str]{self.shape.surfaces()}
    fn group(&self)->Option<ToolGroup>{Some(ToolGroup{id:"canvas.construction.references",label:"Construction guides"})}
    fn tags(&self)->Vec<&'static str>{let mut tags=self.shape.tags();tags.push("guide");tags}
    fn shows_references(&self)->bool{true}
}

/// Contributions use the same registry as all other object and tool types.
pub fn register_reference<S:Construction+'static>(r:&mut phenix_plugin::Registrar,make:impl Fn()->S,object_id:&'static str,tool_id:&'static str,label:&'static str)->std::result::Result<(),phenix_plugin::Failure>{
    r.add(ObjectContribution(Box::new(ReferenceConstruction{shape:make(),object_id,tool_id,label})))?;
    r.add(ToolContribution(Box::new(ConstructionTool(ReferenceConstruction{shape:make(),object_id,tool_id,label}))))
}

/// Pure payload editing. Unlike document-context actions, a control here
/// computes a replacement payload from an absolute object-local position.
/// Both use the same presentation and hit-test vocabulary.
/// Numeric object properties are instance values, not insertion defaults.
#[derive(Clone,Debug,Serialize)]
pub struct GeometryProperty{
    pub key:&'static str,pub label:&'static str,pub value:f64,pub unit:&'static str,
    pub read_only_reason:Option<&'static str>,
    #[serde(skip_serializing_if="Vec::is_empty")]
    pub references:Vec<PropertyReference>,
    #[serde(skip_serializing_if="Vec::is_empty")]
    pub choices:Vec<GeometryPropertyChoice>,
    #[serde(skip_serializing_if="std::ops::Not::not")]
    pub toggle:bool,
}
#[derive(Clone,Debug,Serialize)]
pub struct GeometryPropertyChoice{pub value:f64,pub label:&'static str}
#[derive(Clone,Debug,Serialize)]
pub struct PropertyReference{pub key:&'static str,pub label:&'static str}

impl GeometryProperty{
    pub fn number(key:&'static str,label:&'static str,value:f64,unit:&'static str,editable:bool)->Self{
        Self{key,label,value,unit,read_only_reason:(!editable).then_some("Constrained by defining geometry"),references:vec![],choices:vec![],toggle:false}
    }
    pub fn choice(key:&'static str,label:&'static str,value:f64,choices:Vec<(f64,&'static str)>,editable:bool)->Self{
        let mut property=Self::number(key,label,value,"",editable);
        property.choices=choices.into_iter().map(|(value,label)|GeometryPropertyChoice{value,label}).collect();
        property
    }
    pub fn toggle(key:&'static str,label:&'static str,value:bool,editable:bool)->Self{
        let mut property=Self::number(key,label,if value{1.}else{0.},"",editable);
        property.toggle=true;
        property
    }
    pub fn references(mut self,choices:Vec<PropertyReference>)->Self{
        self.references=choices;self
    }
}

/// Resolved authoritative object, world placement, measurement units and
/// independently movable handles. Providers own property mathematics.
pub struct PropertySubject<'a>{
    pub object:&'a Object,pub format:MeasurementFormat,pub movable:BTreeSet<String>,
}

impl PropertySubject<'_>{
    pub fn can_move(&self,key:&str)->bool{self.movable.contains(key)}
    pub fn direction_locked(&self)->bool{DirectionBinding::of(self.object).is_ok_and(|d|d.is_some())}
    pub fn direction_through_point(&self)->bool{DirectionBinding::of(self.object).is_ok_and(|d|d.is_some_and(|binding|binding.through_point))}
}
#[derive(Clone,Debug,Serialize,Deserialize)]
pub struct PropertyChange{
    pub key:String,pub value:f64,
    /// Optional handle retained by a dimension edit, e.g. start or end.
    #[serde(default)] pub reference:Option<String>,
}

/// An editing representation changes the editable degrees of freedom,
/// not the underlying supporting geometry or the existing bindings.
#[derive(Clone,Copy,Debug)]
pub struct EditingRepresentation{pub id:&'static str,pub label:&'static str}

/// Derived oriented extents and their reusable editing controls. Plugins
/// own conversion to and from their authoritative payload. No geometry
/// is persisted or independently mutated by constructing this view.
#[derive(Clone,Copy,Debug)]
pub struct ExtentFrame{pub frame:Transform,pub x:f64,pub y:f64}

impl ExtentFrame{
    pub fn from_corners(a:Point,b:Point)->Self{
        let center=Point::new(a.x/2.+b.x/2.,a.y/2.+b.y/2.);
        Self{frame:Transform::translation(center),x:(b.x-a.x).abs()/2.,y:(b.y-a.y).abs()/2.}
    }
    pub fn at(self,x:f64,y:f64)->Point{self.frame.apply(Point::new(x,y))}
    pub fn modes()->Vec<EditingRepresentation>{
        use EditingRepresentation as Mode;
        vec![Mode{id:"symmetric-extents",label:"Symmetric extents"},Mode{id:"center-axes",label:"Center + axes"},Mode{id:"corners",label:"Opposite corners"},Mode{id:"four-boundaries",label:"Four boundaries"}]
    }
    pub fn controls(self,mode:&str)->Vec<CanvasControl>{
        let x=Point::new(self.frame.0[0],self.frame.0[1]);let y=Point::new(self.frame.0[2],self.frame.0[3]);
        match mode{
            "center-axes"=>vec![CanvasControl::handle("view-center",self.at(0.,0.)),CanvasControl::axis_handle("view-positive-x",self.at(self.x,0.),x),CanvasControl::axis_handle("view-positive-y",self.at(0.,self.y),y)],
            "corners"=>vec![CanvasControl::handle("view-corner-a",self.at(-self.x,-self.y)),CanvasControl::handle("view-corner-b",self.at(self.x,self.y))],
            "four-boundaries"=>vec![CanvasControl::axis_handle("view-left",self.at(-self.x,0.),x),CanvasControl::axis_handle("view-right",self.at(self.x,0.),x),CanvasControl::axis_handle("view-top",self.at(0.,-self.y),y),CanvasControl::axis_handle("view-bottom",self.at(0.,self.y),y)],
            "symmetric-extents"=>vec![CanvasControl::axis_handle("view-positive-x",self.at(self.x,0.),x),CanvasControl::axis_handle("view-positive-y",self.at(0.,self.y),y)],
            _=>vec![],
        }
    }
    pub fn edited(self,key:&str,p:Point)->Result<Self>{
        let q=self.frame.rigid_local(p);
        let(mut l,mut r,mut t,mut b)=(-self.x,self.x,-self.y,self.y);
        match key{
            "view-center"=>{l+=q.x;r+=q.x;t+=q.y;b+=q.y;},
            "view-positive-x"=>{r=q.x.abs();l=-r;},
            "view-positive-y"=>{b=q.y.abs();t=-b;},
            // Clamp at a small positive span rather than silently switching
            // the identity of the dragged boundary and its opposite.
            "view-corner-a"=>{l=q.x.min(r-self.x*1e-9);t=q.y.min(b-self.y*1e-9);},
            "view-corner-b"=>{r=q.x.max(l+self.x*1e-9);b=q.y.max(t+self.y*1e-9);},
            "view-left"=>l=q.x.min(r-self.x*1e-9),"view-right"=>r=q.x.max(l+self.x*1e-9),
            "view-top"=>t=q.y.min(b-self.y*1e-9),"view-bottom"=>b=q.y.max(t+self.y*1e-9),
            _=>return Err("unknown rounded geometry editing handle".into()),
        }
        let x=(r-l).abs()/2.;let y=(b-t).abs()/2.;
        if !x.is_finite()||!y.is_finite()||x<=0.||y<=0.{return Err("rounded geometry needs positive extents".into());}
        let center=self.at(l/2.+r/2.,t/2.+b/2.);
        let frame=Transform::axis_frame(center,Point::new(self.frame.0[0],self.frame.0[1])).ok_or("invalid edited frame")?;
        Ok(Self{frame,x,y})
    }
    pub fn guides(self,mode:&str)->Option<Vec<(Point,Point)>>{
        match mode{
            "center-axes"=>Some(vec![(self.at(0.,0.),self.at(self.x,0.)),(self.at(0.,0.),self.at(0.,self.y))]),
            "corners"=>Some(vec![(self.at(-self.x,-self.y),self.at(self.x,self.y))]),
            "four-boundaries"=>{
                let [a,b,c,d]=[self.at(-self.x,-self.y),self.at(self.x,-self.y),self.at(self.x,self.y),self.at(-self.x,self.y)];
                Some(vec![(a,b),(b,c),(c,d),(d,a)])
            }
            "symmetric-extents"=>Some(vec![(self.at(-self.x,0.),self.at(self.x,0.)),(self.at(0.,-self.y),self.at(0.,self.y))]),
            _=>None,
        }
    }
}

pub trait PayloadEditing:Send+Sync{
    fn editing_representations(&self)->Vec<EditingRepresentation>{vec![]}
    /// Providers may choose the initial mode from their construction
    /// definition rather than the order in which options are listed.
    fn default_editing_representation(&self,_schema:u32,_payload:&Value,_method:Option<&Value>)->Option<&'static str>{
        self.editing_representations().first().map(|m|m.id)
    }
    fn active_editing_representation(&self,s:u32,payload:&Value,method:Option<&Value>)->Option<&'static str>{
        let modes=self.editing_representations();
        method.and_then(|m|m.get("editing_representation")).and_then(Value::as_str)
            .and_then(|id|modes.iter().find(|m|m.id==id).map(|m|m.id))
            .or_else(||self.default_editing_representation(s,payload,method))
    }
    fn validates_representation_constraints(&self,method:Option<&Value>)->bool{
        method.and_then(|m|m.get("editing_representation")).is_some()
    }
    /// Derive the active editing controls from authoritative geometry and
    /// any previously edited representation parameters. The provider owns
    /// initialization defaults (for example a local axis or symmetric
    /// angular spacing). Showing or selecting a representation must not
    /// materialize missing parameters, change payloads, or create objects.
    /// Commit only the actual edits through edit_in_representation.
    fn representation_handles(&self,s:u32,payload:&Value,_method:Option<&Value>,_transform:Transform)->Result<Vec<CanvasControl>>{
        self.handles(s,payload)
    }
    fn edit_in_representation(&self,s:u32,payload:&Value,_method:Option<&Value>,_transform:Transform,key:&str,position:Point)->Result<Value>{
        self.edit(s,payload,key,position)
    }
    fn properties(&self,_subject:&PropertySubject<'_>)->Result<Vec<GeometryProperty>>{Ok(vec![])}
    fn edit_property(&self,_subject:&PropertySubject<'_>,_change:&PropertyChange)->Result<Value>{Err("unsupported object property".into())}
    fn handles(&self,schema:u32,payload:&Value)->Result<Vec<CanvasControl>>;
    fn edit(&self,schema:u32,payload:&Value,key:&str,position:Point)->Result<Value>;
    /// Optional batch receiver capability. Apply all local attachment points
    /// together, without relying on the order of single-handle edits.
    fn apply_geometry_points(&self,_schema:u32,_payload:&Value,_points:&BTreeMap<String,Point>)->Result<Option<Value>>{Ok(None)}
    /// Rebuild the local dimensions around a resolved borrowed axis, then
    /// let the editor publish the shape and its frame in the same transaction.
    fn apply_attached_axis(&self,_schema:u32,_payload:&Value,_axis:CapturedAxis)->Result<Option<Value>>{Ok(None)}
    /// Method-aware local guides; absent method information uses the ordinary editing guides.
    fn method_guides(&self,schema:u32,payload:&Value,_method:Option<&Value>)->Result<Vec<(Point,Point)>>{self.guide_lines(schema,payload)}
    /// Optional local construction lines, visible only during editing.
    fn guide_lines(&self,_schema:u32,_payload:&Value)->Result<Vec<(Point,Point)>>{Ok(vec![])}
}
fn dist(a:Point,b:Point)->f64{(a.x-b.x).hypot(a.y-b.y)}
fn delta(a:Point,b:Point)->Point{Point::new(b.x-a.x,b.y-a.y)}
fn finite(p:Point)->bool{p.x.is_finite()&&p.y.is_finite()}
fn points(ctx:&ToolRead<'_>)->Result<Vec<Point>>{
    if let Some(p)=ctx.settings.get("points"){Ok(serde_json::from_value(p.clone())?)}else{Ok(vec![])}
}
fn stroke(color:Color,width:f64,commands:Vec<PathCommand>)->Primitive{
    Primitive::Path{commands,fill:None,stroke:Some(Stroke{color,width,opacity:1.})}
}
fn dot(p:Point,view:Viewport,color:Color)->Primitive{
    stroke(color,8./view.scale,vec![PathCommand::Move(p),PathCommand::Line(Point::new(p.x+0.001/view.scale,p.y))])
}
fn editable<'a>(ctx:&'a ToolRead<'_>,id:u64)->Option<&'a Object>{
    ctx.document.objects().iter().find(|o|o.id==id&&!o.geometry_unavailable&&ctx.document.layers().iter().any(|l|l.id==o.layer&&l.visible&&!l.locked))
}
fn provider<'a>(ctx:&'a ToolRead<'_>,o:&Object)->Option<&'a dyn ObjectType>{
    ctx.contributions.objects.get(o.type_id.as_str()).map(|p|p.0.as_ref())
}
fn is_editable_reference(ctx:&ToolRead<'_>,o:&Object)->Result<bool>{
    let Some(p)=provider(ctx,o)else{return Ok(false);};
    Ok(p.editing().is_some()&&p.reference_paths(o.schema,&o.payload)?.is_some())
}

#[cfg(test)]
mod capture_flow_tests{
    use super::*;
    #[test]
    fn rejects_baselines_without_a_pair_or_live_receivers(){
        let axis=BaselineInput::axis(AxisCaptureOrigin::Center,"Choose height");
        assert!(CaptureFlow::new(&[]).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Point]).reuse_baseline(axis).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Endpoints]).reuse_baseline(BaselineInput::direction("Set angle"))
            .bind(&[(0,"origin")]).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Endpoints]).reuse_baseline(axis)
            .bind(&[(1,"conflicting-handle")]).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Point]).bind(&[(2,"outside")]).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Endpoints]).bind(&[(0,"first"),(0,"second")]).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Endpoints]).bind(&[(0,"point"),(1,"point")]).validate().is_err());
        assert!(CaptureFlow::new(&[Capture::Endpoints,Capture::Point]).reuse_baseline(axis).validate().is_ok());
        assert!(CaptureFlow::new(&[Capture::Endpoints]).bind(&[(0,"left"),(1,"right")])
            .reuse_baseline(BaselineInput::segment("Use diameter")).validate().is_ok());
    }
}
