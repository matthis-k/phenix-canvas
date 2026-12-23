//! What stays painted while the camera moves.
//!
//! Committed content is painted for one frozen camera and the host moves the
//! finished pixels. This module decides how long those pixels stay useful,
//! how far beyond the screen to prepare, and what an edit repaints. The host
//! owns every pixel.
use crate::{damage::Rect,plan::Affine,tiles::{GUTTER,MAX_TILES,SIDE}};
use std::collections::HashSet;

/// Whole pixels move a tile; the rest is part of its identity. Rounding far
/// below a visible difference keeps whole-pixel pans from changing the rest.
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct Phase{pub grid:f64,pub phase:f64}
impl Phase{
    pub fn of(pixels:f64)->Self{
        const UNIT:f64=1_048_576.;
        let rounded=(pixels*UNIT).round()/UNIT;
        let grid=rounded.floor();
        Self{grid,phase:rounded-grid}
    }
}
#[repr(C)]
#[derive(Clone,Copy,Debug,PartialEq)]
pub struct Screen{pub width:f64,pub height:f64,pub pixel_ratio:f64}
impl Screen{
    fn area(self)->Rect{Rect{left:0.,top:0.,right:self.width,bottom:self.height}}
}
#[repr(C)]
#[derive(Clone,Copy,Debug)]
pub struct Request{
    pub view:Affine,pub screen:Screen,
    /// The camera moves and nothing is being drawn.
    pub moving:bool,
    /// Something other than the camera changed, or content is still missing.
    pub changed:bool,
    /// Prepare content beyond the edges of the screen.
    pub ahead:bool,
}
/// One frame. Areas are in the frozen camera's space: `shown` in logical
/// units, `prepare` in physical pixels aligned to the tile lattice.
#[repr(C)]
#[derive(Clone,Copy,Debug)]
pub struct Frame{
    pub frozen:Affine,pub drift:Affine,
    pub shown:Rect,pub prepare:Rect,
    /// Where to prepare first: the middle, shifted towards the travel.
    pub ahead_x:f64,pub ahead_y:f64,
    /// Everything needed is already painted; only move it.
    pub reuse:bool,
}
#[derive(Default)]
pub struct Camera{
    frozen:Option<Affine>,screen:Option<Screen>,
    ready:Option<Rect>,seen:Option<Rect>,preparing:Option<Rect>,
}
impl Camera{
    pub fn frame(&mut self,request:&Request)->Frame{
        let Request{view,screen,moving,..}=*request;
        let kept=self.frozen.filter(|f|moving&&usable(*f,view,screen));
        let frozen=kept.unwrap_or(view);
        self.frozen=Some(frozen);
        let drift=if frozen==view{Affine::IDENTITY}
            else{frozen.inverse().map_or(Affine::IDENTITY,|f|f.then(view))};
        let shown=if drift==Affine::IDENTITY{screen.area()}
            else{drift.inverse().map_or(screen.area(),|d|d.bounds(screen.area()))};
        let reserve=f64::from(SIDE)/screen.pixel_ratio/2.;
        let reuse=kept.is_some()&&!request.changed&&self.screen==Some(screen)
            &&self.ready.is_some_and(|r|r.contains(shown.grow(reserve)));
        let (ahead_x,ahead_y)=self.ahead(shown);
        let prepare=prepare(frozen,shown,screen.pixel_ratio,request.ahead);
        self.screen=Some(screen);self.seen=Some(shown);
        self.preparing=Some(prepare.scale(1./screen.pixel_ratio));
        Frame{frozen,drift,shown,prepare,ahead_x,ahead_y,reuse}
    }
    /// The requested area is painted. Content that follows the exact camera
    /// needs a full pass per frame, so nothing is `reusable` then.
    pub fn painted(&mut self,reusable:bool){self.ready=self.preparing.filter(|_|reusable);}
    fn ahead(&self,shown:Rect)->(f64,f64){
        let (x,y)=shown.center();
        let Some((px,py))=self.seen.map(Rect::center)else{return (x,y);};
        let (dx,dy)=(x-px,y-py);let travelled=dx.hypot(dy);
        // A jump says nothing about where the camera goes next.
        if travelled<=0.5||travelled>=shown.right-shown.left{return (x,y);}
        (x+dx/travelled*(shown.right-shown.left)/2.,y+dy/travelled*(shown.bottom-shown.top)/2.)
    }
}
/// Frozen pixels stay useful until they look soft or cover too much.
fn usable(frozen:Affine,view:Affine,screen:Screen)->bool{
    let zoom=view.scale()/frozen.scale();
    let Some(back)=view.inverse().filter(|_|frozen.inverse().is_some()&&(0.6..=1.6).contains(&zoom))else{return false;};
    let covered=back.then(frozen).bounds(screen.area());
    let tiles=|length:f64|length*screen.pixel_ratio/f64::from(SIDE)+2.;
    tiles(covered.right-covered.left)*tiles(covered.bottom-covered.top)<=0.8*MAX_TILES as f64
}
/// One tile beyond every edge. Aligned to the tiles, so that small movements
/// ask for the same content.
fn prepare(frozen:Affine,shown:Rect,ratio:f64,ahead:bool)->Rect{
    let pixels=shown.scale(ratio);
    let pixels=Rect{left:pixels.left.floor(),top:pixels.top.floor(),right:pixels.right.ceil(),bottom:pixels.bottom.ceil()};
    if !ahead{return pixels;}
    let side=f64::from(SIDE);
    let (gx,gy)=(Phase::of(frozen.tx*ratio).grid,Phase::of(frozen.ty*ratio).grid);
    let low=|v:f64,grid:f64|(((v-grid)/side).floor()-1.)*side+grid;
    let high=|v:f64,grid:f64|(((v-grid)/side).ceil()+1.)*side+grid;
    let wide=Rect{left:low(pixels.left,gx),top:low(pixels.top,gy),right:high(pixels.right,gx),bottom:high(pixels.bottom,gy)};
    let area=(wide.right-wide.left)*(wide.bottom-wide.top);
    if area<=0.9*MAX_TILES as f64*side*side{wide}else{pixels}
}

