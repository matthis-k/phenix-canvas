//! The objects, tools and options of all enabled plugins.
use super::*;
use phenix_plugin::PluginSet;

pub struct ObjectContribution(pub Box<dyn ObjectType>);

impl Contribution for ObjectContribution {
    const KIND: &'static str = "canvas.object";
    fn id(&self) -> &str { self.0.id() }
}

pub struct ToolContribution(pub Box<dyn Tool>);

impl Contribution for ToolContribution {
    const KIND: &'static str = "canvas.tool";
    fn id(&self) -> &str { self.0.id() }
}

/// Workspaces are data, not a tool activation or a document type. Built-in
/// and user-authored configurations have the same representation.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub struct Workspace {
    pub id: String,
    pub label: String,
    pub tools: Vec<String>,
}

impl Contribution for Workspace {
    const KIND: &'static str = "canvas.workspace";
    fn id(&self) -> &str { &self.id }
}

impl Workspace {
    pub fn new(id: &str, label: &str, tools: &[&str]) -> Self {
        Self { id: id.into(), label: label.into(), tools: tools.iter().map(|id| (*id).into()).collect() }
    }
    /// Ordered, deduplicated union; absent tools are ignored at resolution.
    pub fn compose<'a>(workspaces: impl IntoIterator<Item = &'a Workspace>) -> Vec<&'a str> {
        let mut seen = BTreeSet::new();
        workspaces.into_iter().flat_map(|w| w.tools.iter().map(String::as_str)).filter(|id| seen.insert(*id)).collect()
    }
}

/// Resolved domain index over leased contributions. Plugin registration, ownership,
/// and lifecycle are exclusively handled by phenix-plugin.
#[derive(Default)]
pub struct Contributions {
    // Drop cached plugin-owned mathematical views before provider leases.
    mathematical_cache:std::sync::Mutex<mathematical_views::RepresentationCache>,
    pub(crate) intersection_solvers:Vec<ContributionHandle<IntersectionContribution>>,
    pub(crate) mathematical_conversions:Vec<ContributionHandle<ConversionContribution>>,
    pub(crate) objects: BTreeMap<String, ContributionHandle<ObjectContribution>>,
    pub(crate) tools: BTreeMap<String, ContributionHandle<ToolContribution>>,
    extensions:Vec<ContributionHandle<ToolExtensionContribution>>,
    workspaces: BTreeMap<String, ContributionHandle<Workspace>>,
    hit_bounds:std::sync::Mutex<BTreeMap<u64,(Object,Option<[f64;4]>)>>,
    geometry_cache:std::sync::Mutex<GeometryCache>,
    selection_hulls:std::sync::Mutex<selection_frame::HullCache>,
}
// Derived local render geometry is disposable. The object payload remains
// authoritative, and transformed placements can share the same local paths.
const GEOMETRY_CACHE_BUDGET:usize=32*1024*1024;
const GEOMETRY_CACHE_ENTRIES:usize=1024;
struct CachedGeometry{object:Object,paths:std::sync::Arc<Vec<Primitive>>}
struct GeometryCache{storage:canvas_render::cache::Cache<u64,CachedGeometry>}

impl Default for GeometryCache{
    fn default()->Self{Self{storage:canvas_render::cache::Cache::with_limits(GEOMETRY_CACHE_BUDGET,GEOMETRY_CACHE_ENTRIES)}}
}

impl GeometryCache{
    fn get(&mut self,o:&Object)->Option<std::sync::Arc<Vec<Primitive>>>{
        let entry=self.storage.get(&o.id)?;
        entry.object.same_geometry(o).then(||entry.paths.clone())
    }
    fn remove(&mut self,id:u64){self.storage.remove(&id);}
    fn insert(&mut self,o:&Object,paths:std::sync::Arc<Vec<Primitive>>){
        self.remove(o.id);
        let bytes=paths.capacity().saturating_mul(std::mem::size_of::<Primitive>()).saturating_add(
            paths.iter().map(|p|match p{Primitive::Path{commands,..}|Primitive::PaintedPath{commands,..}=>commands.capacity().saturating_mul(std::mem::size_of::<PathCommand>()),Primitive::Ribbon{sections,..}=>sections.capacity().saturating_mul(std::mem::size_of::<RibbonSection>()),_=>0}).fold(0usize,usize::saturating_add));
        self.storage.put(o.id,CachedGeometry{object:o.clone(),paths},bytes.saturating_add(std::mem::size_of::<CachedGeometry>()));
    }
}

