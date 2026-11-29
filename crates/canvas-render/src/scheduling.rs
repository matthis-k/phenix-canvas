//! Deadline-aware optional resource refinement. Mandatory presentation
//! cannot be deferred unless a correct complete fallback is available.
#[derive(Clone,Copy,Debug)]
pub struct FrameBudget{
    pub elapsed_us:u64,
    pub estimated_us:u64,
    pub completed:usize,
    pub live_input:bool,
    pub navigating:bool,
}
impl FrameBudget{
    pub const REFINEMENT_US:u64=4_000;
    pub const PREFETCH_US:u64=2_000;
    /// Speculation never gets the guaranteed first-unit exception.
    pub fn allows_prefetch(self)->bool{
        !self.live_input&&!self.navigating&&
            self.elapsed_us.saturating_add(self.estimated_us)<=Self::PREFETCH_US
    }
    /// Admission is cooperative at bounded work-unit boundaries, not a
    /// hard deadline for arbitrary backend calls. During input, spend no
    /// time on speculative cache work. At idle allow one bounded unit to
    /// guarantee forward progress even if the estimate is pessimistic.
    pub fn allows_refinement(self)->bool{
        if self.live_input||self.navigating{return false;}
        self.completed==0||self.elapsed_us.saturating_add(self.estimated_us)<=Self::REFINEMENT_US
    }
}
/// Smooth measured unit costs, giving more weight to an upward change.
pub fn estimate(previous:u64,measured:u64)->u64{
    let weight=if measured>previous{2}else{7};
    (previous.saturating_mul(weight).saturating_add(measured)).checked_div(weight+1).unwrap_or(measured).max(1)
}
#[cfg(test)]
mod tests{
    use super::*;
    #[test]fn optional_work_yields_to_interaction_and_deadline(){
        let mut b=FrameBudget{elapsed_us:0,estimated_us:1000,completed:0,live_input:false,navigating:false};
        assert!(b.allows_refinement());
        b.live_input=true;assert!(!b.allows_refinement());b.live_input=false;
        b.navigating=true;assert!(!b.allows_refinement());b.navigating=false;
        b.elapsed_us=3500;b.completed=1;assert!(!b.allows_refinement());
        b.completed=0;assert!(b.allows_refinement());assert!(!b.allows_prefetch());
        b.completed=1;b.elapsed_us=2000;assert!(b.allows_refinement());
        assert!(estimate(1000,9000)-1000>9000-estimate(9000,1000));
        assert_eq!(estimate(1000,1000),1000);
    }
}
