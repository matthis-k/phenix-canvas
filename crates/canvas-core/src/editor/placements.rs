//! Edits of a single placed object.
use super::*;

impl Editor {
    /// Explicitly bind a provider-owned paint channel to an exact key.
    /// No key means use the original authored literal color.
    pub fn set_named_color_binding(&mut self,id:u64,key:Option<&str>)->Result<bool>{
        if let Some(key)=key{validate_named_color_key(key)?;}
        let object=self.document.editable_object(id).ok_or("object not editable")?;
        let provider=self.contributions.objects.get(&object.type_id).ok_or("missing object provider")?;
        let payload=provider.0.edit_named_color_binding(object.schema,&object.payload,key)?;
        if *object.payload==payload{return Ok(false);}
        provider.0.validate(object.schema,&payload)?;
        let mut next=self.document.clone();
        next.set_payload(id,payload)?;
        self.commit_document(next);
        Ok(true)
    }
    pub fn placement_bounds(&self,id:u64)->Result<Option<[f64;4]>>{
        let Some(o)=self.document.object(id)else{return Ok(None);};
        self.contributions.hit_bounds(o)
    }
    /// Explicit placement management, independent of the canvas tool's focus.
    pub fn rename_placement(&mut self,id:u64,name:&str)->Result<()>{
        let mut next=self.document.clone();
        next.name_placement(id,name)?;
        if !next.same_snapshot(&self.document){self.commit_document(next);}
        Ok(())
    }
    pub fn delete_placement(&mut self,id:u64)->Result<()>{
        self.document.editable_object(id).ok_or("frame is hidden or locked")?;
        let mut next=self.document.clone();
        next.remove(id)?;
        self.commit_document(next);
        self.selection.retain(|id|self.document.object(*id).is_some());
        self.focus=None;self.control_state.clear();self.selection_pivot=None;
        self.reconcile_layer();
        Ok(())
    }
    pub fn duplicate_placement(&mut self,id:u64,name:&str,delta:Point)->Result<u64>{
        if !valid_display_name(name)||!delta.x.is_finite()||!delta.y.is_finite(){return Err("invalid placement copy".into());}
        let mut next=self.document.clone();
        let root=next.editable_object(id).ok_or("frame is hidden or locked")?;
        if root.attachment.is_some(){return Err("select the enclosing frame first".into());}
        let mut objects=next.frame_descendants(id);
        objects.insert(id);
        // Include layout-owned objects, not arbitrary geometry consumers.
        let mut attached=BTreeMap::<u64,Vec<u64>>::new();
        for o in next.objects.iter(){
            if let Some(a)=&o.attachment{attached.entry(a.parent).or_default().push(o.id);}
        }
        let mut queue=objects.iter().copied().collect::<Vec<_>>();
        while let Some(parent)=queue.pop(){
            if let Some(children)=attached.get(&parent){
                for &child in children{if objects.insert(child){queue.push(child);}}
            }
        }
        let source_layers=next.layers.iter().filter(|l|l.frame.is_some_and(|f|objects.contains(&f))).cloned().collect::<Vec<_>>();
        let mut source_objects=next.objects.iter().filter(|o|objects.contains(&o.id)).cloned().collect::<Vec<_>>();
        if source_objects.len()>50_000{return Err("frame is too large to duplicate in one operation".into());}
        let mut keys=objects;
        keys.extend(source_layers.iter().map(|l|l.id));
        let mut remap=BTreeMap::new();
        // Keep ownership's allocation order, independent of paint or stack order.
        for key in keys{remap.insert(key,next.allocate()?);}
        let new_id=remap[&id];
        for mut layer in source_layers{
            layer.id=remap[&layer.id];
            layer.frame=layer.frame.map(|owner|remap[&owner]);
            Arc::make_mut(&mut next.layers).push(layer);
        }
        for o in &mut source_objects{
            o.remap_relations(&remap)?;
            if o.id==id{o.display_name=Some(name.into());}
            o.id=remap[&o.id];
            o.layer=remap.get(&o.layer).copied().unwrap_or(o.layer);
            o.transform=o.transform.then(Transform::translation(delta));
        }
        next.objects.make_mut().extend(source_objects);
        self.contributions.validate_changes(&next,Some(&self.document))?;
        self.commit_document(next);
        Ok(new_id)
    }
}
