//! The page: layers and placed objects, with every rule that keeps them valid.
use super::*;
#[derive(Clone, Copy, Debug, PartialEq, Serialize, Deserialize)]
pub struct Transform(pub [f64; 6]);

impl Default for Transform { fn default() -> Self { Self([1., 0., 0., 1., 0., 0.]) } }
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Layer {
    pub id: u64, pub name: String, pub visible: bool, pub locked: bool,
    /// Scope owner (an ordinary plugin placement). No owner means page root.
    #[serde(default,skip_serializing_if="Option::is_none")]
    pub frame:Option<u64>,
}
fn geometry_is_available(unavailable:&bool)->bool{!*unavailable}
pub(crate) fn valid_display_name(name:&str)->bool{
    !name.trim().is_empty()&&name.chars().count()<=96&&!name.chars().any(char::is_control)
}

/// Whether the placement belongs to its strong geometry users rather than
/// to the page. Put this policy on a generated source, never on a weak link.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum ObjectLifetime {
    #[default]
    Independent,
    OwnedByGeometryUsers,
}

impl ObjectLifetime {
    fn is_independent(&self) -> bool { *self == Self::Independent }
}
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Object {
    pub id: u64,
    #[serde(default,skip_serializing_if="Option::is_none")] pub display_name:Option<String>,
    pub layer: u64,
    pub type_id: String,
    pub schema: u32,
    pub transform: Transform,
    pub payload: std::sync::Arc<Value>,
    /// Opaque construction method settings, independent of geometry and placement.
    #[serde(default,skip_serializing_if="Option::is_none")] pub construction:Option<Value>,
    #[serde(default,skip_serializing_if="Option::is_none")] pub outline:Option<OutlineStyle>,
    #[serde(default)] pub resources: Vec<u64>,
    #[serde(default,skip_serializing_if="Option::is_none")] pub attachment:Option<Attachment>,
    /// Associative geometry links are independent of container ownership.
    #[serde(default,skip_serializing_if="BTreeMap::is_empty")] pub geometry_bindings:BTreeMap<String,GeometryAnchor>,
    /// A receiver that cannot survive removal of any bound source.
    #[serde(default,skip_serializing_if="std::ops::Not::not")] pub remove_with_geometry_source:bool,
    #[serde(default,skip_serializing_if="ObjectLifetime::is_independent")]
    pub lifetime:ObjectLifetime,
    /// Atomic multi-source point relation.
    #[serde(default,skip_serializing_if="Option::is_none")] pub intersection:Option<CurveIntersection>,
    /// A derived construction path or area; native parameters and crossing
    /// branches are authoritative, materialized paths are a render view.
    #[serde(default,skip_serializing_if="Option::is_none")] pub region_source:Option<RegionRelation>,
    /// A separately styled representation of another object's exact paths.
    #[serde(default,skip_serializing_if="Option::is_none")] pub path_source:Option<u64>,
    /// Materialized availability of a previously valid mathematical
    /// definition. Its payload is retained for recovery, not displayed
    /// or offered as a snap target while unavailable.
    #[serde(default,skip_serializing_if="geometry_is_available")]
    pub geometry_unavailable:bool,
    /// Intrinsic transform in slot-local coordinates; layout is materialized
    /// into transform without losing the original content dimensions.
    #[serde(default,skip_serializing_if="Option::is_none")] pub layout_base:Option<Transform>,
}
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(from="relations::StoredDocument")]
pub struct Document {
    pub(crate) object_lifetime_version: u8,
    pub(crate) next_id: u64, pub(crate) layers: Arc<Vec<Layer>>,
    pub(crate) objects: ObjectList,
    #[serde(default)] pub(crate) measurement:MeasurementSettings,
    #[serde(default,skip_serializing_if="NamedPalette::is_empty")] pub(crate) named_palette:NamedPalette,
    #[serde(default,skip_serializing_if="PaintCatalog::is_empty")] pub(crate) paint_catalog:PaintCatalog,
    #[serde(skip)] pub(crate) assets: Arc<BTreeMap<u64, Asset>>,
}
#[derive(Clone, Debug, PartialEq)]
pub struct Asset { pub mime: String, pub bytes: std::sync::Arc<[u8]> }

impl Default for Document {
    fn default() -> Self {
        Self { object_lifetime_version: 1, next_id: 1, layers: Arc::new(vec![Layer { id: 0, name: "Layer 1".into(), visible: true, locked: false, frame:None }]), objects: Default::default(), measurement:MeasurementSettings::default(), named_palette:NamedPalette::default(), paint_catalog:PaintCatalog::default(), assets:Default::default() }
    }
}

