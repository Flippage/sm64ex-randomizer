//! The fifteen pieces Mario is made of. Left is the character's own left.
pub struct Part {
    pub name: &'static str,
    pub parent: Option<usize>,
    /// The same piece on the other side.
    pub mirror: usize,
    pub color: [u8; 3],
}

const fn part(name: &'static str, parent: Option<usize>, mirror: usize, color: [u8; 3]) -> Part {
    Part { name, parent, mirror, color }
}

pub const HIPS: usize = 0;
pub const CHEST: usize = 1;
pub const HEAD: usize = 2;
pub const COUNT: usize = 15;

pub const PARTS: [Part; COUNT] = [
    part("Hips", None, 0, [240, 200, 60]),
    part("Chest", Some(0), 1, [235, 90, 70]),
    part("Head", Some(1), 2, [250, 160, 200]),
    part("Left upper arm", Some(1), 6, [30, 110, 220]),
    part("Left forearm", Some(3), 7, [80, 170, 250]),
    part("Left hand", Some(4), 8, [170, 220, 255]),
    part("Right upper arm", Some(1), 3, [20, 130, 60]),
    part("Right forearm", Some(6), 4, [80, 190, 90]),
    part("Right hand", Some(7), 5, [180, 240, 160]),
    part("Left thigh", Some(0), 12, [110, 60, 200]),
    part("Left shin", Some(9), 13, [160, 110, 240]),
    part("Left foot", Some(10), 14, [215, 190, 255]),
    part("Right thigh", Some(0), 9, [190, 90, 20]),
    part("Right shin", Some(12), 10, [240, 140, 50]),
    part("Right foot", Some(13), 11, [255, 205, 150]),
];

pub fn is_foot(part: usize) -> bool { part == 11 || part == 14 }
pub fn is_hand(part: usize) -> bool { part == 5 || part == 8 }
/// Pieces that hang from another limb piece, such as a forearm or a foot.
pub fn hangs_from_limb(part: usize) -> bool { PARTS[part].parent.is_some_and(|p| p > HEAD) }
