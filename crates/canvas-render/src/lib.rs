//! Platform-independent renderer computations. Native adapters own
//! presentation resources; this crate has no Qt or window-system dependency.
pub mod bounds;
pub mod cache;
pub mod camera;
pub mod composition;
pub mod coverage;
pub mod damage;
pub mod geometry;
pub mod plan;
pub mod ribbon;
pub mod sampling;
pub mod schedule;
pub mod textured;
pub mod tiles;
