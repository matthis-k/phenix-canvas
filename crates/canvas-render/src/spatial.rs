//! Shared conservative spatial hierarchy. Consumers define the payload
//! and domain-specific ordering; the core owns traversal and mutation.
use crate::damage::Rect;
use std::collections::BTreeMap;

fn intersects(a:Rect,b:Rect)->bool{
    a.left<=b.right&&a.right>=b.left&&a.top<=b.bottom&&a.bottom>=b.top
}
/// Finite rectangles only. Unknown bounds belong in a conservative
/// side set, never in the hierarchy's split arithmetic.
pub enum BoundsTree<T>{
    Leaf{bounds:Rect,entries:Vec<(Rect,T)>},
    Branch{bounds:Rect,left:Box<Self>,right:Box<Self>},
}
impl<T:Copy> BoundsTree<T>{
    pub fn build(mut entries:Vec<(Rect,T)>)->Option<Self>{
        let bounds=entries.iter().map(|e|e.0).reduce(Rect::union)?;
        if entries.len()<=8{return Some(Self::Leaf{bounds,entries});}
        let vertical=bounds.bottom-bounds.top>bounds.right-bounds.left;
        let center=|r:Rect|if vertical{r.top*0.5+r.bottom*0.5}else{r.left*0.5+r.right*0.5};
        let mid=entries.len()/2;
        entries.select_nth_unstable_by(mid,|a,b|center(a.0).total_cmp(&center(b.0)));
        let right=entries.split_off(mid);
        Some(Self::Branch{bounds,left:Box::new(Self::build(entries)?),right:Box::new(Self::build(right)?)})
    }
    pub fn query(&self,b:Rect,out:&mut Vec<T>){
        match self{
            Self::Leaf{bounds,entries}=>if intersects(*bounds,b){
                out.extend(entries.iter().filter(|e|intersects(e.0,b)).map(|e|e.1));
            },
            Self::Branch{bounds,left,right}=>if intersects(*bounds,b){left.query(b,out);right.query(b,out);}
        }
    }
}
/// Stable-key visibility index with a bounded update overlay. Unknown
/// bounds are always included. Pan/zoom queries do not rebuild the tree.
#[derive(Default)]
pub struct VisibilityIndex{
    entries:BTreeMap<u64,Option<Rect>>,
    base:Option<BoundsTree<u64>>,
    unknown:Vec<u64>,
    delta:BTreeMap<u64,Option<Option<Rect>>>,
    order:BTreeMap<u64,usize>,
    anchors:std::collections::BTreeSet<u64>,
}
impl VisibilityIndex{
    pub fn clear(&mut self){*self=Self::default();}
    pub fn upsert(&mut self,id:u64,bounds:Option<Rect>){
        self.upsert_deferred(id,bounds);self.maintain();
    }
    pub fn upsert_deferred(&mut self,id:u64,bounds:Option<Rect>){
        let bounds=bounds.filter(|r|r.valid());
        self.entries.insert(id,bounds);
        self.delta.insert(id,Some(bounds));
    }
    pub fn remove(&mut self,id:u64){
        self.remove_deferred(id);self.maintain();
    }
    pub fn remove_deferred(&mut self,id:u64){
        self.anchors.remove(&id);
        if self.entries.remove(&id).is_some(){self.delta.insert(id,None);}
    }
    /// Call once after a complete mutation batch, rather than once per
    /// object during imports. Queries remain correct before maintenance.
    pub fn maintain(&mut self){
        if self.delta.len()<=128usize.max(self.entries.len()/32).min(2048){return;}
        self.rebuild();
    }
    /// The document supplies authoritative order only when it changes.
    /// Compositing barriers must survive visibility culling.
    pub fn set_order(&mut self,ids:&[u64]){
        self.order=ids.iter().enumerate().map(|(i,&id)|(id,i)).collect();
    }
    pub fn set_anchor(&mut self,id:u64,anchor:bool){
        if anchor{self.anchors.insert(id);}else{self.anchors.remove(&id);}
    }
    pub fn ordered_query(&self,bounds:Rect,extra:&[u64])->Vec<u64>{
        // Resolve rank once per candidate, not once per comparator
        // invocation. Sorting contiguous rank/ID pairs also subsumes
        // the previous sort-and-deduplicate by ID.
        let mut ranked:Vec<_>=self.candidates(bounds).into_iter()
            .chain(self.anchors.iter().copied()).chain(extra.iter().copied())
            .filter_map(|id|self.order.get(&id).map(|&rank|(rank,id))).collect();
        ranked.sort_unstable();ranked.dedup();
        ranked.into_iter().map(|(_,id)|id).collect()
    }
    pub fn rebuild(&mut self){
        self.base=BoundsTree::build(self.entries.iter().filter_map(|(&id,&r)|r.map(|r|(r,id))).collect());
        self.unknown=self.entries.iter().filter_map(|(&id,r)|r.is_none().then_some(id)).collect();
        self.delta.clear();
    }
    pub fn query(&self,bounds:Rect)->Vec<u64>{
        let mut ids=self.candidates(bounds);ids.sort_unstable();ids
    }
    fn candidates(&self,bounds:Rect)->Vec<u64>{
        if !bounds.valid(){return self.entries.keys().copied().collect();}
        let mut out=Vec::new();
        if let Some(base)=&self.base{base.query(bounds,&mut out);}
        out.extend(self.unknown.iter().copied());
        out.retain(|id|!self.delta.contains_key(id));
        out.extend(self.delta.iter().filter_map(|(&id,v)|match v{
            Some(Some(r)) if intersects(*r,bounds)=>Some(id),
            Some(None)=>Some(id),_=>None
        }));
        out
    }
}
#[cfg(test)]
mod tests{
    use super::*;
    fn rect(x:f64,y:f64)->Rect{Rect{left:x,top:y,right:x+8.,bottom:y+8.}}
    #[test]fn bulk_updates_remain_queryable_before_and_after_maintenance(){
        let mut index=VisibilityIndex::default();
        for id in 0..10000{index.upsert_deferred(id,Some(rect(id as f64*10.,0.)));}
        assert!(index.base.is_none());
        let before=index.query(rect(30.,0.));
        index.maintain();assert!(index.base.is_some());assert!(index.delta.is_empty());
        assert_eq!(index.query(rect(30.,0.)),before);
        index.remove_deferred(3);
        index.upsert_deferred(4,Some(rect(30.,0.)));
        assert_eq!(index.query(rect(30.,0.)),vec![4]);
    }
    #[test]fn ordered_visibility_preserves_barriers_and_preview_replacements(){
        let mut index=VisibilityIndex::default();
        for id in 0..10000{index.upsert(id,Some(rect(id as f64*10.,0.)));}
        let order:Vec<_>=(0..10000).rev().collect();
        index.set_order(&order);
        index.set_anchor(8000,true);index.set_anchor(5000,true);
        assert_eq!(index.ordered_query(rect(20.,0.),&[9000,2,9000,10001]),vec![9000,8000,5000,2]);
        index.remove(8000);
        index.set_order(&[2,9000,5000]);
        assert_eq!(index.ordered_query(rect(20.,0.),&[9000]),vec![2,9000,5000]);
        index.set_anchor(5000,false);
        assert_eq!(index.ordered_query(rect(20.,0.),&[]),vec![2]);
    }
    #[test]fn visibility_matches_exhaustive_across_edits_and_navigation(){
        let mut index=VisibilityIndex::default();
        for id in 0..10000{index.upsert(id,Some(rect((id%100) as f64*10.,(id/100) as f64*10.)));}
        index.upsert(10001,None);
        index.upsert(10002,Some(Rect{right:f64::NAN,..Rect::default()}));
        index.rebuild();
        for id in 0..40{index.remove(id);index.upsert(500+id,Some(rect(-100.,-100.)));}
        for b in [rect(0.,0.),rect(-100.,-100.),rect(520.,520.),Rect{left:-1000.,top:-1000.,right:2000.,bottom:2000.}]{
            let expected:Vec<_>=index.entries.iter().filter(|(_,r)|r.is_none_or(|r|intersects(r,b))).map(|(&id,_)|id).collect();
            assert_eq!(index.query(b),expected);
        }
        assert_eq!(index.query(Rect{right:f64::NAN,..Rect::default()}).len(),index.entries.len());
    }
}
