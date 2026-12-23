//! Axis-aligned areas shared by every renderer computation.
#[derive(Clone, Copy, Debug, Default, PartialEq)]
#[repr(C)]
pub struct Rect {
    pub left: f64, pub top: f64, pub right: f64, pub bottom: f64,
}
impl Rect {
    pub fn valid(self) -> bool {
        [self.left,self.top,self.right,self.bottom].iter().all(|v| v.is_finite())
            && self.left <= self.right && self.top <= self.bottom
    }
    pub fn union(self, other: Self) -> Self {
        Self { left:self.left.min(other.left), top:self.top.min(other.top),
            right:self.right.max(other.right), bottom:self.bottom.max(other.bottom) }
    }
    pub fn contains(self, other: Self) -> bool {
        self.left<=other.left && self.top<=other.top && self.right>=other.right && self.bottom>=other.bottom
    }
    pub fn intersects(self, other: Self) -> bool {
        self.left<=other.right && self.right>=other.left && self.top<=other.bottom && self.bottom>=other.top
    }
    pub fn grow(self, by: f64) -> Self {
        Self { left:self.left-by, top:self.top-by, right:self.right+by, bottom:self.bottom+by }
    }
    pub fn scale(self, by: f64) -> Self {
        Self { left:self.left*by, top:self.top*by, right:self.right*by, bottom:self.bottom*by }
    }
    pub fn center(self) -> (f64, f64) { ((self.left+self.right)/2., (self.top+self.bottom)/2.) }
}
