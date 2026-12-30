//! What has been painted, where the joints are, and undoing both.
use crate::{model::Model, parts::{self, CHEST, COUNT, HEAD, HIPS, PARTS}, UNPAINTED};
use glam::Vec3;
use serde::{Deserialize, Serialize};
use std::collections::{HashMap, HashSet};

type State = (Vec<u8>, [Option<Vec3>; COUNT]);

pub struct Canvas {
    pub model: Model,
    /// One part number for each triangle.
    pub paint: Vec<u8>,
    /// Joints that were moved by hand. The rest follow the paint.
    pub moved: [Option<Vec3>; COUNT],
    done: Vec<State>,
    undone: Vec<State>,
    before: Option<State>,
}

#[derive(Serialize, Deserialize)]
struct Saved { model: String, turns: Vec<bool>, height: f32, paint: Vec<u8>, moved: [Option<Vec3>; COUNT] }

impl Canvas {
    pub fn new(model: Model) -> Self {
        Self { paint: vec![UNPAINTED; model.triangles.len()], moved: [None; COUNT], model, done: vec![], undone: vec![], before: None }
    }

    pub fn triangles(&self) -> usize { self.paint.len() }

    pub fn unpainted(&self) -> usize { self.paint.iter().filter(|p| **p == UNPAINTED).count() }

    /// Everything between `begin` and `end` is undone in one go.
    pub fn begin(&mut self) { self.before.get_or_insert_with(|| (self.paint.clone(), self.moved)); }

    pub fn end(&mut self) {
        if let Some(before) = self.before.take() {
            if before == (self.paint.clone(), self.moved) { return; }
            self.done.push(before);
            if self.done.len() > 200 { self.done.remove(0); }
            self.undone.clear();
        }
    }

    pub fn undo(&mut self) { self.end(); swap(&mut self.done, &mut self.undone, &mut self.paint, &mut self.moved); }
    pub fn redo(&mut self) { self.end(); swap(&mut self.undone, &mut self.done, &mut self.paint, &mut self.moved); }

    pub fn stroke(&mut self, triangles: &[usize], part: u8, mirror: bool) {
        for &t in triangles {
            if mirror && self.paint[t] != part {
                for twin in self.twins(t) { self.paint[twin] = other_side(part); }
            }
        }
        for &t in triangles { self.paint[t] = part; }
    }

    /// What lies at the same place on the other side. The two sides may be cut into triangles differently.
    fn twins(&self, t: usize) -> Vec<usize> {
        let (a, b) = self.model.bounds();
        let (mid, near) = (self.model.middle(t), self.model.size() * 0.01);
        let mut out: Vec<usize> = self.model.corners(t).iter().filter_map(|c| {
            let p = (*c + mid) / 2.;
            self.model.nearest(Vec3::new(a.x + b.x - p.x, p.y, p.z), near)
        }).collect();
        out.sort();
        out.dedup();
        out
    }

    /// Paints everything joined to a triangle, up to where the paint changes.
    pub fn fill(&mut self, start: usize, part: u8, mirror: bool) {
        let twin = if mirror { self.twins(start).first().copied() } else { None };
        self.flood(start, part);
        if let Some(twin) = twin.filter(|t| self.paint[*t] != other_side(part) && *t != start) { self.flood(twin, other_side(part)); }
    }

    fn flood(&mut self, start: usize, part: u8) {
        let old = self.paint[start];
        let edges = |t: usize| {
            let w = self.model.triangles[t].map(|c| self.model.weld[c as usize]);
            [(w[0], w[1]), (w[1], w[2]), (w[2], w[0])].map(|(a, b)| (a.min(b), a.max(b)))
        };
        let mut joined: HashMap<_, Vec<usize>> = HashMap::new();
        for t in (0..self.paint.len()).filter(|t| self.paint[*t] == old) {
            for e in edges(t) { joined.entry(e).or_default().push(t); }
        }
        let (mut seen, mut todo) = (HashSet::from([start]), vec![start]);
        while let Some(t) = todo.pop() {
            for e in edges(t) {
                for &next in &joined[&e] { if seen.insert(next) { todo.push(next); } }
            }
        }
        self.stroke(&seen.into_iter().collect::<Vec<_>>(), part, false);
    }

    pub fn move_joint(&mut self, part: usize, to: Vec3, mirror: bool) {
        self.moved[part] = Some(to);
        let other = PARTS[part].mirror;
        if mirror && other != part {
            let (a, b) = self.model.bounds();
            self.moved[other] = Some(Vec3::new(a.x + b.x - to.x, to.y, to.z));
        }
    }

