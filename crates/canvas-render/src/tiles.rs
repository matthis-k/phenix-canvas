//! Document-anchored raster tiles on a physical-pixel lattice at one
//! raster scale. Shared cache policy owns budget, recency and invalidation;
//! native adapters supply image/texture resources and their actual byte cost.
use crate::damage::Rect;
pub const SIDE:i32=256;
pub const GUTTER:i32=4;
pub const MAX_TILES:usize=256;
pub const RETAINED_SIDE:i32=128;
pub const RETAINED_GUARD:i32=2;
pub const RETAINED_MAX_TILES:usize=16384;
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct RasterTile{
    pub key_x:i64,pub key_y:i64,
    pub screen_x:f64,pub screen_y:f64,
}
/// Include every complete lattice tile intersecting the visible extent.
/// Fractional viewport translations affect presentation, not tile identity.
pub fn visible(extent:Rect,offset_x:f64,offset_y:f64)->Option<Vec<RasterTile>>{
    if !extent.valid()||!offset_x.is_finite()||!offset_y.is_finite(){return None;}
    if extent.left==extent.right||extent.top==extent.bottom{return Some(vec![]);}
    let side=f64::from(SIDE);
    let x0=((extent.left-offset_x)/side).floor();
    let y0=((extent.top-offset_y)/side).floor();
    let x1=((extent.right-offset_x)/side).ceil();
    let y1=((extent.bottom-offset_y)/side).ceil();
    // Bound both arithmetic and native texture work for pathological views.
    if [x0,y0,x1,y1].iter().any(|v|!v.is_finite()||v.abs()>1e9){return None;}
    let (x0,y0,x1,y1)=(x0 as i64,y0 as i64,x1 as i64,y1 as i64);
    let count=(x1-x0).checked_mul(y1-y0)?;
    if count<0||count>MAX_TILES as i64{return None;}
    let mut out=Vec::with_capacity(count as usize);
    for y in y0..y1{for x in x0..x1{
        out.push(RasterTile{key_x:x,key_y:y,screen_x:x as f64*side+offset_x,screen_y:y as f64*side+offset_y});
    }}
    Some(out)
}
/// Ordered paint membership of each visible tile. Bin by object extent,
/// rather than testing every object against every visible tile.
#[repr(C)]
#[derive(Clone,Copy,Debug)]
pub struct RasterWork{pub tile:RasterTile,pub member_start:usize,pub member_count:usize}
#[derive(Default)]
pub struct RasterPlan{pub work:Vec<RasterWork>,pub members:Vec<usize>}
pub fn raster_plan(extent:Rect,offset_x:f64,offset_y:f64,objects:&[Rect])->Option<RasterPlan>{
    let tiles=visible(extent,offset_x,offset_y)?;
    let mut out=RasterPlan::default();
    if tiles.is_empty(){return Some(out);}
    let x0=tiles[0].key_x;let y0=tiles[0].key_y;
    let last=tiles.last()?;
    let cols=(last.key_x-x0+1) as usize;
    let mut bins=vec![Vec::new();tiles.len()];
    let side=f64::from(SIDE);let gutter=f64::from(GUTTER);
    let axis=|lo:f64,hi:f64,offset:f64,first:i64,last:i64|{
        let a=((lo-offset-gutter)/side).floor().max(first as f64);
        let b=((hi-offset+gutter)/side).ceil().min((last+1) as f64);
        (a as i64)..(b as i64)
    };
    let first=tiles[0];
    // Reject distant objects before floor/ceil and integer conversions.
    // Compare against the complete tile lattice, including filter gutters.
    let left=first.screen_x-gutter;let top=first.screen_y-gutter;
    let right=last.screen_x+side+gutter;let bottom=last.screen_y+side+gutter;
    let mut assignments=0usize;
    for (i,r) in objects.iter().enumerate(){
        if !r.valid(){return None;}
        if r.left==r.right||r.top==r.bottom||r.right<=left||r.left>=right||r.bottom<=top||r.top>=bottom{continue;}
        let xs=axis(r.left,r.right,offset_x,x0,last.key_x);
        let ys=axis(r.top,r.bottom,offset_y,y0,last.key_y);
        if xs.is_empty()||ys.is_empty(){continue;}
        let count=(xs.end-xs.start) as usize*(ys.end-ys.start) as usize;
        assignments=assignments.checked_add(count)?;
        if assignments>2_000_000{return None;}
        for y in ys{for x in xs.clone(){
            bins[(y-y0) as usize*cols+(x-x0) as usize].push(i);
        }}
    }
    for (tile,members) in tiles.into_iter().zip(bins){
        if members.is_empty(){continue;}
        out.work.push(RasterWork{tile,member_start:out.members.len(),member_count:members.len()});
        out.members.extend(members);
    }
    Some(out)
}
/// Group adjacent cold tiles into bounded horizontal strips. The union of
/// member indices preserves authoritative paint order. Cached tiles break
/// a strip so a warm region never needs to be repainted.
#[repr(C)]
#[derive(Clone,Copy,Debug)]
pub struct RasterBatch{pub first:usize,pub count:usize,pub member_start:usize,pub member_count:usize}
#[derive(Default)]
pub struct RasterBatches{pub work:Vec<RasterBatch>,pub members:Vec<usize>}
pub fn cold_batches(plan:&RasterPlan,cold:&[u8])->Option<RasterBatches>{
    if cold.len()!=plan.work.len(){return None;}
    let mut out=RasterBatches::default();
    let mut i=0;
    while i<plan.work.len(){
        if cold[i]==0{i+=1;continue;}
        let first=i;i+=1;
        while i<plan.work.len()&&i-first<4&&cold[i]!=0{
            let a=plan.work[i-1].tile;let b=plan.work[i].tile;
            if a.key_y!=b.key_y||a.key_x+1!=b.key_x{break;}
            i+=1;
        }
        // Membership lists are already ordered. Merge at most four
        // sorted slices without per-member tree allocations.
        let mut lists:[&[usize];4]=[&[];4];
        for (slot,tile) in lists.iter_mut().zip(&plan.work[first..i]){
            *slot=&plan.members[tile.member_start..tile.member_start+tile.member_count];
        }
        let start=out.members.len();
        while let Some(next)=lists.iter().filter_map(|l|l.first().copied()).min(){
            out.members.push(next);
            for list in &mut lists{
                if list.first()==Some(&next){*list=&list[1..];}
            }
        }
        out.work.push(RasterBatch{first,count:i-first,member_start:start,member_count:out.members.len()-start});
    }
    Some(out)
}
/// Prefer visible-center work when a frame cannot finish every cold strip.
pub fn prioritize_batches(plan:&RasterPlan,batches:&mut RasterBatches,center_x:f64,center_y:f64){
    if !center_x.is_finite()||!center_y.is_finite(){return;}
    let distance=|b:&RasterBatch|{
        let t=plan.work[b.first].tile;
        let x=t.screen_x+f64::from(SIDE)*b.count as f64*0.5-center_x;
        let y=t.screen_y+f64::from(SIDE)*0.5-center_y;
        x.hypot(y)
    };
    batches.work.sort_by(|a,b|distance(a).total_cmp(&distance(b)).then(a.first.cmp(&b.first)));
}
/// Initial defaults, in physical pixels and seconds. The near ring is
/// unconditional; only the leading edge expands with measured velocity.
pub const PREFETCH_HORIZON_SECONDS:f64=0.15;
pub const PREFETCH_MAX_RINGS:f64=3.;
pub const PREFETCH_MAX_MARGIN:f64=SIDE as f64*PREFETCH_MAX_RINGS;
/// Exponential smoothing in physical pixels/second. A paused gesture
/// starts a new estimate; neither an old sample nor a zoom predicts pan.
pub fn pan_velocity(previous:[f64;2],delta:[f64;2],seconds:f64)->[f64;2]{
    if !seconds.is_finite()||seconds<=0.||seconds>0.15||delta.iter().any(|x|!x.is_finite()){return [0.;2];}
    let dt=seconds.max(0.008);
    let weight=1.-(-dt/0.04).exp();
    std::array::from_fn(|i|{
        let prior=if previous[i].is_finite(){previous[i]}else{0.};
        let sample=(delta[i]/dt).clamp(-20_000.,20_000.);
        (prior*(1.-weight)+sample*weight).clamp(-20_000.,20_000.)
    })
}
pub fn prefetch_extent(view:Rect,vx:f64,vy:f64)->Option<Rect>{
    if !view.valid()||view.right<=view.left||view.bottom<=view.top{return None;}
    let side=f64::from(SIDE);
    let reach=|v:f64|if v.is_finite(){
        (v.abs()*PREFETCH_HORIZON_SECONDS/side).ceil().clamp(1.,PREFETCH_MAX_RINGS)*side
    }else{side};
    Some(Rect{
        left:view.left-if vx>0.{reach(vx)}else{side},
        right:view.right+if vx<0.{reach(vx)}else{side},
        top:view.top-if vy>0.{reach(vy)}else{side},
        bottom:view.bottom+if vy<0.{reach(vy)}else{side},
    })
}
/// First fill the near ring, biased towards the predicted direction.
/// Then fill farther leading tiles. Never select already visible/warm work.
pub fn prefetch_candidates(plan:&RasterPlan,view:Rect,cold:&[u8],vx:f64,vy:f64,limit:usize)->Vec<usize>{
    if !view.valid()||cold.len()!=plan.work.len(){return vec![];}
    let side=f64::from(SIDE);
    let speed=vx.hypot(vy);
    let direction=if speed.is_finite()&&speed>32.{[-vx/speed,-vy/speed]}else{[0.,0.]};
    let mut candidates:Vec<_>=plan.work.iter().enumerate().filter(|(i,w)|{
        let t=w.tile;
        cold[*i]!=0&&(t.screen_x+side<=view.left||t.screen_x>=view.right||
            t.screen_y+side<=view.top||t.screen_y>=view.bottom)
    }).map(|(i,w)|{
        let t=w.tile;
        let x=(view.left-t.screen_x-side).max(t.screen_x-view.right).max(0.);
        let y=(view.top-t.screen_y-side).max(t.screen_y-view.bottom).max(0.);
        let dx=t.screen_x+side*0.5-(view.left+view.right)*0.5;
        let dy=t.screen_y+side*0.5-(view.top+view.bottom)*0.5;
        let ring=(x.max(y)/side).floor();
        let bias=-(dx*direction[0]+dy*direction[1]);
        (i,ring,bias,dx.hypot(dy))
    }).collect();
    candidates.sort_by(|a,b|a.1.total_cmp(&b.1).then(a.2.total_cmp(&b.2))
        .then(a.3.total_cmp(&b.3)).then(a.0.cmp(&b.0)));
    candidates.into_iter().take(limit.min(8)).map(|(i,_,_,_)|i).collect()
}
/// CPU viewport reuse must only capture complete, unclipped tiles.
pub fn complete(offset_x:i64,offset_y:i64,width:i32,height:i32)->Option<Vec<RasterTile>>{
    if offset_x.unsigned_abs()>1_000_000_000||offset_y.unsigned_abs()>1_000_000_000||width<0||height<0{return None;}
    let side=i64::from(RETAINED_SIDE);
    let guard=i64::from(RETAINED_GUARD);
    let ceil=|v:i64| -(-v).div_euclid(side);
    let x0=ceil(guard-offset_x);let y0=ceil(guard-offset_y);
    let x1=(i64::from(width)-guard-offset_x).div_euclid(side);
    let y1=(i64::from(height)-guard-offset_y).div_euclid(side);
    let count=(x1-x0).max(0).checked_mul((y1-y0).max(0))?;
    if count>RETAINED_MAX_TILES as i64{return None;}
    if count==0{return Some(vec![]);}
    let mut out=Vec::with_capacity(count as usize);
    for y in y0..y1{for x in x0..x1{
        out.push(RasterTile{key_x:x,key_y:y,screen_x:(x*side+offset_x) as f64,screen_y:(y*side+offset_y) as f64});
    }}
    Some(out)
}
pub fn contained(x:i64,y:i64,offset_x:i64,offset_y:i64,width:i32,height:i32)->bool{
    let side=i64::from(RETAINED_SIDE);let guard=i64::from(RETAINED_GUARD);
    let Some(x)=x.checked_mul(side).and_then(|n|n.checked_add(offset_x))else{return false;};
    let Some(y)=y.checked_mul(side).and_then(|n|n.checked_add(offset_y))else{return false;};
    x>=guard&&y>=guard&&x<=i64::from(width)-guard-side&&y<=i64::from(height)-guard-side
}
#[cfg(test)]
use std::collections::BTreeSet;
/// A scope identifies composition, raster scale and content generation.
/// Coordinates are shared across CPU and GPU caches; never depend on pan.
#[derive(Clone,Debug,PartialEq,Eq,PartialOrd,Ord)]
pub struct CacheKey{pub scope:Vec<u8>,pub x:i64,pub y:i64}
/// Spatial policy composed with the generic resource cache.
#[derive(Clone)]
pub struct Cache<V>{storage:crate::cache::Cache<CacheKey,V>,side:i32}
impl<V> Cache<V>{
    pub fn new(budget:usize,side:i32)->Self{Self{storage:crate::cache::Cache::new(budget),side:side.max(1)}}
    pub fn bytes(&self)->usize{self.storage.bytes()}
    pub fn keys(&self)->impl Iterator<Item=&CacheKey>{self.storage.keys()}
    pub fn contains(&self,key:&CacheKey)->bool{self.storage.contains(key)}
    pub fn clear(&mut self){self.storage.clear();}
    pub fn get(&mut self,key:&CacheKey)->Option<&V>{self.storage.get(key)}
    pub fn put(&mut self,key:CacheKey,value:V,bytes:usize){self.storage.put(key,value,bytes);}
    pub fn remove(&mut self,key:&CacheKey)->Option<V>{self.storage.remove(key)}
    pub fn acquire<B:crate::cache::ResourceBackend<CacheKey,Resource=V>>(&mut self,key:CacheKey,backend:&mut B)->Result<(V,bool),B::Error> where V:Clone{
        self.storage.acquire(key,backend)
    }
    /// Damage is half-open on the named scope's lattice.
    pub fn invalidate(&mut self,scope:&[u8],damage:&[Rect])->usize{
        let unknown=damage.iter().any(|r|!r.valid());
        let side=f64::from(self.side);
        self.storage.invalidate(|k|{
            if k.scope!=scope{return false;}
            let x=k.x as f64*side;let y=k.y as f64*side;
            unknown||damage.iter().any(|r|r.left<x+side&&r.right>x&&r.top<y+side&&r.bottom>y)
        })
    }
}
#[cfg(test)]
mod tests{
    use super::*;
    #[test]fn pan_keeps_world_tile_identity_including_fractional_offsets(){
        let r=Rect{left:0.,top:0.,right:512.,bottom:256.};
        let a=visible(r,0.,0.).unwrap();
        assert_eq!(a.len(),2);
        let b=visible(r,-32.5,0.25).unwrap();
        let same=b.iter().find(|t|t.key_x==1&&t.key_y==0).unwrap();
        assert_eq!(same.screen_x,223.5);
        assert_eq!(same.screen_y,0.25);
        let c=visible(r,256.,0.).unwrap();
        assert_eq!(c[0].key_x,-1);
        assert_eq!(c[1].key_x,0);
        assert_eq!(c[1].screen_x,256.);
    }
    #[test]fn ordered_membership_matches_exhaustive_and_batches_respect_hits(){
        let extent=Rect{left:0.,top:0.,right:1280.,bottom:720.};
        let objects:Vec<_>=(0..300).map(|i|{
            let x=(i*83%1500) as f64-100.;let y=(i*47%900) as f64-100.;
            Rect{left:x,top:y,right:x+80.,bottom:y+90.}
        }).collect();
        for (ox,oy) in [(0.,0.),(-31.5,123.25),(256.,-256.)]{
            let p=raster_plan(extent,ox,oy,&objects).unwrap();
            let tiles=visible(extent,ox,oy).unwrap();
            let expected:Vec<_>=tiles.into_iter().filter_map(|t|{
                let members:Vec<_>=objects.iter().enumerate().filter(|(_,r)|
                    r.left<t.screen_x+260.&&r.right>t.screen_x-4.&&r.top<t.screen_y+260.&&r.bottom>t.screen_y-4.
                ).map(|(i,_)|i).collect();
                (!members.is_empty()).then_some((t,members))
            }).collect();
            assert_eq!(p.work.len(),expected.len());
            for (w,(t,ids)) in p.work.iter().zip(expected){
                assert_eq!(w.tile,t);
                assert_eq!(&p.members[w.member_start..w.member_start+w.member_count],ids);
            }
            let cold:Vec<_>=(0..p.work.len()).map(|i|u8::from(i%5!=2)).collect();
            let batches=cold_batches(&p,&cold).unwrap();
            let mut seen=vec![0;p.work.len()];
            for b in batches.work{
                assert!((1..=4).contains(&b.count));
                let tiles=&p.work[b.first..b.first+b.count];
                let expected:std::collections::BTreeSet<_>=tiles.iter().flat_map(|w|
                    p.members[w.member_start..w.member_start+w.member_count].iter().copied()).collect();
                assert_eq!(batches.members[b.member_start..b.member_start+b.member_count],expected.into_iter().collect::<Vec<_>>());
                for i in b.first..b.first+b.count{seen[i]+=1;assert_eq!(cold[i],1);}
                assert!(tiles.windows(2).all(|w|w[0].tile.key_y==w[1].tile.key_y&&w[0].tile.key_x+1==w[1].tile.key_x));
            }
            assert_eq!(seen,cold);
            let mut batches=cold_batches(&p,&cold).unwrap();
            prioritize_batches(&p,&mut batches,640.,360.);
            let distance=|b:&RasterBatch|{
                let t=p.work[b.first].tile;
                (t.screen_x+128.*b.count as f64-640.).hypot(t.screen_y+128.-360.)
            };
            assert!(batches.work.windows(2).all(|w|distance(&w[0])<=distance(&w[1])));
            assert_eq!(batches.work.iter().map(|b|b.count).sum::<usize>(),cold.iter().map(|v|*v as usize).sum::<usize>());
        }
    }
    #[test]fn prefetch_local_ring_and_velocity_extension(){
        let view=Rect{left:0.,top:0.,right:512.,bottom:512.};
        let near=prefetch_extent(view,0.,0.).unwrap();
        assert_eq!([near.left,near.top,near.right,near.bottom],[-256.,-256.,768.,768.]);
        let fast=prefetch_extent(view,-6000.,0.).unwrap();
        assert_eq!([fast.left,fast.top,fast.right,fast.bottom],[-256.,-256.,1280.,768.]);
        let p=raster_plan(fast,0.,0.,&[fast]).unwrap();
        let mut cold=vec![1;p.work.len()];
        let ids=prefetch_candidates(&p,view,&cold,-6000.,0.,8);
        assert!(ids.iter().all(|&i|{let t=p.work[i].tile;t.key_x<0||t.key_x>=2||t.key_y<0||t.key_y>=2}));
        assert_eq!(p.work[ids[0]].tile.key_x,2);
        for i in ids{cold[i]=0;}
        let next=prefetch_candidates(&p,view,&cold,-6000.,0.,8);
        assert!(next.iter().all(|&i|cold[i]!=0));
        let stationary=prefetch_candidates(&p,view,&vec![1;p.work.len()],0.,0.,8);
        assert!(stationary.iter().all(|&i|p.work[i].tile.key_x<3));
        let diagonal=prefetch_extent(view,6000.,-6000.).unwrap();
        assert_eq!([diagonal.left,diagonal.bottom],[-768.,1280.]);
        assert_eq!(pan_velocity([1000.,0.],[0.,0.],0.2),[0.,0.]);
        assert!(pan_velocity([0.,0.],[-128.,0.],0.016)[0] < -2000.);
    }
    #[test]fn distant_rectangles_do_not_change_membership_or_hide_invalid_bounds(){
        let extent=Rect{left:0.,top:0.,right:512.,bottom:512.};
        let inside=Rect{left:10.,top:10.,right:300.,bottom:300.};
        let objects=[Rect{left:1e30,top:-1e30,right:2e30,bottom:1e30},inside,
            Rect{left:-1000.,top:-1000.,right:-4.,bottom:1000.}];
        let plan=raster_plan(extent,0.,0.,&objects).unwrap();
        assert_eq!(plan.work.len(),4);
        assert_eq!(plan.members,vec![1;4]);
        assert!(raster_plan(extent,0.,0.,&[Rect{left:f64::NAN,..inside}]).is_none());
    }
    #[test]fn complete_lattice_matches_containment(){
        for tx in (-300..=300).step_by(17){for ty in (-300..=300).step_by(23){
            let tiles=complete(tx,ty,640,480).unwrap();
            let keys:BTreeSet<_>=tiles.iter().map(|t|(t.key_x,t.key_y)).collect();
            assert_eq!(keys.len(),tiles.len());
            for y in -8..=8{for x in -8..=8{
                assert_eq!(keys.contains(&(x,y)),contained(x,y,tx,ty,640,480));
            }}
            for t in tiles{
                assert_eq!(t.screen_x,(t.key_x*128+tx) as f64);
                assert_eq!(t.screen_y,(t.key_y*128+ty) as f64);
            }
        }}
        assert!(complete(0,0,100,100).unwrap().is_empty());
    }
    fn k(x:i64)->CacheKey{CacheKey{scope:vec![],x,y:0}}
    #[test]fn shared_lru_budget_and_damage(){
        let mut c=Cache::new(12,128);
        for x in 0..3{c.put(k(x),10+x,4);}
        assert_eq!(c.get(&k(0)),Some(&10));
        c.put(k(3),13,4);
        assert!(!c.contains(&k(1)));
        c.put(k(0),20,8);
        assert_eq!(c.bytes(),12);assert_eq!(c.get(&k(0)),Some(&20));
        c.put(k(4),40,13);assert!(!c.contains(&k(4)));
        c.clear();assert_eq!(c.bytes(),0);
        let mut c=Cache::new(100,128);
        for x in -2..=2{c.put(k(x),x,4);}
        let other=CacheKey{scope:b"zoom".to_vec(),x:0,y:0};
        c.put(other.clone(),99,4);
        let r=|left,top,right,bottom|Rect{left,top,right,bottom};
        assert_eq!(c.invalidate(&[],&[r(-128.,10.,0.,30.),r(128.,10.,256.,30.)]),2);
        assert_eq!(c.invalidate(&[],&[r(0.,128.,128.,150.)]),0);
        assert_eq!(c.invalidate(&[],&[r(127.5,0.,128.5,20.)]),1);
        assert_eq!(c.invalidate(&[],&[r(0.,0.,-1.,1.)]),2);
        assert!(c.contains(&other));assert_eq!(c.bytes(),4);
    }
    #[test]fn invalid_or_excessive_work_falls_back(){
        let r=Rect{left:0.,top:0.,right:100000.,bottom:100000.};
        assert!(visible(r,0.,0.).is_none());
        assert!(visible(Rect::default(),f64::NAN,0.).is_none());
        assert!(visible(Rect::default(),0.,0.).unwrap().is_empty());
    }
}
