//! Where a character's joints are, and which way each bone points, matching the way Mario's animations turn them.
use crate::parts::{self, COUNT, HEAD, PARTS};
use glam::{Affine3A, Mat3, Quat, Vec3};

pub struct Skeleton { pub joints: [Vec3; COUNT] }

impl Skeleton {
    pub fn new(joints: [Vec3; COUNT]) -> Self { Self { joints } }

    /// Each bone's own directions, and its joint. The animations turn bones around these.
    pub fn frames(&self) -> [(Mat3, Vec3); COUNT] {
        std::array::from_fn(|p| (self.directions(p), self.joints[p]))
    }

    fn directions(&self, p: usize) -> Mat3 {
        if p <= HEAD { return Mat3::from_cols(Vec3::Y, Vec3::Z, Vec3::X); }
        if parts::is_foot(p) {
            // Mario's ankle points a little down when his foot is flat
            let x = Vec3::new(0., -0.35, 0.94).normalize();
            return Mat3::from_cols(x, Vec3::X.cross(x), Vec3::X);
        }
        let from = if parts::is_hand(p) { p - 1 } else { p };
        let usual = if p < 6 { Vec3::X } else if p < 9 { -Vec3::X } else { -Vec3::Y };
        let x = (self.joints[from + 1] - self.joints[from]).try_normalize().unwrap_or(usual);
        let back = if x.z.abs() > 0.95 { Vec3::Y } else { -Vec3::Z };
        let y = (back - x * back.dot(x)).normalize();
        Mat3::from_cols(x, y, x.cross(y))
    }

    /// How far each joint is from the one above it, seen from that bone.
    pub fn offset(&self, p: usize) -> Vec3 {
        let Some(parent) = PARTS[p].parent else { return Vec3::ZERO };
        self.directions(parent).transpose() * (self.joints[p] - self.joints[parent])
    }

    /// Moves every part as its joints bend, in radians.
    pub fn pose(&self, bend: &[f32; COUNT]) -> [Affine3A; COUNT] {
        let mut out = [Affine3A::IDENTITY; COUNT];
        for p in 0..COUNT {
            let j = self.joints[p];
            let turn = Affine3A::from_translation(j)
                * Affine3A::from_quat(Quat::from_axis_angle(self.directions(p).col(2), bend[p]))
                * Affine3A::from_translation(-j);
            out[p] = PARTS[p].parent.map_or(turn, |q| out[q] * turn);
        }
        out
    }
}