    pub fn joints(&self) -> [Vec3; COUNT] {
        let mut groups: Vec<HashMap<u32, Vec3>> = vec![HashMap::new(); COUNT];
        for (t, p) in self.paint.iter().enumerate().filter(|(_, p)| **p != UNPAINTED) {
            for c in self.model.triangles[t] {
                groups[*p as usize].insert(self.model.weld[c as usize], self.model.points[c as usize]);
            }
        }
        let usual = self.usual_joints();
        let mut out: [Vec3; COUNT] = std::array::from_fn(|p| {
            let Some(parent) = PARTS[p].parent else { return usual[p] };
            let (mine, above) = (&groups[p], &groups[parent]);
            if mine.is_empty() || above.is_empty() { return usual[p]; }
            let shared: Vec<Vec3> = mine.iter().filter(|(k, _)| above.contains_key(k)).map(|(_, v)| *v).collect();
            if shared.len() >= 4 { return mean(&shared); }
            // They don't touch: use the end of whichever piece is long.
            let (own, other): (Vec<Vec3>, Vec<Vec3>) = (mine.values().copied().collect(), above.values().copied().collect());
            if parts::hangs_from_limb(p) { near_end(&other, long_way(&other), mean(&own)) }
            else { near_end(&own, if p <= HEAD { Vec3::Y } else { long_way(&own) }, mean(&other)) }
        });
        for p in 1..COUNT { if let Some(at) = self.moved[p] { out[p] = at; } }
        out[HIPS] = self.moved[HIPS].unwrap_or((out[9] + out[12]) / 2.);
        out
    }

    /// Where Mario's joints would be, for parts that aren't painted yet.
    fn usual_joints(&self) -> [Vec3; COUNT] {
        let (a, b) = self.model.bounds();
        let (size, mid) = (b - a, (a + b) / 2.);
        let at = |x: f32, y: f32| Vec3::new(mid.x + x * size.x / 2., a.y + y * size.y, mid.z);
        let side = |s: f32| [at(0.35 * s, 0.65), at(0.6 * s, 0.63), at(0.8 * s, 0.6)];
        let leg = |s: f32| [at(0.2 * s, 0.38), at(0.2 * s, 0.22), at(0.2 * s, 0.07)];
        let ([l0, l1, l2], [r0, r1, r2], [a0, a1, a2], [b0, b1, b2]) = (side(1.), side(-1.), leg(1.), leg(-1.));
        let mut out = [at(0., 0.38), at(0., 0.45), at(0., 0.7), l0, l1, l2, r0, r1, r2, a0, a1, a2, b0, b1, b2];
        out[CHEST].x = mid.x;
        out
    }

    pub fn save(&self, model: &str) -> String { self.save_with(model, &[], crate::pack::HEIGHT) }

    /// `turns` are the quarter turns made since the model was opened.
    pub fn save_with(&self, model: &str, turns: &[bool], height: f32) -> String {
        serde_json::to_string(&Saved { model: model.into(), turns: turns.into(), height, paint: self.paint.clone(), moved: self.moved }).expect("plain values")
    }

    /// Gives back the turns and the height, so the caller can show them. The model is turned here.
    pub fn restore(&mut self, text: &str) -> Result<(Vec<bool>, f32), String> {
        let s: Saved = serde_json::from_str(text).map_err(|_| "This file isn't saved paint.".to_string())?;
        if s.paint.len() != self.paint.len() { return Err("This paint belongs to a different model.".into()); }
        if s.paint.iter().any(|p| *p != UNPAINTED && *p as usize >= COUNT) || s.moved.iter().flatten().any(|m| !m.is_finite()) || s.turns.len() > 1000 {
            return Err("This paint file is damaged.".into());
        }
        for tip in &s.turns { self.model.turn(*tip); }
        self.paint = s.paint;
        self.moved = s.moved;
        Ok((s.turns, s.height))
    }

    pub fn turn(&mut self, tip: bool) {
        self.model.turn(tip);
        self.moved = [None; COUNT];
        (self.done, self.undone) = (vec![], vec![]);
    }
}

/// The name of the model that some saved paint belongs to.
pub fn model_name(text: &str) -> Result<String, String> {
    serde_json::from_str::<Saved>(text).map(|s| s.model).map_err(|_| "This file isn't saved paint.".into())
}

fn swap(from: &mut Vec<State>, to: &mut Vec<State>, paint: &mut Vec<u8>, moved: &mut [Option<Vec3>; COUNT]) {
    if let Some((p, m)) = from.pop() {
        to.push((std::mem::replace(paint, p), std::mem::replace(moved, m)));
    }
}

fn mean(points: &[Vec3]) -> Vec3 { points.iter().sum::<Vec3>() / points.len().max(1) as f32 }

/// The direction a piece is longest in.
fn long_way(points: &[Vec3]) -> Vec3 {
    let mid = mean(points);
    let mut way = Vec3::new(1., 1.1, 0.9).normalize();
    for _ in 0..40 {
        let next: Vec3 = points.iter().map(|p| (*p - mid) * (*p - mid).dot(way)).sum();
        way = next.try_normalize().unwrap_or(way);
    }
    way
}

/// The middle of the end of a piece that's closest to something else.
fn near_end(points: &[Vec3], way: Vec3, to: Vec3) -> Vec3 {
    let way = if (to - mean(points)).dot(way) < 0. { -way } else { way };
    let (low, high) = points.iter().map(|p| p.dot(way)).fold((f32::MAX, f32::MIN), |(a, b), d| (a.min(d), b.max(d)));
    mean(&points.iter().copied().filter(|p| p.dot(way) >= high - (high - low) * 0.2).collect::<Vec<_>>())
}

fn other_side(part: u8) -> u8 { PARTS.get(part as usize).map_or(part, |p| p.mirror as u8) }
