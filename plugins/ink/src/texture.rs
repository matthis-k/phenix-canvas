//! Optional procedural grain implementation for this ink plugin.
//! No material IDs or renderer policy are required in canvas-core.
use canvas_core::{Color,PathCommand,Point,Primitive,Result,Stroke};
use serde::{Serialize,Deserialize};
use crate::Sample;

#[derive(Clone,Copy,Debug,PartialEq,Serialize,Deserialize)]
pub struct Texture{
    pub strength:f64,
    pub grain:f64,
    pub coverage:f64,
    pub base:f64,
    pub edge:f64,
    pub variation:f64,
    pub seed:u64,
    #[serde(default)] pub tilt_gain:f64,
    #[serde(default)] pub accumulation:f64,
}
impl Texture{
    pub fn validate(self)->Result<()>{
        if !(0.1..=20.).contains(&self.grain) || !(0. ..=4.).contains(&self.tilt_gain) ||
           [self.strength,self.coverage,self.base,self.edge,self.variation,self.accumulation].into_iter().any(|v|!(0. ..=1.).contains(&v)){
            return Err("invalid procedural texture".into());
        }
        Ok(())
    }
    /// Smooth pigment is independent of grain intensity. Zero means no base.
    pub fn base_factor(self)->f64{self.base}
}