impl Contributions {
    // Capture the exact leased provider set, without sharing mutable derived
    // caches between a detached preview and the live document.
    pub(crate) fn detached(&self)->Self{
        Self{
            intersection_solvers:self.intersection_solvers.clone(),
            mathematical_conversions:self.mathematical_conversions.clone(),
            objects:self.objects.clone(),tools:self.tools.clone(),extensions:self.extensions.clone(),
            workspaces:self.workspaces.clone(),
            ..Self::default()
        }
    }
    pub fn resolve(set: &PluginSet) -> Result<Self> {
        let mut result = Self::default();
        for snapshot in set.snapshots() {
            for (_, kind, id) in snapshot.keys() {
                match kind {
                    ObjectContribution::KIND => {
                        let handle = snapshot.get::<ObjectContribution>(id).ok_or("invalid object contribution")?;
                        if result.objects.insert(id.into(), handle).is_some() { return Err(format!("ambiguous object type {id}").into()); }
                    }
                    ToolContribution::KIND => {
                        let handle = snapshot.get::<ToolContribution>(id).ok_or("invalid tool contribution")?;
                        if result.tools.insert(id.into(), handle).is_some() { return Err(format!("ambiguous tool {id}").into()); }
                    }
                    ToolExtensionContribution::KIND => {
                        let handle=snapshot.get::<ToolExtensionContribution>(id).ok_or("invalid tool extension")?;
                        if result.extensions.iter().any(|e|e.id()==id){return Err(format!("ambiguous tool extension {id}").into());}
                        result.extensions.push(handle);
                    }
                    ConversionContribution::KIND => {
                        let handle=snapshot.get::<ConversionContribution>(id).ok_or("invalid mathematical conversion")?;
                        if result.mathematical_conversions.iter().any(|s|s.id()==id){return Err(format!("ambiguous mathematical conversion {id}").into());}
                        result.mathematical_conversions.push(handle);
                    }
                    IntersectionContribution::KIND => {
                        let handle=snapshot.get::<IntersectionContribution>(id).ok_or("invalid intersection strategy")?;
                        if result.intersection_solvers.iter().any(|s|s.id()==id){return Err(format!("ambiguous intersection strategy {id}").into());}
                        result.intersection_solvers.push(handle);
                    }
                    Workspace::KIND => {
                        let handle = snapshot.get::<Workspace>(id).ok_or("invalid workspace contribution")?;
                        if result.workspaces.insert(id.into(), handle).is_some() { return Err(format!("ambiguous workspace {id}").into()); }
                    }
                    _ => {}
                }
            }
        }
        result.mathematical_conversions.sort_by(|a,b|b.priority().cmp(&a.priority()).then_with(||a.id().cmp(b.id())));
        result.intersection_solvers.sort_by(|a,b|b.priority().cmp(&a.priority()).then_with(||a.id().cmp(b.id())));
        result.extensions.sort_by(|a,b|a.0.order().cmp(&b.0.order()).then_with(||a.id().cmp(b.id())));
        result.drop_unused_extensions();
        Ok(result)
    }
    pub(crate) fn mathematical_views(&self,object:&Object,index:usize,curve:&dyn Curve)->Arc<RepresentationSet>{
        if let Ok(mut cache)=self.mathematical_cache.lock(){if let Some(v)=cache.get(object,index){return v;}}
        // Do not execute contributed code while holding the cache lock.
        let views=Arc::new(RepresentationSet::build(curve,object.transform,&self.mathematical_conversions));
        if let Ok(mut cache)=self.mathematical_cache.lock(){cache.put(object,index,views.clone());}
        views
    }
    /// Restrict the resolved application tool surface without removing object
    /// providers required to open existing documents. The composition owner,
    /// not core or the renderer, decides which contributions to enable.
    pub fn restrict_tools(mut self, enabled:impl Fn(&str)->bool)->Self{
        self.tools.retain(|id,_|enabled(id));
        self.workspaces.retain(|_,w|w.tools.iter().any(|id|self.tools.contains_key(id)));
        self.drop_unused_extensions();
        self
    }
    fn drop_unused_extensions(&mut self){
        self.extensions.retain(|e|self.tools.values().any(|t|e.0.offered_with(t.0.as_ref())));
    }
    pub fn extensions(&self)->impl Iterator<Item=&dyn ToolExtension>{self.extensions.iter().map(|e|e.0.as_ref())}
    pub fn tool_ids(&self) -> impl Iterator<Item = &str> { self.tools.keys().map(String::as_str) }
    pub fn object_ids(&self) -> impl Iterator<Item = &str> { self.objects.keys().map(String::as_str) }
    pub fn workspaces(&self) -> impl Iterator<Item = &Workspace> { self.workspaces.values().map(|w| &**w) }
    pub fn workspace_tools<'a>(&self, workspaces: impl IntoIterator<Item = &'a Workspace>) -> Vec<&'a str> {
        Workspace::compose(workspaces).into_iter().filter(|id| self.tools.contains_key(*id)).collect()
    }
    pub fn tools(&self) -> impl Iterator<Item = &dyn Tool> { self.tools.values().map(|t| t.0.as_ref()) }
    pub fn gesture(&self, id: &str) -> Option<&dyn GestureTool> { self.tools.get(id)?.0.gesture() }
    pub fn uniform_coverage(&self,o:&Object)->bool{
        self.objects.get(&o.type_id).is_some_and(|p|p.0.uniform_coverage(o.schema,&o.payload))
    }
    pub fn resolved_named_color(&self,o:&Object,palette:&NamedPalette)->Option<ResolvedNamedColor>{
        if o.outline.is_some(){return None;}
        let provider=self.objects.get(&o.type_id)?;
        Some(palette.resolve(provider.0.named_color_binding(o.schema,&o.payload)?))
    }
    pub fn contact_segments(&self,o:&Object,palette:&NamedPalette)->Result<Option<Vec<canvas_render::textured::Contact>>>{
        if o.outline.is_some()||o.geometry_unavailable{return Ok(None);}
        let Some(p)=self.objects.get(&o.type_id)else{return Ok(None);};
        let Some(mut contacts)=p.0.contact_segments(o.schema,&o.payload)?else{return Ok(None);};
        if let Some(resolved)=self.resolved_named_color(o,palette){resolved.paint_contacts(&mut contacts);}
        Ok(Some(contacts))
    }
    pub(crate) fn object_paths(&self,o:&Object)->Result<Option<std::sync::Arc<Vec<Primitive>>>>{
        if o.geometry_unavailable{return Ok(None);}
        if let Some(paths)=self.geometry_cache.lock().map_err(|_|"geometry cache poisoned")?.get(o){return Ok(Some(paths));}
        let Some(provider)=self.objects.get(&o.type_id)else{return Ok(None);};
        let mut paths=vec![];render_object(provider.0.as_ref(),o,&mut paths)?;
        let paths=std::sync::Arc::new(paths);
        self.geometry_cache.lock().map_err(|_|"geometry cache poisoned")?.insert(o,paths.clone());
        Ok(Some(paths))
    }
    pub(crate) fn selection_hull(&self,o:&Object)->Result<std::sync::Arc<Vec<Point>>>{
        if o.geometry_unavailable{return Ok(Arc::new(vec![]));}
        if let Some(hull)=self.selection_hulls.lock().map_err(|_|"selection hull cache poisoned")?.get(o){return Ok(hull);}
        let mut hull=self.object_paths(o)?.map_or_else(Vec::new,|p|paint_hull(&p));
        if hull.is_empty(){
            if let Some(paths)=self.objects.get(&o.type_id).map(|p|p.0.reference_paths(o.schema,&o.payload)).transpose()?.flatten(){hull=paint_hull(&paths);}
        }
        let hull=std::sync::Arc::new(hull);
        self.selection_hulls.lock().map_err(|_|"selection hull cache poisoned")?.put(o,hull.clone());
        Ok(hull)
    }
    pub(crate) fn remember_hit_bounds(&self,o:&Object,paths:&[Primitive])->Result<()>{
        let bounds=interaction::conservative_bounds(paths,o.transform);
        self.hit_bounds.lock().map_err(|_|"bounds cache poisoned")?.insert(o.id,(o.clone(),bounds));
        Ok(())
    }
    pub(crate) fn hit_bounds(&self,o:&Object)->Result<Option<[f64;4]>>{
        if o.geometry_unavailable{return Ok(None);}
        if let Some((_,bounds))=self.hit_bounds.lock().map_err(|_|"bounds cache poisoned")?.get(&o.id).filter(|(p,_)|p.same_render(o)){
            return Ok(*bounds);
        }
        let local=if o.outline.is_none(){match self.objects.get(&o.type_id){Some(p)=>p.0.paint_bounds(o.schema,&o.payload)?,None=>None}}else{None};
        let bounds=if let Some([l,t,r,b])=local{
            let corners=[Point::new(l,t),Point::new(r,t),Point::new(l,b),Point::new(r,b)].map(|p|o.transform.apply(p));
            Some(corners.iter().fold([f64::INFINITY,f64::INFINITY,f64::NEG_INFINITY,f64::NEG_INFINITY],|a,p|[a[0].min(p.x),a[1].min(p.y),a[2].max(p.x),a[3].max(p.y)]))
        }else{
            let Some(paths)=self.object_paths(o)?else{return Ok(None);};
            interaction::conservative_bounds(&paths,o.transform)
        };
        self.hit_bounds.lock().map_err(|_|"bounds cache poisoned")?.insert(o.id,(o.clone(),bounds));
        Ok(bounds)
    }
    pub(crate) fn invalidate_changes(&self,changes:&DocumentChanges){
        if let Ok(mut cache)=self.mathematical_cache.lock(){
            for (id,change) in &changes.objects{
                if match (&change.before,&change.after){(Some(a),Some(b))=>!a.same_geometry(b)||a.transform!=b.transform,_=>true}{cache.remove_object(*id);}
            }
        }
        if let Ok(mut cache)=self.hit_bounds.lock(){
            for (id,change) in &changes.objects{if change.render_changed(){cache.remove(id);}}
        }
        if let Ok(mut cache)=self.geometry_cache.lock(){
            for (id,change) in &changes.objects{
                if match (&change.before,&change.after){(Some(a),Some(b))=>!a.same_geometry(b),_=>true}{cache.remove(*id);}
            }
        }
        if let Ok(mut cache)=self.selection_hulls.lock(){
            for (id,change) in &changes.objects{
                if match (&change.before,&change.after){(Some(a),Some(b))=>!a.same_geometry(b),_=>true}{cache.remove(*id);}
            }
        }
    }
    pub(crate) fn validate_known(&self, doc: &Document) -> Result<()> {self.validate_changes(doc,None)}
    pub(crate) fn validate_changes(&self,doc:&Document,previous:Option<&Document>)->Result<()>{
        if previous.is_some_and(|p|doc.next_id>=p.next_id&&crate::ObjectList::same(&p.objects,&doc.objects)&&Arc::ptr_eq(&p.layers,&doc.layers)&&Arc::ptr_eq(&p.assets,&doc.assets)){
            doc.named_palette.validate()?;
            return doc.measurement.validate();
        }
        doc.validate()?;
        if previous.is_some_and(|p|crate::ObjectList::same(&p.objects,&doc.objects)){return Ok(());}
        // Most edits retain object order, including appending a stroke or
        // editing an existing payload. Compare by position until the first
        // displaced ID; build a lookup only for actual structural edits.
        let prior=previous.map_or(&[][..],Document::objects);
        let prefix=prior.iter().zip(doc.objects()).take_while(|(a,b)|a.id==b.id).count();
        let displaced=if prefix<prior.len()&&prefix<doc.objects().len(){
            prior[prefix..].iter().map(|o|(o.id,o)).collect::<std::collections::HashMap<_,_>>()
        }else{std::collections::HashMap::new()};
        for (index,o) in doc.objects().iter().enumerate(){
            let before=if index<prefix{Some(&prior[index])}else{displaced.get(&o.id).copied()};
            if before.is_some_and(|p|p.type_id==o.type_id&&p.schema==o.schema&&std::sync::Arc::ptr_eq(&p.payload,&o.payload)){continue;}
            if let Some(provider)=self.objects.get(o.type_id.as_str()){provider.0.validate(o.schema,&o.payload)?;}
        }
        validate_attachments(self,doc)?;
        Ok(())
    }
}