impl Document {
    pub fn objects(&self) -> &[Object] { &self.objects }
    pub(crate) fn same_snapshot(&self,other:&Self)->bool{
        self.next_id==other.next_id&&self.measurement==other.measurement&&self.named_palette.same_slots(&other.named_palette)&&self.paint_catalog==other.paint_catalog
            &&(Arc::ptr_eq(&self.layers,&other.layers)||self.layers==other.layers)
            &&(crate::ObjectList::same(&self.objects,&other.objects)||(self.objects.len()==other.objects.len()&&self.objects.iter().zip(other.objects.iter()).all(|(a,b)|a.same_content(b))))
            &&(Arc::ptr_eq(&self.assets,&other.assets)||(self.assets.len()==other.assets.len()&&self.assets.iter().zip(other.assets.iter()).all(|((id,a),(other,b))|id==other&&a.mime==b.mime&&(Arc::ptr_eq(&a.bytes,&b.bytes)||a.bytes==b.bytes))))
    }
    // Allocation order is normally monotonic. Loaded documents may retain
    // arbitrary paint order, so a failed binary search has an exact fallback.
    pub(crate) fn object_position(&self,id:u64)->Option<usize>{
        self.objects.position(id)
    }
    pub fn object(&self,id:u64)->Option<&Object>{
        self.object_position(id).map(|i|self.objects.at(i))
    }
    pub fn editable_object(&self,id:u64)->Option<&Object>{
        self.object(id).filter(|o|!o.geometry_unavailable&&self.layer_access(o.layer,true))
    }
    pub(crate) fn editable_position(&self,id:u64)->Result<usize>{
        let i=self.object_position(id).ok_or("unknown object")?;
        if !self.layer_access(self.objects.at(i).layer,true){return Err("layer not editable".into());}
        Ok(i)
    }
    pub fn named_palette(&self)->&NamedPalette{&self.named_palette}
    pub fn paint_catalog(&self)->&PaintCatalog{&self.paint_catalog}
    pub fn set_paint_catalog(&mut self,catalog:PaintCatalog)->Result<()>{
        catalog.validate()?;
        if let Some(active)=catalog.active.as_ref(){
            self.named_palette=catalog.presets[active].clone();
        }else if self.paint_catalog.active.is_some(){
            self.named_palette=NamedPalette::default();
        }
        self.paint_catalog=catalog;
        Ok(())
    }
    pub fn set_named_palette(&mut self,palette:NamedPalette)->Result<()>{
        palette.validate()?;
        if let Some(active)=self.paint_catalog.active.as_ref(){
            Arc::make_mut(&mut self.paint_catalog.presets).insert(active.clone(),palette.clone());
        }
        self.named_palette=palette;
        Ok(())
    }
    pub fn measurement(&self)->MeasurementSettings{self.measurement}
    pub fn set_measurement(&mut self,value:MeasurementSettings)->Result<()>{value.validate()?;self.measurement=value;Ok(())}
    pub fn layers(&self) -> &[Layer] { &self.layers }
    pub fn layer(&self,id:u64)->Option<&Layer>{self.layers.iter().find(|l|l.id==id)}
    pub fn layer_scope(&self,id:u64)->Option<u64>{self.layer(id).and_then(|l|l.frame)}
    pub fn scoped_layers(&self,frame:Option<u64>)->impl DoubleEndedIterator<Item=&Layer>{
        self.layers.iter().filter(move|l|l.frame==frame)
    }
    pub fn is_layer_scope(&self,id:u64)->bool{self.layers.iter().any(|l|l.frame==Some(id))}
    /// Every enclosing placement inherits visibility and lock from its layer.
    pub fn layer_access(&self,id:u64,editable:bool)->bool{
        let mut current=id;
        for _ in 0..=32{
            let Some(l)=self.layer(current)else{return false;};
            if !l.visible||(editable&&l.locked){return false;}
            let Some(frame)=l.frame else{return true;};
            let Some(o)=self.object(frame)else{return false;};
            current=o.layer;
        }
        false
    }
    pub fn visible_layers(&self)->impl Iterator<Item=&Layer>{
        let mut order=Vec::with_capacity(self.layers.len());
        if self.layers.iter().all(|l|l.frame.is_none()){
            order.extend(self.layers.iter().filter(|l|l.visible));
            return order.into_iter();
        }
        let mut stacks=BTreeMap::<Option<u64>,Vec<&Layer>>::new();
        for l in self.layers.iter().filter(|l|l.visible){stacks.entry(l.frame).or_default().push(l);}
        // A scope's stack stays together; creating a layer in an older frame
        // does not move it above a sibling frame.
        let mut children=BTreeMap::<u64,Vec<u64>>::new();
        for o in self.objects.iter().filter(|o|stacks.contains_key(&Some(o.id))){
            children.entry(o.layer).or_default().push(o.id);
        }
        fn visit<'a>(scope:Option<u64>,stacks:&BTreeMap<Option<u64>,Vec<&'a Layer>>,
            children:&BTreeMap<u64,Vec<u64>>,out:&mut Vec<&'a Layer>,depth:u32){
            if depth>32{return;}
            if let Some(stack)=stacks.get(&scope){
                for &layer in stack{
                    out.push(layer);
                    if let Some(children_here)=children.get(&layer.id){
                        for &frame in children_here{visit(Some(frame),stacks,children,out,depth+1);}
                    }
                }
            }
        }
        visit(None,&stacks,&children,&mut order,0);
        order.into_iter()
    }
    pub fn frame_descendants(&self,parent:u64)->BTreeSet<u64>{
        if !self.is_layer_scope(parent){return BTreeSet::new();}
        let mut ids=BTreeSet::new();let mut stack=vec![parent];
        while let Some(frame)=stack.pop(){
            for l in self.scoped_layers(Some(frame)){
                for o in self.objects.iter().filter(|o|o.layer==l.id){
                    if ids.insert(o.id)&&self.is_layer_scope(o.id){stack.push(o.id);}
                }
            }
        }
        ids
    }
    pub fn asset(&self,id:u64)->Option<&Asset> { self.assets.get(&id) }
    /// Document resources are independent of any one placement. Enumerating
    /// them does not decode or copy the bytes.
    pub fn assets(&self)->impl Iterator<Item=(u64,&Asset)>{
        self.assets.iter().map(|(id,asset)|(*id,asset))
    }
    pub fn add_asset(&mut self,mime:&str,bytes:Vec<u8>)->Result<u64> {
        if bytes.is_empty() || bytes.len()>128*1024*1024 || mime.is_empty() { return Err("invalid asset".into()); }
        if let Some((id,_))=self.assets.iter().find(|(_,a)|a.mime==mime && a.bytes.as_ref()==bytes.as_slice()) {return Ok(*id);}
        let total=self.assets.values().map(|a|a.bytes.len()).sum::<usize>();
        if total.saturating_add(bytes.len())>256*1024*1024{return Err("document asset budget exceeded".into());}
        let id=self.allocate()?;
        Arc::make_mut(&mut self.assets).insert(id,Asset{mime:mime.into(),bytes:bytes.into()});
        Ok(id)
    }
    pub fn add_background_layer(&mut self,name:impl Into<String>)->Result<u64> {
        let id=self.allocate()?;
        Arc::make_mut(&mut self.layers).insert(0,Layer{id,name:name.into(),visible:true,locked:false,frame:None});
        Ok(id)
    }
    pub fn move_layer(&mut self,id:u64,direction:i32)->Result<()>{
        let i=self.layers.iter().position(|l|l.id==id).ok_or("unknown layer")?;
        let stack=self.layers.iter().enumerate().filter(|(_,l)|l.frame==self.layers[i].frame).map(|(i,_)|i).collect::<Vec<_>>();
        let current=stack.iter().position(|&n|n==i).unwrap();
        let next=stack[(current as i64+direction as i64).clamp(0,stack.len() as i64-1) as usize];
        Arc::make_mut(&mut self.layers).swap(i,next);Ok(())
    }
    pub fn reorder_layer(&mut self,id:u64,target:u64)->Result<()>{
        let from=self.layers.iter().position(|l|l.id==id).ok_or("unknown layer")?;
        let to=self.layers.iter().position(|l|l.id==target).ok_or("unknown target layer")?;
        if self.layers[from].frame!=self.layers[to].frame{return Err("layers belong to separate frames".into());}
        if from!=to{let layer=Arc::make_mut(&mut self.layers).remove(from);Arc::make_mut(&mut self.layers).insert(to,layer);}
        Ok(())
    }
    pub fn remove_layer(&mut self,id:u64)->Result<()>{
        let i=self.layers.iter().position(|l|l.id==id).ok_or("unknown layer")?;
        if self.scoped_layers(self.layers[i].frame).count()<=1{return Err("cannot remove last layer of a scope".into());}
        if self.layers[i].locked{return Err("layer locked".into());}
        let removed=self.objects.iter().filter(|o|o.layer==id).map(|o|o.id).collect();
        self.remove_many(&removed)?;
        Arc::make_mut(&mut self.layers).retain(|l|l.id!=id);Ok(())
    }
    pub fn set_layer_visibility(&mut self, layer: u64, visible: bool) -> Result<()> {
        Arc::make_mut(&mut self.layers).iter_mut().find(|l| l.id == layer).ok_or("unknown layer")?.visible = visible;
        Ok(())
    }
    pub fn set_layer_locked(&mut self,layer:u64,locked:bool)->Result<()> {
        Arc::make_mut(&mut self.layers).iter_mut().find(|l|l.id==layer).ok_or("unknown layer")?.locked=locked; Ok(())
    }
    pub fn rename_layer(&mut self,layer:u64,name:String)->Result<()> {
        if name.trim().is_empty() || name.len()>128 {return Err("invalid layer name".into());}
        Arc::make_mut(&mut self.layers).iter_mut().find(|l|l.id==layer).ok_or("unknown layer")?.name=name; Ok(())
    }
    pub fn add_layer(&mut self, name: impl Into<String>) -> Result<u64> {
        self.add_scoped_layer(None,name)
    }
    pub fn add_scoped_layer(&mut self,frame:Option<u64>,name:impl Into<String>)->Result<u64>{
        if let Some(id)=frame{
            let owner=self.object(id).ok_or("unknown scope owner")?;
            self.validate_scope_chain(owner.layer)?;
        }
        let name=name.into();
        if name.trim().is_empty() || name.len()>128 {return Err("invalid layer name".into());}
        let id = self.allocate()?;
        Arc::make_mut(&mut self.layers).push(Layer { id, name, visible: true, locked: false, frame });
        Ok(id)
    }
    pub(crate) fn allocate(&mut self) -> Result<u64> {
        let id = self.next_id;
        self.next_id = id.checked_add(1).ok_or("id exhausted")?;
        Ok(id)
    }
    pub fn insert(&mut self, layer: u64, type_id: &str, schema: u32, payload: Value) -> Result<u64> {
        self.insert_with_resources(layer,type_id,schema,payload,vec![])
    }
    /// Insert independent paint immediately below a same-layer object.
    /// Referencing its paint order does not create an object dependency.
    pub fn insert_below(&mut self,before:u64,layer:u64,type_id:&str,schema:u32,payload:Value)->Result<u64>{
        let index=self.object_position(before).ok_or("missing paint order anchor")?;
        if self.objects[index].layer!=layer{return Err("paint order anchor must be on the destination layer".into());}
        let id=self.insert(layer,type_id,schema,payload)?;
        self.objects.make_mut()[index..].rotate_right(1);
        Ok(id)
    }
    pub fn insert_with_resources(&mut self,layer:u64,type_id:&str,schema:u32,payload:Value,resources:Vec<u64>)->Result<u64> {
        self.insert_placed(layer,type_id,schema,payload,resources,Transform::default())
    }
    /// Insert a complete placement in one validated operation. Useful for
    /// imports and bulk construction without a second object lookup.
    pub fn insert_placed(&mut self,layer:u64,type_id:&str,schema:u32,payload:Value,resources:Vec<u64>,transform:Transform)->Result<u64>{
        self.insert_shared(layer,type_id,schema,Arc::new(payload),resources,transform)
    }
    pub(crate) fn insert_shared(&mut self,layer:u64,type_id:&str,schema:u32,payload:Arc<Value>,resources:Vec<u64>,transform:Transform)->Result<u64>{
        if !transform.0.iter().all(|v|v.is_finite()){return Err("invalid transform".into());}
        if resources.iter().any(|id|!self.assets.contains_key(id)) {return Err("missing asset".into());}
        if !self.layer_access(layer,true) { return Err("layer not editable".into()); }
        let id = self.allocate()?;
        self.objects.push(Object { id, display_name:None, layer, type_id: type_id.into(), schema, transform, payload, outline:None, construction:None, resources,attachment:None,geometry_bindings:BTreeMap::new(),remove_with_geometry_source:false,lifetime:ObjectLifetime::Independent,intersection:None,region_source:None,path_source:None,geometry_unavailable:false,layout_base:None });
        Ok(id)
    }
    pub fn set_remove_with_geometry_source(&mut self,id:u64,enabled:bool)->Result<()> {
        let i=self.editable_position(id)?;
        self.objects.make_mut()[i].remove_with_geometry_source=enabled;
        Ok(())
    }
    pub fn remove(&mut self, id: u64) -> Result<()> {
        self.remove_many(&BTreeSet::from([id]))
    }
    /// Determine the exact removal set before mutation. Path consumers and
    /// owned layout children follow their parent; geometry bindings are
    /// detached instead. Removing a consumer never removes its definition.
    pub(crate) fn removal_closure(&self,ids:&BTreeSet<u64>)->Result<BTreeSet<u64>>{
        if ids.is_empty(){return Ok(BTreeSet::new());}
        if self.objects.iter().filter(|o|ids.contains(&o.id)).count()!=ids.len(){return Err("unknown object".into());}
        let mut removed=ids.clone();
        // Collect descendant edges once; traversal cost does not depend on
        // whether parent and child appear in increasing paint order.
        let mut children:std::collections::HashMap<u64,Vec<u64>>=Default::default();
        for o in self.objects.iter(){
            if let Some(frame)=self.layer_scope(o.layer){children.entry(frame).or_default().push(o.id);}
            for (_,source) in o.relation_sources(RelationRole::cascades_on_removal){
                children.entry(source).or_default().push(o.id);
            }
        }
        if !children.is_empty(){
            let mut pending:Vec<_>=ids.iter().copied().collect();
            while let Some(id)=pending.pop(){
                if let Some(descendants)=children.get(&id){
                    for &child in descendants{if removed.insert(child){pending.push(child);}}
                }
            }
        }
        // A generated endpoint belongs to the lines that use it, not to
        // a particular stroke. Delete it only when its last owner goes.
        // Never follow a removed point's own (weak) source bindings here.
        let candidates:BTreeSet<_>=self.objects.iter().filter(|o|removed.contains(&o.id)&&
                o.lifetime.is_independent())
            .flat_map(|o|o.geometry_bindings.values().filter(|a|!a.weak&&a.feature.coordinate.is_null()).map(|anchor|anchor.object_id))
            .filter(|&id|!removed.contains(&id)&&self.editable_object(id).is_some_and(|o|
                o.lifetime==ObjectLifetime::OwnedByGeometryUsers))
            .collect();
        if !candidates.is_empty(){
            let used:BTreeSet<_>=self.objects.iter().filter(|o|!removed.contains(&o.id))
                .flat_map(|o|o.relation_sources(|_|true).map(|(_,source)|source))
                .filter(|id|candidates.contains(id)).collect();
            removed.extend(candidates.difference(&used).copied());
        }
        let remaining_sources=|kind|self.objects.iter().filter(|o|!removed.contains(&o.id))
            .flat_map(move |o|o.relation_sources(move |role|role==kind));
        // Keep intersection diagnostics ahead of region diagnostics even if
        // a region appears earlier in paint order.
        if remaining_sources(RelationRole::Intersection).any(|(_,id)|removed.contains(&id)){
            return Err("construction has a dependent intersection; detach or remove that point first".into());
        }
        if remaining_sources(RelationRole::Region).any(|(_,id)|removed.contains(&id)){
            return Err("construction has a dependent segment or area; detach or remove it first".into());
        }
        if self.objects.iter().any(|o|removed.contains(&o.id)&&self.layers.iter().any(|l|l.id==o.layer&&l.locked)){return Err("child layer locked".into());}
        Ok(removed)
    }
    /// Atomic bulk removal, including descendants. One scan/retain per batch.
    pub fn remove_many(&mut self,ids:&BTreeSet<u64>)->Result<()>{
        if ids.is_empty(){return Ok(());}
        let removed=self.removal_closure(ids)?;
        self.objects.make_mut().retain(|o|!removed.contains(&o.id));
        if self.layers.iter().any(|l|l.frame.is_some_and(|id|removed.contains(&id))){
            Arc::make_mut(&mut self.layers).retain(|l|l.frame.is_none_or(|id|!removed.contains(&id)));
        }
        self.prune_geometry_bindings();
        Ok(())
    }
    pub fn name_placement(&mut self,id:u64,name:&str)->Result<()>{
        let name=name.trim();
        if !valid_display_name(name){return Err("Use a name of 1–96 characters".into());}
        let i=self.editable_position(id)?;
        self.objects.make_mut()[i].display_name=Some(name.into());
        Ok(())
    }
    pub fn set_payload(&mut self,id:u64,payload:Value)->Result<()> {
        let i=self.editable_position(id)?;
        let object=&mut self.objects.make_mut()[i];
        object.payload=std::sync::Arc::new(payload);Ok(())
    }
    /// Convert an independent leaf without changing its stacking slot,
    /// placement, or identity. Associated content needs an explicit policy.
    pub fn replace_independent_leaf_type(&mut self, id:u64, type_id:&str, schema:u32, payload:Value)->Result<()> {
        let index=self.editable_position(id)?;
        let original=&self.objects[index];
        if original.attachment.is_some()||original.has_geometry_dependencies()
            ||original.lifetime!=ObjectLifetime::Independent
            ||original.outline.is_some()||original.construction.is_some()
            ||!original.resources.is_empty()
            ||self.layers.iter().any(|layer|layer.frame==Some(id))
            ||self.objects.iter().flat_map(|o|o.relation_sources(|_|true))
                .any(|(_,source)|source==id) {
            return Err("associated content cannot be replaced by an independent object".into());
        }
        let object=&mut self.objects.make_mut()[index];
        object.type_id=type_id.into();
        object.schema=schema;
        object.payload=Arc::new(payload);
        Ok(())
    }
    /// Replace one object's payload with ordered fragments at the original
    /// stacking position. The first fragment retains the original identity.
    /// Splitting owned/associated content requires a provider-specific policy.
    pub fn replace_fragments(&mut self,id:u64,payloads:Vec<Value>)->Result<Vec<u64>>{
        let index=self.editable_position(id)?;
        if payloads.is_empty(){self.remove(id)?;return Ok(vec![]);}
        if payloads.len()==1{
            self.set_payload(id,payloads.into_iter().next().unwrap())?;
            return Ok(vec![id]);
        }
        let original=self.objects[index].clone();
        if original.attachment.is_some()||original.has_geometry_dependencies()
            ||self.objects.iter().flat_map(|o|o.relation_sources(RelationRole::blocks_source_split))
                .any(|(_,source)|source==id){
            return Err("splitting attached or associated content requires an explicit policy".into());
        }
        let extra=u64::try_from(payloads.len()-1)?;
        let next=self.next_id.checked_add(extra).ok_or("id exhausted")?;
        let mut ids=vec![id];
        let mut objects=Vec::with_capacity(payloads.len());
        for (i,payload) in payloads.into_iter().enumerate(){
            let mut object=original.clone();
            if i>0{object.id=self.next_id+(i-1) as u64;ids.push(object.id);}
            object.payload=Arc::new(payload);objects.push(object);
        }
        self.objects.make_mut().splice(index..=index,objects);
        self.next_id=next;
        Ok(ids)
    }
    /// Mark a generated source for collection when its last owner is removed.
    /// A strong point binding constitutes ownership; surviving references
    /// (including weak ones) protect the source from collection.
    pub fn set_object_lifetime(&mut self, id:u64, lifetime:ObjectLifetime)->Result<()> {
        let i=self.editable_position(id)?;
        self.objects.make_mut()[i].lifetime=lifetime;
        Ok(())
    }
    pub fn set_construction(&mut self,id:u64,method:Value)->Result<()>{
        let i=self.editable_position(id)?;
        let object=&mut self.objects.make_mut()[i];
        object.construction=Some(method);Ok(())
    }
    pub fn set_outline(&mut self,id:u64,outline:OutlineStyle)->Result<()>{
        outline.validate()?;
        let i=self.editable_position(id)?;
        let object=&mut self.objects.make_mut()[i];
        object.outline=Some(outline);Ok(())
    }
    pub fn set_transform(&mut self,id:u64,transform:Transform)->Result<()> {
        if !transform.0.iter().all(|v|v.is_finite()){return Err("invalid transform".into());}
        let i=self.editable_position(id)?;
        let descendants=self.frame_descendants(id);
        if descendants.is_empty(){
            self.objects.make_mut()[i].transform=transform;
            return Ok(());
        }
        let delta=self.objects[i].transform.inverse().ok_or("invalid frame transform")?.then(transform);
        if transform.inverse().is_none(){return Err("invalid frame transform".into());}
        let mut positions=Vec::new();
        for (index,o) in self.objects.iter().enumerate().filter(|(_,o)|descendants.contains(&o.id)){
            // Slot children follow their parent in layout reconciliation.
            // Applying the world delta here too would move them twice.
            if o.attachment.as_ref().is_some_and(|a|descendants.contains(&a.parent)){continue;}
            let next=o.transform.then(delta);
            if !next.0.iter().all(|v|v.is_finite()){return Err("invalid frame content transform".into());}
            positions.push((index,next));
        }
        let objects=self.objects.make_mut();
        objects[i].transform=transform;
        for (index,next) in positions{objects[index].transform=next;}
        Ok(())
    }
    pub fn translate(&mut self,id:u64,delta:Point)->Result<()>{
        let t=self.object(id).ok_or("unknown object")?.transform;
        self.set_transform(id,t.then(Transform::translation(delta)))
    }
    // A verified, relationship-free append cannot change existing
    // ownership, geometry, paint order, or document metadata. Return the
    // suffix only after proving the whole prefix is identical.
    pub(crate) fn independent_append_start(&self,after:&Self)->Option<usize>{
        let start=self.objects.len();
        if start>=after.objects.len()||!Arc::ptr_eq(&self.layers,&after.layers)||
            !Arc::ptr_eq(&self.assets,&after.assets)||self.measurement!=after.measurement||
            !self.named_palette.same_slots(&after.named_palette)||self.paint_catalog!=after.paint_catalog{
            return None;
        }
        let new=after.objects.suffix(start);
        if after.next_id.checked_sub(self.next_id)!=Some(new.len() as u64)||
            new.iter().enumerate().any(|(i,o)|o.id!=self.next_id+i as u64||
                o.attachment.is_some()||o.has_geometry_dependencies()||o.geometry_unavailable){
            return None;
        }
        if after.objects.shares_prefix(&self.objects){return after.objects.base_available().then_some(start);}
        self.objects.iter().zip(after.objects.iter()).all(|(a,b)|!a.geometry_unavailable&&a.same_content(b)).then_some(start)
    }
    pub(crate) fn validate_scoped_edit(&self,after:&Self,scope:Option<u64>)->Result<()>{
        if !self.layers.iter().chain(after.layers.iter()).any(|l|l.frame.is_some()){return Ok(());}
        let stack=self.scoped_layers(scope).map(|l|l.id).collect::<BTreeSet<_>>();
        let mut allowed=BTreeSet::new();
        if !crate::ObjectList::same(&self.objects,&after.objects){
            for id in self.layers.iter().filter_map(|l|l.frame).collect::<BTreeSet<_>>(){
                let Some(o)=self.object(id).filter(|o|stack.contains(&o.layer))else{continue;};
                if after.object(o.id).is_none_or(|a|a.transform!=o.transform){
                    allowed.extend(self.frame_descendants(o.id));
                    allowed.insert(o.id);
                }
            }
        }
        for o in self.objects.iter().filter(|o|!crate::ObjectList::same(&self.objects,&after.objects)&&!stack.contains(&o.layer)&&!allowed.contains(&o.id)){
            if after.object(o.id).is_none_or(|a|{
                if Some(o.id)==scope{
                    let mut probe=a.clone();probe.payload=o.payload.clone();probe.display_name=o.display_name.clone();
                    !probe.same_content(o)
                }else{!a.same_content(o)}
            }){return Err("edit targets a different frame".into());}
        }
        for o in after.objects.iter().filter(|o|self.object(o.id).is_none()){
            if after.layer_scope(o.layer)!=scope{return Err("creation targets a different frame".into());}
        }
        for l in self.layers.iter().filter(|l|l.frame!=scope){
            if after.layer(l.id)!=Some(l)&&!l.frame.is_some_and(|id|allowed.contains(&id)&&after.object(id).is_none()){
                return Err("layer belongs to a different frame".into());
            }
        }
        Ok(())
    }
    fn validate_scope_chain(&self,layer:u64)->Result<()>{
        let mut current=layer;
        for _ in 0..=32{
            let l=self.layer(current).ok_or("missing frame layer")?;
            let Some(owner)=l.frame else{return Ok(());};
            let o=self.object(owner).ok_or("missing frame owner")?;
            if owner>=l.id||o.layer>=owner{return Err("cyclic or invalid frame layer".into());}
            current=o.layer;
        }
        Err("frame nesting limit exceeded".into())
    }
    pub(crate) fn validate_object_envelope(&self,o:&Object,has_layer:bool,unique:bool)->Result<()>{
        if o.display_name.as_ref().is_some_and(|name|!valid_display_name(name)){
            return Err("invalid placement name".into());
        }
        if let Some(style)=&o.outline{style.validate()?;}
        if o.layout_base.is_some_and(|t|o.attachment.is_none()||!t.0.iter().all(|v|v.is_finite())){return Err("invalid intrinsic layout transform".into());}
        if !has_layer||!unique||o.id>=self.next_id||o.type_id.is_empty()||
            o.resources.iter().any(|id|!self.assets.contains_key(id))||!o.transform.0.iter().all(|v|v.is_finite()){
            return Err("invalid object envelope".into());
        }
        Ok(())
    }
    pub fn validate(&self) -> Result<()> {
        self.measurement.validate()?;
        self.named_palette.validate()?;
        self.paint_catalog.validate()?;
        if self.paint_catalog.active.as_ref().is_some_and(|key|!self.named_palette.same_slots(&self.paint_catalog.presets[key])){
            return Err("active document palette does not match preset".into());
        }
        let ordered=self.objects.windows(2).all(|p|p[0].id<p[1].id);
        // In allocation order, adjacency proves uniqueness. Only metadata
        // IDs need a set; noncanonical imports retain the full check.
        let mut ids = std::collections::HashSet::with_capacity(self.layers.len()+self.assets.len()+if ordered{0}else{self.objects.len()});
        if self.scoped_layers(None).next().is_none() { return Err("missing page layers".into()); }
        for l in self.layers.iter() { if !ids.insert(l.id) || l.id >= self.next_id { return Err("invalid layer ID".into()); } }
        let layer_ids:std::collections::HashSet<_>=self.layers.iter().map(|l|l.id).collect();
        for (id,a) in self.assets.iter() {if !ids.insert(*id) || *id>=self.next_id || a.bytes.is_empty() || a.bytes.len()>128*1024*1024 || a.mime.is_empty(){return Err("invalid asset".into());}}
        for o in self.objects.iter() {
            let unique=if ordered{!ids.contains(&o.id)}else{ids.insert(o.id)};
            self.validate_object_envelope(o,layer_ids.contains(&o.layer),unique)?;
        }
        for l in self.layers.iter().filter(|l|l.frame.is_some()){self.validate_scope_chain(l.id)?;}
        if self.layers.iter().any(|l|l.frame.is_some()){
            for o in self.objects.iter(){
                for (_,source) in o.relation_sources(|_|true){
                    if self.object(source).is_some_and(|s|self.layer_scope(s.layer)!=self.layer_scope(o.layer)){
                        return Err("geometry and ownership links cannot cross frame scopes".into());
                    }
                }
            }
        }
        // Resolve each ownership chain only once, including chains shared
        // by many descendants. Iterative traversal handles deep imports.
        if self.objects.iter().any(|o|o.attachment.is_some()){
            let by_id:std::collections::HashMap<_,_>=self.objects.iter().map(|o|(o.id,o)).collect();
            let mut complete=std::collections::HashSet::new();
            let mut path=Vec::new();
            let mut visiting=std::collections::HashSet::new();
            for o in self.objects.iter().filter(|o|o.attachment.is_some()){
                if complete.contains(&o.id){continue;}
                path.clear();visiting.clear();
                let mut current=o;
                while !complete.contains(&current.id){
                    if !visiting.insert(current.id){return Err("invalid container ownership".into());}
                    path.push(current.id);
                    let Some(a)=&current.attachment else{break;};
                    if a.slot.is_empty(){return Err("invalid container ownership".into());}
                    current=by_id.get(&a.parent).copied().filter(|p|p.layer==current.layer).ok_or("missing container parent")?;
                }
                complete.extend(path.iter().copied());
            }
        }
        validate_geometry_bindings(self)?;
        Ok(())
    }
}

impl Object{
    pub(crate) fn same_content(&self,other:&Self)->bool{
        (self.same_render(other)&&self.display_name==other.display_name&&self.layer==other.layer&&self.construction==other.construction&&self.attachment==other.attachment&&self.geometry_bindings==other.geometry_bindings&&self.remove_with_geometry_source==other.remove_with_geometry_source&&self.lifetime==other.lifetime&&self.intersection==other.intersection&&self.region_source==other.region_source&&self.path_source==other.path_source&&self.layout_base==other.layout_base)||self==other
    }
    /// Immutable payload identity makes unchanged object comparisons cheap,
    /// even when the payload contains thousands of pointer samples.
    pub fn same_render(&self,other:&Self)->bool{
        self.transform==other.transform&&self.same_geometry(other)
    }
    pub(crate) fn same_geometry(&self,other:&Self)->bool{
        self.id==other.id&&self.type_id==other.type_id&&self.schema==other.schema&&self.geometry_unavailable==other.geometry_unavailable&&self.outline==other.outline&&self.resources==other.resources&&std::sync::Arc::ptr_eq(&self.payload,&other.payload)
    }
}