const LEVELS:usize=16;
const MAX_STATIONS:usize=65536;
pub const COMMITTED_DABS:usize=200_000;
const MAX_LANES:usize=24;
const SIZES:usize=3;
/// Internal pigment record independent of the final drawing vocabulary.
#[derive(Clone,Copy,Debug)]
struct PigmentDab{position:Point,size:usize,alpha:f64}
fn accumulate(old:f64,new:f64,strength:f64)->f64{
    // Saturating optical coverage. Repeated passes deposit more pigment,
    // but a pause does not generate additional deposition events.
    old.max(new)+old.min(new)*(1.-old.max(new))*strength
}
fn emit_dab(buckets:&mut [[Vec<Point>;LEVELS];SIZES],dab:PigmentDab){
    let level=(dab.alpha*LEVELS as f64).round() as usize;
    if level==0{return;}
    let commands=&mut buckets[dab.size.clamp(1,SIZES)-1][level.min(LEVELS)-1];
    commands.push(dab.position);
}
fn unit(mut x:u64)->f64{
    // SplitMix64: reproducible random access, independent of input event batching.
    x=x.wrapping_add(0x9e3779b97f4a7c15);
    x=(x^(x>>30)).wrapping_mul(0xbf58476d1ce4e5b9);
    x=(x^(x>>27)).wrapping_mul(0x94d049bb133111eb);
    ((x^(x>>31))>>11) as f64 / (1u64<<53) as f64
}
fn lerp(a:Point,b:Point,t:f64)->Point{Point::new(a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t)}
fn distance(a:Point,b:Point)->f64{(a.x-b.x).hypot(a.y-b.y)}
fn cubic(a:Point,b:Point,c:Point,d:Point,t:f64)->Point{
    let ab=lerp(a,b,t);let bc=lerp(b,c,t);let cd=lerp(c,d,t);
    lerp(lerp(ab,bc,t),lerp(bc,cd,t),t)
}
/// Arc-length sampling of the same centerline used by the underlying ink.
/// Grain density is independent of collinear input event count. Batches of
/// equal-alpha dabs avoid a separate render primitive for every grain.
pub(crate) fn render(
    texture:Texture,samples:&[Sample],segments:impl Iterator<Item=PathCommand>,
    color:Color,width:f64,width_at:impl Fn(f64)->f64,alpha_at:impl Fn(f64)->f64,flow:f64,opacity:f64,
    budget:usize,mut cache:Option<&mut TextureCache>,out:&mut Vec<Primitive>
)->Result<()>{
    texture.validate()?;
    if texture.strength==0.||texture.coverage==0.{return Ok(());}
    let first=&samples[0];
    let mut polyline=vec![*first];
    for (i,command) in segments.enumerate(){
        let a=&samples[i];let b=&samples[i+1];
        match command{
            PathCommand::Cubic(c,d,e)=>{
                // Fixed bounded subdivision avoids input-dependent unbounded work.
                for j in 1..=8{
                    let t=j as f64/8.;
                    polyline.push(Sample{position:cubic(a.position,c,d,e,t),..a.interpolate(*b,t)});
                }
            }
            _=>polyline.push(*b)
        }
    }
    let total:f64=polyline.windows(2).map(|w|distance(w[0].position,w[1].position)).sum();
    if !total.is_finite(){return Err("invalid texture length".into());}
    // Use the same fixed spatial grain and schedule in preview and commit.
    // For pathological lengths, exhaust a deterministic distance band,
    // then coarsen *only the new tail*, never resample deposited pigment.
    let base=texture.grain.min(width).max(0.05).max(width/MAX_LANES as f64);
    let max_width=width*(1.+texture.tilt_gain);
    let mut remaining=budget.max(MAX_LANES*8);
    let mut grain=base;
    let mut start=0.;
    let mut index=0;
    let mut start_sample=polyline[0];
    let mut consumed=0.;
    let mut band=0u64;
    loop{
        let lanes=(max_width/grain).ceil().clamp(1.,(MAX_LANES*4) as f64) as usize;
        // Spend most of the budget at the normal grain. Later bands
        // exponentially widen the step, requiring fewer candidate dabs.
        let allowance=if band==0{remaining*3/4}else{remaining/2};
        let stations=(allowance/lanes).clamp(2,MAX_STATIONS);
        let distance=(stations-1) as f64*grain*0.75;
        let end=(start+distance).min(total);
        let mut chunk=vec![start_sample];
        while index+1<polyline.len(){
            let a=polyline[index];let b=polyline[index+1];let len=distance_between(a.position,b.position);
            if len<=1e-12{index+=1;continue;}
            if consumed+len<=end{
                chunk.push(b);consumed+=len;index+=1;
            }else{
                let t=((end-consumed)/len).clamp(0.,1.);
                let cut=a.interpolate(b,t);
                if chunk.last().is_none_or(|s|s.position!=cut.position){chunk.push(cut);}
                break;
            }
        }
        let mut local=texture;
        // The first band uses the original seed. Other bands use a fixed
        // seed derived from their index, not from the eventual stroke length.
        if band>0{local.seed^=band.wrapping_mul(0x9e3779b97f4a7c15);}
        let retained=cache.as_deref_mut().map(|c|c.band(band as usize));
        render_band(local,&chunk,color,grain,max_width,&width_at,&alpha_at,flow,opacity,retained,out)?;
        if end>=total||index+1>=polyline.len(){break;}
        start_sample=*chunk.last().unwrap();start=end;remaining=remaining.saturating_sub(stations*lanes);
        if remaining<MAX_LANES*4{
            // Astronomically long paths have a finite fallback; still
            // preserve all already rendered bands and cover the remaining tail.
            let mut tail=vec![start_sample];tail.extend_from_slice(&polyline[index+1..]);
            let grain=grain.max((total-start)/(0.75*32.));
            render_band(local,&tail,color,grain,max_width,&width_at,&alpha_at,flow,opacity,None,out)?;
            break;
        }
        grain*=4.;band+=1;
    }
    if let Some(cache)=cache{cache.bands.truncate(band as usize+1);}
    Ok(())
}
fn distance_between(a:Point,b:Point)->f64{distance(a,b)}
/// Per-edge checkpoints retain exactly the same station schedule as full
/// rendering. A changed tail rolls back contributions in reverse order,
/// including pigment deposited onto earlier parts of the stroke.
#[derive(Clone,Copy)]
struct Checkpoint{station:usize,traveled:f64,next:f64,journal:usize}
enum Change{Pigment((i64,i64),Option<PigmentDab>),Bucket(usize,usize)}
#[derive(Default)]
pub(crate) struct TextureCache{bands:Vec<BandCache>}
impl TextureCache{
    fn band(&mut self,index:usize)->&mut BandCache{
        if self.bands.len()<=index{self.bands.resize_with(index+1,BandCache::default);}&mut self.bands[index]
    }
}
struct BandCache{
    polyline:Vec<Sample>,
    checkpoints:Vec<Checkpoint>,
    journal:Vec<Change>,
    station:usize,traveled:f64,next:f64,
    buckets:[[Vec<Point>;LEVELS];SIZES],
    pigment:std::collections::BTreeMap<(i64,i64),PigmentDab>,
    dot:bool,
}
impl Default for BandCache{
    fn default()->Self{Self{polyline:vec![],checkpoints:vec![],journal:vec![],station:0,traveled:0.,next:0.,buckets:std::array::from_fn(|_|std::array::from_fn(|_|vec![])),pigment:Default::default(),dot:false}}
}
impl BandCache{
    fn deposit(&mut self,texture:Texture,grain:f64,sample:Sample,dx:f64,dy:f64,width_at:&impl Fn(f64)->f64,alpha_at:&impl Fn(f64)->f64,flow:f64,journal:bool){
        let p=sample.position;let pressure=sample.pressure;
        let inclination=sample.tilt.map_or(0.,|t|t.inclination.sin());
        let side=1.+texture.tilt_gain*inclination.powi(2);
        // Project an elliptical tip contact onto the cross-stroke direction.
        // When direction is unavailable use an isotropic wider footprint.
        let projection=sample.tilt.and_then(|t|t.azimuth).map_or(1.,|a|{
            let cross=(-dy*a.sin()-dx*a.cos()).abs();
            (1.+(side*side-1.)*cross*cross).sqrt()
        });
        let w=width_at(pressure)*if sample.tilt.and_then(|t|t.azimuth).is_some(){projection}else{side};
        let dab=grain.min(w).max(0.001);
        let radius=((w-dab)/2.).max(0.);
        let lanes=((w/grain).ceil() as usize).clamp(1,MAX_LANES*4);
        let probability=texture.coverage*(0.18+0.82*pressure.sqrt())*flow.sqrt();
        let pressure_alpha=alpha_at(pressure)*texture.strength*flow.sqrt()/side.sqrt();
        for lane in 0..lanes{
            let seed=texture.seed ^ (self.station as u64).wrapping_mul(0xd6e8feb86659fd93) ^ (lane as u64).wrapping_mul(0xa0761d6478bd642f);
            let transverse=2.*((lane as f64+unit(seed))/lanes as f64)-1.;
            // Pressure recruits more paper contact sites; no time input.
            let offset=transverse*radius;
            let jitter=(unit(seed^0x8ebc6af09c88c6e3)-0.5)*grain*0.35;
            let q=Point::new(p.x-dy*offset+dx*jitter,p.y+dx*offset+dy*jitter);
            // Paper tooth is fixed in document coordinates, independent of
            // stroke direction, speed and event rate.
            let cell_x=(q.x/grain).floor() as i64 as u64;
            let cell_y=(q.y/grain).floor() as i64 as u64;
            let tooth=unit(cell_x.wrapping_mul(0x9e3779b97f4a7c15)^cell_y.wrapping_mul(0xd6e8feb86659fd93));
            let contact=probability*(0.60+0.40*tooth);
            if unit(seed^0xe7037ed1a0b428db)>contact{continue;}
            let edge_factor=1.-texture.edge*transverse.abs();
            let noise=1.-texture.variation*(1.-tooth);
            let alpha=(pressure_alpha*edge_factor*noise).clamp(0.,1.);
            let level=(alpha*LEVELS as f64).round() as usize;
            if level==0&&texture.accumulation==0.{continue;}
            let size=((dab/grain* (0.55+0.45*unit(seed^0x589965cc75374cc3)))*SIZES as f64).ceil() as usize;
            let size=size.clamp(1,SIZES);
            if texture.accumulation>0.{
                let spacing=grain*0.55;
                let site=((q.x/spacing).floor() as i64,(q.y/spacing).floor() as i64);
                let site_seed=(site.0 as u64).wrapping_mul(0x9e3779b97f4a7c15)^(site.1 as u64).wrapping_mul(0xd6e8feb86659fd93);
                let center=Point::new((site.0 as f64+0.2+0.6*unit(site_seed))*spacing,(site.1 as f64+0.2+0.6*unit(site_seed^0x8ebc6af09c88c6e3))*spacing);
                if journal{self.journal.push(Change::Pigment(site,self.pigment.get(&site).copied()));}
                let entry=self.pigment.entry(site).or_insert(PigmentDab{position:center,size,alpha:0.});
                entry.size=entry.size.max(size);
                entry.alpha=accumulate(entry.alpha,alpha,texture.accumulation);
            }else{
                if level>0{
                    let level=level.min(LEVELS)-1;
                    if journal{self.journal.push(Change::Bucket(size-1,level));}
                    emit_dab(&mut self.buckets,PigmentDab{position:q,size,alpha});
                }
            }
        }
        self.station+=1;
    }
    /// A tap deposits a finite two-dimensional contact, not one transverse
    /// row. Integrate bounded parallel chords of the circular/tilted tip.
    /// Dwell time deliberately has no effect on dry pigment.
    fn deposit_dot(&mut self,texture:Texture,grain:f64,sample:Sample,width_at:&impl Fn(f64)->f64,alpha_at:&impl Fn(f64)->f64,flow:f64){
        let radius=width_at(sample.pressure)/2.;
        let rows=(radius*2./(grain*0.75)).ceil().clamp(1.,96.) as usize;
        let angle=sample.tilt.and_then(|t|t.azimuth).unwrap_or(0.);
        let (dy,dx)=angle.sin_cos();
        for i in 0..rows{
            let u=2.*(i as f64+0.5)/rows as f64-1.;
            let offset=u*radius;
            let factor=(1.-u*u).max(0.).sqrt();
            let s=Sample{position:Point::new(sample.position.x+dx*offset,sample.position.y+dy*offset),..sample};
            self.deposit(texture,grain,s,dx,dy,&|p|width_at(p)*factor,alpha_at,flow,false);
        }
    }
    fn rollback(&mut self,edges:usize){
        if let Some(c)=self.checkpoints.get(edges).copied(){
            while self.journal.len()>c.journal{
                match self.journal.pop().unwrap(){
                    Change::Pigment(site,old)=>{if let Some(old)=old{self.pigment.insert(site,old);}else{self.pigment.remove(&site);}}
                    Change::Bucket(size,level)=>{let b=&mut self.buckets[size][level];b.pop();}
                }
            }
            self.station=c.station;self.traveled=c.traveled;self.next=c.next;
            self.checkpoints.truncate(edges);
        }
    }
    fn update(&mut self,texture:Texture,polyline:&[Sample],grain:f64,width_at:&impl Fn(f64)->f64,alpha_at:&impl Fn(f64)->f64,flow:f64,journal:bool){
        let total:f64=polyline.windows(2).map(|w|distance(w[0].position,w[1].position)).sum();
        if total==0.{
            if !self.dot||self.polyline.first()!=polyline.first(){
                *self=Self::default();self.deposit_dot(texture,grain,polyline[0],width_at,alpha_at,flow);self.dot=true;
            }
            self.polyline.clear();self.polyline.extend_from_slice(polyline);return;
        }
        if self.dot{*self=Self::default();}
        let shared=self.polyline.iter().zip(polyline).take_while(|(a,b)|a==b).count();
        let edges=shared.saturating_sub(1);
        self.rollback(edges);
        for pair in polyline[edges..].windows(2){
            self.checkpoints.push(Checkpoint{station:self.station,traveled:self.traveled,next:self.next,journal:self.journal.len()});
            let a=pair[0];let b=pair[1];let len=distance(a.position,b.position);
            if len<=0.{continue;}
            let dx=(b.position.x-a.position.x)/len;let dy=(b.position.y-a.position.y)/len;
            while self.next<=self.traveled+len&&self.next<=total{
                let t=((self.next-self.traveled)/len).clamp(0.,1.);
                self.deposit(texture,grain,a.interpolate(b,t),dx,dy,width_at,alpha_at,flow,journal);
                self.next+=grain*0.75;
            }
            self.traveled+=len;
        }
        self.polyline.truncate(shared);self.polyline.extend_from_slice(&polyline[shared..]);
    }
    fn emit(&mut self,color:Color,grain:f64,contact_width:f64,opacity:f64,retain:bool,out:&mut Vec<Primitive>){
        let mut buckets=if retain{self.buckets.clone()}else{std::mem::take(&mut self.buckets)};
        for &dab in self.pigment.values(){emit_dab(&mut buckets,dab);}
        for (size,levels) in buckets.into_iter().enumerate(){
            for (i,commands) in levels.into_iter().enumerate(){
                if !commands.is_empty(){
                    out.push(Primitive::Points{positions:commands,stroke:Stroke{color,width:grain.min(contact_width)*(size+1) as f64/SIZES as f64,opacity:opacity*(i+1) as f64/LEVELS as f64}});
                }
            }
        }
    }
}
fn render_band(
    texture:Texture,polyline:&[Sample],color:Color,grain:f64,contact_width:f64,
    width_at:&impl Fn(f64)->f64,alpha_at:&impl Fn(f64)->f64,flow:f64,opacity:f64,cache:Option<&mut BandCache>,out:&mut Vec<Primitive>
)->Result<()>{
    let mut fresh=BandCache::default();
    let journal=cache.is_some();
    let state=cache.unwrap_or(&mut fresh);
    state.update(texture,polyline,grain,width_at,alpha_at,flow,journal);
    state.emit(color,grain,contact_width,opacity,journal,out);
    Ok(())
}

#[cfg(test)]
mod tests{
    use super::*;
    #[test] fn optical_coverage_saturates(){
        assert_eq!(accumulate(0.,0.2,1.),0.2);
        assert!((accumulate(0.2,0.2,1.)-0.36).abs()<1e-12);
        assert!(accumulate(0.99,0.5,1.)<=1.);
    }
}
