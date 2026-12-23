//! What a plugin provides for one kind of object.
use super::*;

/// Object codecs and rendering are supplied at composition time. No object enum.
pub trait ObjectType: Send + Sync {
    fn id(&self) -> &'static str;
    fn validate(&self, schema: u32, payload: &Value) -> Result<()>;
    fn render(&self, schema: u32, payload: &Value, out: &mut Vec<Primitive>) -> Result<()>;
    /// Opt in for providers with a single primary paint color in their
    /// portable primitives and optional native contacts. Literal payloads
    /// return None; the binding/fallback are authored data, not cached RGB.
    fn named_color_binding<'a>(&self,_schema:u32,_payload:&'a Value)->Option<NamedColorBinding<'a>>{None}
    fn edit_named_color_binding(&self,_schema:u32,_payload:&Value,_key:Option<&str>)->Result<Value>{
        Err("provider does not support named colors".into())
    }
    /// Optional renderer-neutral swept-contact material. Backends explicitly
    /// negotiate its use; ordinary rendering remains the portable fallback.
    fn contact_segments(&self,_schema:u32,_payload:&Value)->Result<Option<Vec<canvas_render::textured::Contact>>>{Ok(None)}
    /// Conservative local broad-phase extent, independent of paint expansion.
    fn paint_bounds(&self,_schema:u32,_payload:&Value)->Result<Option<[f64;4]>>{Ok(None)}
    /// An actually closed painted contour, not a snap guide or a
    /// materialized relationship. Open or discontinuous marks return None.
    fn closed_paint_boundary(&self,_schema:u32,_payload:&Value)->Result<Option<Vec<PathCommand>>>{Ok(None)}
    fn geometry(&self) -> Option<&dyn GeometryProvider> { None }
    /// Object-specific semantic details for either a draft or committed payload.
    fn present(&self,_subject:PresentationSubject<'_>,_out:&mut Presentation)->Result<()>{Ok(())}
    /// Whether this provider represents construction-only content, not artwork.
    fn reference_only(&self)->bool{false}
    /// Optional editor-only reference geometry. Never part of document
    /// rendering, export, or ordinary paint hit tests.
    fn reference_paths(&self,_schema:u32,_payload:&Value)->Result<Option<Vec<Primitive>>>{Ok(None)}
    /// Exact finite source paths, independent of paint style. Default to
    /// contributed reference geometry; a provider can override when its
    /// defining geometry is not the same as its editor presentation.
    fn source_paths(&self,schema:u32,payload:&Value)->Result<Option<Vec<Vec<PathCommand>>>>{
        Ok(self.reference_paths(schema,payload)?.map(|paths|paths.into_iter().filter_map(|p|match p{
            Primitive::Path{commands,..}=>Some(commands),_=>None
        }).collect()))
    }
    /// Optional path-consuming representation. Paths arrive in receiver
    /// coordinates; only the provider determines how to paint them.
    fn apply_source_paths(&self,_schema:u32,_payload:&Value,_paths:&[Vec<PathCommand>])->Result<Option<Value>>{Ok(None)}
    /// A shape-owned appearance may consume the source's mathematical
    /// definition instead of paths. Return None to use the path contract.
    /// The receiver adopts the source placement for this representation.
    fn apply_source_geometry(&self,_schema:u32,_payload:&Value,_source_type:&str,_source_schema:u32,_source_payload:&Value)->Result<Option<Value>>{Ok(None)}
    /// Opt in only when the source exposes the same semantic anchors, curves
    /// and feature coordinates as this appearance, at the same placement.
    /// This lets spatial queries use one mathematical identity, without
    /// collapsing independently styled or geometrically different consumers.
    fn equivalent_geometry_source_type(&self)->Option<&'static str>{None}
    /// Translate an edit of this appearance's geometry into its source
    /// codec. None means this consumer has no reverse editing semantics.
    fn edit_source_geometry(&self,_schema:u32,_edited:&Value,_source_type:&str,_source_schema:u32,_source_payload:&Value)->Result<Option<Value>>{Ok(None)}
    fn editing(&self) -> Option<&dyn PayloadEditing> { None }
    fn container(&self)->Option<&dyn ContainerLayout>{None}
    fn controls(&self)->Option<&dyn ObjectControls>{None}
    fn erasable(&self)->bool{false}
    /// Portable stroked paths can be clipped without altering source geometry.
    fn erasable_outline(&self)->bool{false}
    fn brush_replication(&self)->Option<&dyn BrushReplication>{None}
    /// Request maximum-coverage compositing for compatible translucent paths.
    /// The renderer owns the composition; document objects remain independent.
    fn uniform_coverage(&self,_schema:u32,_payload:&Value)->bool{false}
    /// False for placements whose payload refers to notebook-local data
    /// that the portable clipboard cannot remap. Local duplication is separate.
    fn portable_clipboard(&self)->bool{true}
    /// Remap references inside opaque payloads when moving a fragment to a
    /// different document. Resource-free objects need no special behavior.
    fn remap_assets(&self,_schema:u32,payload:&Value,ids:&BTreeMap<u64,u64>)->Result<Value>{
        if ids.iter().any(|(a,b)|a!=b){return Err("object provider cannot remap assets".into());}
        Ok(payload.clone())
    }
    fn print_region(&self, _schema:u32, _payload:&Value)->Result<Option<[f64;4]>> {Ok(None)}
    /// Optional local region with an independent physical calibration.
    fn measurement_region(&self,_schema:u32,_payload:&Value)->Result<Option<MeasurementRegion>>{Ok(None)}
}
