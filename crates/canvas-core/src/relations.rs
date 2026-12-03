//! Read-side relationship roles. Structural references still belong to their
//! serialized relation types; this projection is not a storage or remap API.
use super::{Object, RegionRelation};

#[derive(Clone,Copy,Debug,PartialEq,Eq)]
pub(crate) enum RelationRole{
    Handle,
    Intersection,
    Path,
    Region,
    Attachment,
}

impl RelationRole{
    pub(crate) fn cascades_on_removal(self)->bool{
        matches!(self,Self::Path|Self::Attachment)
    }

    /// The original source identity survives a split. Incoming handle
    /// bindings may still resolve it; other source roles require a policy.
    pub(crate) fn blocks_source_split(self)->bool{
        !matches!(self,Self::Handle)
    }
}

impl Object{
    pub fn has_geometry_dependencies(&self)->bool{
        // A declared but malformed empty region must still get validated.
        !self.geometry_bindings.is_empty()||self.intersection.is_some()||self.region_source.is_some()||self.path_source.is_some()
    }

    pub(crate) fn relation_sources(&self,include:impl Fn(RelationRole)->bool)->impl Iterator<Item=(RelationRole,u64)>+'_{
        use RelationRole::*;
        // Select roles before flattening, so ownership-only queries do not
        // walk bindings or region spans they will never consume.
        include(Handle).then_some(&self.geometry_bindings).into_iter().flat_map(|b|b.values().map(|a|(Handle,a.object_id)))
            .chain(self.intersection.as_ref().filter(|_|include(Intersection)).into_iter().flat_map(|r|r.curves.iter().map(|a|(Intersection,a.object_id))))
            .chain(self.path_source.filter(|_|include(Path)).map(|id|(Path,id)))
            .chain(self.region_source.as_ref().filter(|_|include(Region)).into_iter().flat_map(RegionRelation::sources).map(|id|(Region,id)))
            .chain(self.attachment.as_ref().filter(|_|include(Attachment)).map(|a|(Attachment,a.parent)))
    }

    pub fn geometry_sources(&self)->impl Iterator<Item=u64>+'_{
        self.relation_sources(|role|role!=RelationRole::Attachment).map(|(_,id)|id)
    }
}

#[cfg(test)]
mod tests{
    use super::*;
    use crate::{Attachment,CurveIntersection,CurveLocation,CurveSpan,Document,FeatureCoordinate,GeometryAnchor,RegionPath,RegionSpan};
    use serde_json::Value;
    use std::{collections::BTreeSet,sync::Arc};

    fn add(d:&mut Document,layer:u64)->u64{
        d.insert(layer,"test.object",1,Value::Null).unwrap()
    }
    fn object(d:&mut Document,id:u64)->&mut Object{
        Arc::make_mut(&mut d.objects).iter_mut().find(|o|o.id==id).unwrap()
    }

    #[test]
    fn path_and_layout_cascade_but_handle_binding_detaches(){
        let mut d=Document::default();
        let other_layer=d.add_layer("other").unwrap();
        let source=add(&mut d,0);
        let path=add(&mut d,0);
        let child=add(&mut d,other_layer);
        let handle=add(&mut d,0);
        object(&mut d,path).path_source=Some(source);
        object(&mut d,child).attachment=Some(Attachment{parent:path,slot:"child".into()});
        object(&mut d,handle).geometry_bindings.insert("position".into(),GeometryAnchor{
            object_id:source,feature:FeatureCoordinate{feature:"point".into(),coordinate:Value::Null},
        });
        assert_eq!(d.object(child).unwrap().relation_sources(|_|true).collect::<Vec<_>>(),vec![(RelationRole::Attachment,path)]);
        assert_eq!(d.object(child).unwrap().geometry_sources().count(),0);
        d.set_layer_locked(other_layer,true).unwrap();
        assert_eq!(d.remove(source).unwrap_err().to_string(),"child layer locked");
        assert_eq!(d.objects().len(),4);
        d.set_layer_locked(other_layer,false).unwrap();
        assert_eq!(d.removal_closure(&BTreeSet::from([source])).unwrap(),BTreeSet::from([source,path,child]));
        d.remove(source).unwrap();
        assert!(d.object(handle).unwrap().geometry_bindings.is_empty());
    }

    #[test]
    fn incoming_handle_preserves_first_fragment_identity_but_path_blocks_split(){
        let mut d=Document::default();
        let source=add(&mut d,0);
        let handle=add(&mut d,0);
        object(&mut d,handle).geometry_bindings.insert("position".into(),GeometryAnchor{
            object_id:source,feature:FeatureCoordinate{feature:"point".into(),coordinate:Value::Null},
        });
        let fragments=d.replace_fragments(source,vec![Value::Null,Value::Bool(true)]).unwrap();
        assert_eq!(fragments[0],source);
        assert_eq!(d.object(handle).unwrap().geometry_sources().collect::<Vec<_>>(),vec![source]);
        let path=add(&mut d,0);
        object(&mut d,path).path_source=Some(source);
        assert!(d.replace_fragments(source,vec![Value::Null,Value::Null]).is_err());
    }
    #[test]
    fn intersection_and_region_block_source_removal_atomically(){
        let mut d=Document::default();
        let a=add(&mut d,0);
        let b=add(&mut d,0);
        let region=add(&mut d,0);
        let intersection=add(&mut d,0);
        object(&mut d,region).region_source=Some(RegionRelation{
            error:0.01,paths:vec![RegionPath{closed:false,spans:vec![RegionSpan{
                span:CurveSpan{object_id:a,feature:"curve".into(),start:0.,end:1.},crossings:[None,None],
            }]}],
        });
        object(&mut d,intersection).intersection=Some(CurveIntersection{
            curves:[a,b].map(|object_id|CurveLocation{object_id,feature:"curve".into(),coordinate:Value::from(0.5)}),
            orientation:1,
        });
        // The intersection takes diagnostic precedence even though the
        // region occurs first in paint order.
        assert!(d.remove(a).unwrap_err().to_string().contains("dependent intersection"));
        assert_eq!(d.objects().len(),4);
        d.remove(intersection).unwrap();
        assert!(d.remove(a).unwrap_err().to_string().contains("dependent segment or area"));
        assert_eq!(d.objects().len(),3);
        d.remove_many(&BTreeSet::from([a,region])).unwrap();
        assert_eq!(d.objects().iter().map(|o|o.id).collect::<Vec<_>>(),vec![b]);
    }

}