/// Content of a tile: its bounds on the lattice and what exactly it shows.
#[repr(C)]
#[derive(Clone,Copy,Debug)]
pub struct Member{pub bounds:Rect,pub identity:u64}
/// Pixels of a tile's image, including its gutter.
#[repr(C)]
#[derive(Clone,Copy,Debug,Default,PartialEq,Eq)]
pub struct Patch{pub x:i32,pub y:i32,pub width:i32,pub height:i32}
/// The part of a tile to repaint so that it shows `after` instead of
/// `before`. `None` when painting the whole tile is safer or as cheap.
pub fn patch(before:&[Member],after:&[Member],key_x:i64,key_y:i64)->Option<Patch>{
    let ids=|members:&[Member]|members.iter().map(|m|m.identity).collect::<HashSet<_>>();
    let (old,new)=(ids(before),ids(after));
    // Content on both sides must keep its paint order.
    let common=|members:&[Member],other:&HashSet<u64>|
        members.iter().map(|m|m.identity).filter(|id|other.contains(id)).collect::<Vec<_>>();
    if common(before,&new)!=common(after,&old){return None;}
    let changed=before.iter().filter(|m|!new.contains(&m.identity))
        .chain(after.iter().filter(|m|!old.contains(&m.identity)));
    let mut area:Option<Rect>=None;
    for member in changed{
        if !member.bounds.valid(){return None;}
        area=Some(area.map_or(member.bounds,|a|a.union(member.bounds)));
    }
    let Some(area)=area else{return Some(Patch::default());};
    let size=SIDE+2*GUTTER;
    let origin=|key:i64|key as f64*f64::from(SIDE)-f64::from(GUTTER);
    let clip=|v:f64|v.clamp(0.,f64::from(size)) as i32;
    let (x,y)=(clip((area.left-origin(key_x)).floor()),clip((area.top-origin(key_y)).floor()));
    let (width,height)=(clip((area.right-origin(key_x)).ceil())-x,clip((area.bottom-origin(key_y)).ceil())-y);
    if width<=0||height<=0{return Some(Patch::default());}
    (width*height*5<=size*size*3).then_some(Patch{x,y,width,height})
}
/// Number the groups of rectangles that touch, directly or through others, in
/// order of first appearance. Unknown bounds could touch anything.
pub fn touching(bounds:&[Rect])->Vec<usize>{
    let count=bounds.len();
    if bounds.iter().any(|b|!b.valid()){return vec![0;count];}
    let mut parent:Vec<usize>=(0..count).collect();
    fn root(parent:&mut [usize],mut i:usize)->usize{
        while parent[i]!=i{parent[i]=parent[parent[i]];i=parent[i];}
        i
    }
    let mut order=parent.clone();
    order.sort_by(|&a,&b|bounds[a].left.total_cmp(&bounds[b].left));
    let mut active:Vec<usize>=vec![];
    for i in order{
        let b=bounds[i];
        active.retain(|&j|bounds[j].right>=b.left);
        for &j in &active{
            if bounds[j].bottom<b.top||b.bottom<bounds[j].top{continue;}
            let (x,y)=(root(&mut parent,i),root(&mut parent,j));
            parent[x.max(y)]=x.min(y);
        }
        active.push(i);
    }
    let mut number=vec![usize::MAX;count];let mut groups=0;
    (0..count).map(|i|{
        let r=root(&mut parent,i);
        if number[r]==usize::MAX{number[r]=groups;groups+=1;}
        number[r]
    }).collect()
}
#[cfg(test)]
mod tests{
    use super::*;
    const SCREEN:Screen=Screen{width:800.,height:600.,pixel_ratio:2.};
    fn view(scale:f64,tx:f64,ty:f64)->Affine{Affine{xx:scale,xy:0.,yx:0.,yy:scale,tx,ty}}
    fn ask(view:Affine,moving:bool)->Request{Request{view,screen:SCREEN,moving,changed:false,ahead:true}}
    fn rect(left:f64,top:f64,right:f64,bottom:f64)->Rect{Rect{left,top,right,bottom}}
    fn painted(start:Affine)->Camera{
        let mut camera=Camera::default();
        assert!(!camera.frame(&ask(start,false)).reuse);camera.painted(true);camera
    }
    #[test]fn small_movements_only_move_finished_pixels(){
        let mut camera=painted(view(1.,0.,0.));
        let frame=camera.frame(&ask(view(1.,-40.,25.),true));
        assert!(frame.reuse);
        assert_eq!(frame.frozen,view(1.,0.,0.));
        assert_eq!((frame.drift.tx,frame.drift.ty),(-40.,25.));
        assert_eq!((frame.shown.left,frame.shown.top),(40.,-25.));
        // The next row of tiles is due before the edge of the painted area.
        assert!(!camera.frame(&ask(view(1.,-200.,0.),true)).reuse);
    }
    #[test]fn changes_and_settling_repaint(){
        let mut camera=painted(view(1.,0.,0.));
        let mut edited=ask(view(1.,-10.,0.),true);edited.changed=true;
        assert!(!camera.frame(&edited).reuse);
        let settled=camera.frame(&ask(view(1.,-10.,0.),false));
        assert!(!settled.reuse);assert_eq!(settled.drift,Affine::IDENTITY);
        camera.painted(false);
        assert!(!camera.frame(&ask(view(1.,-11.,0.),true)).reuse);
        camera.painted(true);
        let mut resized=ask(view(1.,-12.,0.),true);resized.screen.width=700.;
        assert!(!camera.frame(&resized).reuse);
    }
    #[test]fn a_zoom_repaints_before_it_looks_soft(){
        for (zoom,kept) in [(1.,true),(1.5,true),(1.7,false),(0.65,true),(0.5,false)]{
            let mut camera=painted(view(1.,0.,0.));
            let frame=camera.frame(&ask(view(zoom,0.,0.),true));
            assert_eq!(frame.frozen==view(1.,0.,0.),kept,"zoom {zoom}");
        }
        // A quarter turn keeps the scale, so the pixels stay useful.
        let mut camera=painted(view(2.,0.,0.));
        let turned=camera.frame(&ask(Affine{xx:0.,xy:2.,yx:-2.,yy:0.,tx:700.,ty:0.},true));
        assert_eq!(turned.frozen,view(2.,0.,0.));
        assert_eq!(turned.shown,rect(0.,-100.,600.,700.));
        let mut camera=painted(view(1.,0.,0.));
        assert_eq!(camera.frame(&ask(view(f64::NAN,0.,0.),true)).drift,Affine::IDENTITY);
    }
    #[test]fn the_prepared_area_covers_the_screen_and_stays_on_the_lattice(){
        for (tx,ty) in [(0.,0.),(-31.25,77.5),(1234.,-999.)]{
            let frame=painted(view(1.,tx,ty)).frame(&ask(view(1.,tx,ty),false));
            let (gx,gy)=(Phase::of(tx*2.).grid,Phase::of(ty*2.).grid);
            let p=frame.prepare;
            assert!(p.left<=-256.&&p.top<=-256.&&p.right>=1600.+256.&&p.bottom>=1200.+256.);
            for (v,grid) in [(p.left,gx),(p.right,gx),(p.top,gy),(p.bottom,gy)]{assert_eq!((v-grid)%256.,0.);}
        }
        let mut plain=ask(view(1.,3.,4.),false);plain.ahead=false;
        assert_eq!(Camera::default().frame(&plain).prepare.right,1600.);
    }
    #[test]fn preparation_starts_in_the_direction_of_travel(){
        let mut camera=painted(view(1.,0.,0.));
        let right=camera.frame(&ask(view(1.,-20.,0.),true));
        assert_eq!((right.ahead_x,right.ahead_y),(20.+400.+400.,300.));
        let jump=camera.frame(&ask(view(1.,-5000.,0.),true));
        assert_eq!((jump.ahead_x,jump.ahead_y),(5400.,300.));
    }
    fn member(identity:u64,x:f64,y:f64)->Member{Member{bounds:rect(x,y,x+20.,y+10.),identity}}
    #[test]fn an_edit_repaints_only_what_differs(){
        let all=[member(1,10.,10.),member(2,100.,40.),member(3,30.,200.)];
        assert_eq!(patch(&all,&all,0,0),Some(Patch::default()));
        let erased=[all[0],all[2]];
        let spot=Some(Patch{x:104,y:44,width:20,height:10});
        assert_eq!(patch(&all,&erased,0,0),spot);
        assert_eq!(patch(&erased,&all,0,0),spot);
        // The same edit seen from the tile to the right is outside of it.
        assert_eq!(patch(&all,&erased,1,0),Some(Patch::default()));
        // A split stroke replaces one member by two.
        let split=[all[0],member(4,100.,40.),member(5,112.,40.),all[2]];
        assert_eq!(patch(&all,&split,0,0),Some(Patch{x:104,y:44,width:32,height:10}));
    }
    #[test]fn restacked_large_or_unknown_edits_repaint_the_tile(){
        let (a,b)=(member(1,10.,10.),member(2,100.,40.));
        assert_eq!(patch(&[a,b],&[b,a],0,0),None);
        assert_eq!(patch(&[a],&[a,Member{bounds:rect(0.,0.,256.,256.),identity:9}],0,0),None);
        assert_eq!(patch(&[a],&[a,Member{bounds:rect(f64::NAN,0.,1.,1.),identity:9}],0,0),None);
    }
    #[test]fn touching_rectangles_share_a_group(){
        let bounds=[rect(0.,0.,10.,10.),rect(50.,0.,60.,10.),rect(9.,9.,20.,20.),rect(20.,15.,30.,16.),rect(50.,11.,60.,20.)];
        assert_eq!(touching(&bounds),[0,1,0,0,2]);
        assert_eq!(touching(&[bounds[0],rect(f64::NAN,0.,1.,1.),bounds[1]]),[0,0,0]);
        assert!(touching(&[]).is_empty());
        // Exhaustive comparison on scattered rectangles.
        let many:Vec<_>=(0..120).map(|i|{let (x,y)=((i*83%400) as f64,(i*47%300) as f64);rect(x,y,x+18.,y+14.)}).collect();
        let mut expected:Vec<usize>=(0..many.len()).collect();
        for _ in 0..many.len(){for i in 0..many.len(){for j in 0..many.len(){
            let (a,b)=(many[i],many[j]);
            if a.left<=b.right&&b.left<=a.right&&a.top<=b.bottom&&b.top<=a.bottom{expected[i]=expected[i].min(expected[j]);}
        }}}
        let found=touching(&many);
        for i in 0..many.len(){for j in 0..many.len(){assert_eq!(found[i]==found[j],expected[i]==expected[j]);}}
    }
}
