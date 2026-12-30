//! Rounds off the ends inside the joints. Parts are stiff, so without this a bent joint opens up on its outer side.
use crate::{paint::Canvas, parts::{HEAD, PARTS}, skeleton::Skeleton, REMOVED};
use glam::{Vec2, Vec3};
use std::collections::HashMap;

/// `point` is the model's own corner it came from.
#[derive(Clone, Copy)]
pub struct Corner { pub at: Vec3, pub normal: Vec3, pub uv: Vec2, pub point: usize }

const RINGS: usize = 3;

/// New triangles, each with the triangle it continues. They go with that one's part, and look like it.
pub fn ends(c: &Canvas, s: &Skeleton) -> Vec<(usize, [Corner; 3])> {
    let m = &c.model;
    let edges = |t: usize| [(0, 1), (1, 2), (2, 0)].map(|(a, b)| (m.triangles[t][a] as usize, m.triangles[t][b] as usize));
    let place = |(a, b): (usize, usize)| { let (a, b) = (m.weld[a], m.weld[b]); (a.min(b), a.max(b)) };
    let mut on: HashMap<_, Vec<usize>> = HashMap::new();
    for t in (0..c.paint.len()).filter(|t| c.paint[*t] != REMOVED) { for e in edges(t) { on.entry(place(e)).or_default().push(t); } }

    // the edges where each part was cut from the one above it
    let mut cuts: Vec<Vec<(usize, usize, usize)>> = vec![vec![]; PARTS.len()];
    for t in 0..c.paint.len() {
        let Some(above) = PARTS.get(c.paint[t] as usize).and_then(|p| p.parent) else { continue };
        for e in edges(t) { if on[&place(e)].iter().any(|o| c.paint[*o] as usize == above) { cuts[c.paint[t] as usize].push((t, e.0, e.1)); } }
    }
    let mut out = vec![];
    for (part, cut) in cuts.iter().enumerate().filter(|(_, c)| !c.is_empty()) {
        let joint = s.joints[part];
        let spots = || cut.iter().flat_map(|(_, a, b)| [m.points[*a], m.points[*b]]);
        let wide = spots().map(|p| p.distance(joint)).sum::<f32>() / (cut.len() * 2) as f32;
        // away from the part's own middle, into the one above
        let own: Vec<Vec3> = (0..c.paint.len()).filter(|t| c.paint[*t] as usize == part).map(|t| m.middle(t)).collect();
        let rim = spots().sum::<Vec3>() / (cut.len() * 2) as f32;
        let Some(into) = (rim - own.iter().sum::<Vec3>() / own.len() as f32).try_normalize() else { continue };
        // the chest and the head turn little, and a full round end could stick out below
        let tip = joint + into * wide * if part <= HEAD { 0.4 } else { 1. };
        let ring = |c: usize, k: usize| {
            let (sin, cos) = (k as f32 / RINGS as f32 * std::f32::consts::FRAC_PI_2).sin_cos();
            let at = joint + (m.points[c] - joint) * cos + (tip - joint) * sin;
            Corner { at, normal: (m.normals[c] * cos + into * sin).normalize_or(into), uv: m.uv[c], point: c }
        };
        for &(t, a, b) in cut {
            for k in 0..RINGS {
                let [a0, b0, a1, b1] = [ring(a, k), ring(b, k), ring(a, k + 1), ring(b, k + 1)];
                out.push((t, [b0, a0, a1]));
                if k + 1 < RINGS { out.push((t, [b0, a1, b1])); }
            }
        }
    }
    out
}
