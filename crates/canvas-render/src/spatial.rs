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
}
impl VisibilityIndex{
    pub fn clear(&mut self){*self=Self::default();}
    pub fn upsert(&mut self,id:u64,bounds:Option<Rect>){
        let bounds=bounds.filter(|r|r.valid());
        self.entries.insert(id,bounds);
        self.delta.insert(id,Some(bounds));
        self.maybe_rebuild();
    }
    pub fn remove(&mut self,id:u64){
        if self.entries.remove(&id).is_some(){self.delta.insert(id,None);self.maybe_rebuild();}
    }
    fn maybe_rebuild(&mut self){
        if self.delta.len()<=128usize.max(self.entries.len()/32).min(2048){return;}
        self.rebuild();
    }
    pub fn rebuild(&mut self){
        self.base=BoundsTree::build(self.entries.iter().filter_map(|(&id,&r)|r.map(|r|(r,id))).collect());
        self.unknown=self.entries.iter().filter_map(|(&id,r)|r.is_none().then_some(id)).collect();
        self.delta.clear();
    }
    pub fn query(&self,bounds:Rect)->Vec<u64>{
        if !bounds.valid(){return self.entries.keys().copied().collect();}
        let mut out=Vec::new();
        if let Some(base)=&self.base{base.query(bounds,&mut out);}
        out.extend(self.unknown.iter().copied());
        out.retain(|id|!self.delta.contains_key(id));
        out.extend(self.delta.iter().filter_map(|(&id,v)|match v{
            Some(Some(r)) if intersects(*r,bounds)=>Some(id),
            Some(None)=>Some(id),_=>None
        }));
        out.sort_unstable();
        out
    }
}
#[cfg(test)]
mod tests{
    use super::*;
    fn rect(x:f64,y:f64)->Rect{Rect{left:x,top:y,right:x+8.,bottom:y+8.}}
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
