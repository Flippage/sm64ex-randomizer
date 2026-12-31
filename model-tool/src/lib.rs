//! Turns a painted 3D model into a character for SM64 Randomizer PC.
pub mod apart;
pub mod bones;
mod dae;
mod fill;
pub mod model;
pub mod pack;
pub mod paint;
pub mod parts;
pub mod skeleton;
pub mod view;
pub mod work;

/// The paint of a triangle that doesn't belong to a part yet.
pub const UNPAINTED: u8 = 255;
/// The paint of a triangle that's left out of the character.
pub const REMOVED: u8 = 254;
