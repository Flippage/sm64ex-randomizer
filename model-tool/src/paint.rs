//! What has been painted, where the joints are, and undoing both.
use crate::{model::Model, parts::{self, CHEST, COUNT, HEAD, HIPS, PARTS}, REMOVED, UNPAINTED};
use glam::Vec3;
use serde::{Deserialize, Serialize};
use std::collections::{HashMap, HashSet};

#[derive(Clone, PartialEq)]
struct State { paint: Vec<u8>, moved: [Option<Vec3>; COUNT], shifts: Vec<Vec3> }

pub struct Canvas {
    pub model: Model,
    /// One part number for each triangle.
    pub paint: Vec<u8>,
    /// Joints that were moved by hand. The rest follow the paint.
    pub moved: [Option<Vec3>; COUNT],
    /// Whether the character gets round ends inside its joints, so that nothing opens up when they bend.
    pub fill_gaps: bool,
    /// Whether the skin stretches over the joints. If not, every part is stiff.
    pub stretchy: bool,
    /// Whether hips that hang below the legs' joints swing with the legs, like a long skirt.
    pub skirt: bool,
    /// Which piece each corner is on. A piece is everything that's joined together.
    piece: Vec<u32>,
    /// How far each piece was moved.
    shifts: Vec<Vec3>,
    done: Vec<State>,
    undone: Vec<State>,
    before: Option<State>,
}

#[derive(Serialize, Deserialize)]
struct Saved { model: String, turns: Vec<bool>, height: f32, paint: Vec<u8>, moved: [Option<Vec3>; COUNT], #[serde(default)] shifts: Vec<Vec3>, #[serde(default = "yes")] fill_gaps: bool, #[serde(default = "yes")] stretchy: bool, #[serde(default)] skirt: Option<bool> }

fn yes() -> bool { true }

impl Canvas {
    pub fn new(model: Model) -> Self {
        let piece = find_pieces(&model);
        let shifts = vec![Vec3::ZERO; piece.iter().max().map_or(0, |p| *p as usize + 1)];
        let mut c = Self { piece, shifts, paint: model.hints.clone(), moved: model.joints, fill_gaps: true, stretchy: true, skirt: false, model, done: vec![], undone: vec![], before: None };
        c.skirt = c.long_skirt();
        c
    }

    /// Whether the hips reach below the knees.
    fn long_skirt(&self) -> bool { let j = self.joints(); self.hips_reach().0 < (j[10].y + j[13].y) / 2. }

    /// The lowest place of the hips, and how far they go to the sides.
    fn hips_reach(&self) -> (f32, f32) {
        let middle = self.joints()[HIPS].x;
        (0..self.paint.len()).filter(|t| self.paint[*t] == HIPS as u8).flat_map(|t| self.model.corners(t))
            .fold((f32::MAX, 0.), |(low, wide), p| (low.min(p.y), wide.max((p.x - middle).abs())))
    }

    pub fn triangles(&self) -> usize { self.paint.len() }

    pub fn unpainted(&self) -> usize { self.paint.iter().filter(|p| **p == UNPAINTED).count() }

    /// Everything between `begin` and `end` is undone in one go.
    pub fn begin(&mut self) { if self.before.is_none() { self.before = Some(self.state()); } }

    fn state(&self) -> State { State { paint: self.paint.clone(), moved: self.moved, shifts: self.shifts.clone() } }

    fn put(&mut self, s: State) {
        (self.paint, self.moved) = (s.paint, s.moved);
        self.shift_to(s.shifts);
        self.mark_gone();
    }

    fn shift_to(&mut self, shifts: Vec<Vec3>) {
        for (p, piece) in self.model.points.iter_mut().zip(&self.piece) { *p += shifts[*piece as usize] - self.shifts[*piece as usize]; }
        self.shifts = shifts;
    }

    fn mark_gone(&mut self) { self.model.gone = self.paint.iter().map(|p| *p == REMOVED).collect(); }

    pub fn end(&mut self) {
        if let Some(before) = self.before.take() {
            if before == self.state() { return; }
            self.done.push(before);
            if self.done.len() > 200 { self.done.remove(0); }
            self.undone.clear();
        }
    }

    /// How much each corner follows each part, adding up to one. The model's own skeleton says so where the paint still
    /// agrees with it. Elsewhere a corner between two parts follows both alike.
    pub fn follows(&self) -> Vec<Vec<(usize, f32)>> {
        let m = &self.model;
        let mut touching: HashMap<u32, ([f32; COUNT], bool)> = HashMap::new();
        for (t, p) in self.paint.iter().enumerate().filter(|(_, p)| (**p as usize) < COUNT) {
            for c in m.triangles[t] {
                let at = touching.entry(m.weld[c as usize]).or_insert(([0.; COUNT], true));
                at.0[*p as usize] = 1.;
                at.1 &= m.hints[t] == *p;
            }
        }
        let skirt = self.skirt.then(|| Skirt::new(self));
        (0..m.points.len()).map(|c| {
            let (parts, agrees) = touching.get(&m.weld[c]).copied().unwrap_or(([0.; COUNT], false));
            let own = m.follows[c];
            let mut from = if agrees && own.iter().sum::<f32>() > 0.01 { own } else { parts };
            if let Some(s) = &skirt { s.share(m.points[c], &mut from); }
            let mut all: Vec<(usize, f32)> = from.into_iter().enumerate().filter(|f| f.1 > 0.02).collect();
            all.sort_by(|a, b| b.1.total_cmp(&a.1));
            all.truncate(4);
            let sum: f32 = all.iter().map(|f| f.1).sum();
            all.iter().map(|f| (f.0, f.1 / sum)).collect()
        }).collect()
    }

    pub fn undo(&mut self) { self.end(); if let Some(s) = self.done.pop() { self.undone.push(self.state()); self.put(s); } }
    pub fn redo(&mut self) { self.end(); if let Some(s) = self.undone.pop() { self.done.push(self.state()); self.put(s); } }

    pub fn stroke(&mut self, triangles: &[usize], part: u8, mirror: bool) {
        for &t in triangles {
            if mirror && self.paint[t] != part {
                for twin in self.twins(t) { self.paint[twin] = other_side(part); }
            }
        }
        for &t in triangles { self.paint[t] = part; }
        self.mark_gone();
    }

    pub fn missing(&self) -> Vec<usize> { (0..self.paint.len()).filter(|t| self.paint[*t] == UNPAINTED).collect() }

    /// Paints what's left, for bits that are inside, tiny or behind others. A piece that's partly painted goes on like the
    /// paint closest by. A loose piece goes with whatever is around it.
    pub fn finish(&mut self) {
        let painted: Vec<usize> = (0..self.paint.len()).filter(|t| (self.paint[*t] as usize) < COUNT).collect();
        let mut by_piece: HashMap<u32, Vec<usize>> = HashMap::new();
        for t in &painted { by_piece.entry(self.piece_of(*t)).or_default().push(*t); }
        let mut left: HashMap<u32, Vec<usize>> = HashMap::new();
        for t in self.missing() { left.entry(self.piece_of(t)).or_default().push(t); }
        for (piece, triangles) in left {
            if let Some(mine) = by_piece.get(&piece) {
                for t in triangles { self.paint[t] = self.closest_paint(mine, self.model.middle(t)); }
            } else if !painted.is_empty() {
                let part = self.paint_around(&painted, &triangles);
                for t in triangles { self.paint[t] = part; }
            }
        }
    }

    fn closest_paint(&self, painted: &[usize], at: Vec3) -> u8 {
        let near = painted.iter().min_by(|a, b| self.model.middle(**a).distance_squared(at).total_cmp(&self.model.middle(**b).distance_squared(at)));
        near.map_or(UNPAINTED, |t| self.paint[*t])
    }

    /// Looks out from a loose piece in many directions, and takes the part that's seen the most.
    fn paint_around(&self, painted: &[usize], piece: &[usize]) -> u8 {
        let mut seen = [0; COUNT];
        for t in piece.iter().step_by(piece.len().div_ceil(8)) {
            for i in 0..26 {
                let y = 1. - (i as f32 + 0.5) / 13.;
                let (sin, cos) = (i as f32 * 2.399963).sin_cos();
                let way = Vec3::new(cos, 0., sin) * (1. - y * y).sqrt() + Vec3::Y * y;
                if let Some((hit, _)) = self.model.hit_among(painted.iter().copied(), self.model.middle(*t), way) { seen[self.paint[hit] as usize] += 1; }
            }
        }
        let most = (0..COUNT).rev().max_by_key(|p| seen[*p]).expect("fifteen parts");
        if seen[most] > 0 { most as u8 } else { self.closest_paint(painted, self.model.middle(piece[0])) }
    }

    pub fn piece_of(&self, t: usize) -> u32 { self.piece[self.model.triangles[t][0] as usize] }

    fn whole_piece(&self, t: usize) -> Vec<usize> { (0..self.paint.len()).filter(|o| self.piece_of(*o) == self.piece_of(t)).collect() }

    pub fn is_removed(&self, t: usize) -> bool { self.whole_piece(t).iter().all(|t| self.paint[*t] == REMOVED) }

    pub fn remove_piece(&mut self, t: usize) { self.stroke(&self.whole_piece(t), REMOVED, false); }

    pub fn put_back_piece(&mut self, t: usize) { self.stroke(&self.whole_piece(t), UNPAINTED, false); }

    pub fn move_piece(&mut self, t: usize, by: Vec3) {
        let mut shifts = self.shifts.clone();
        shifts[self.piece_of(t) as usize] += by;
        self.shift_to(shifts);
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
        for (t, p) in self.paint.iter().enumerate().filter(|(_, p)| (**p as usize) < COUNT) {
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
            // They don't touch. Arms and legs start at their own end, the rest where the two overlap.
            let (own, other): (Vec<Vec3>, Vec<Vec3>) = (mine.values().copied().collect(), above.values().copied().collect());
            if parts::hangs_from_limb(p) || p <= HEAD { between(&own, &other) } else { near_end(&own, long_way(&own), mean(&other)) }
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
        serde_json::to_string(&Saved { model: model.into(), turns: turns.into(), height, paint: self.paint.clone(), moved: self.moved, shifts: self.shifts.clone(), fill_gaps: self.fill_gaps, stretchy: self.stretchy, skirt: Some(self.skirt) }).expect("plain values")
    }

    /// Gives back the turns and the height, so the caller can show them. The model is turned here.
    pub fn restore(&mut self, text: &str) -> Result<(Vec<bool>, f32), String> {
        let mut s: Saved = serde_json::from_str(text).map_err(|_| "This file isn't saved paint.".to_string())?;
        if s.shifts.iter().all(|m| *m == Vec3::ZERO) { s.shifts.clear(); }
        if s.paint.len() != self.paint.len() { return Err("This paint belongs to a different model.".into()); }
        if s.paint.iter().any(|p| *p < REMOVED && *p as usize >= COUNT) || s.moved.iter().flatten().any(|m| !m.is_finite()) || s.turns.len() > 1000
            || !(s.shifts.is_empty() || s.shifts.len() == self.shifts.len()) || s.shifts.iter().any(|m| !m.is_finite()) {
            return Err("This paint file is damaged.".into());
        }
        for tip in &s.turns { self.model.turn(*tip); }
        self.paint = s.paint;
        (self.fill_gaps, self.stretchy) = (s.fill_gaps, s.stretchy);
        // a joint exactly on a bone was put there by the painter, which may know better by now
        let near = self.model.size() * 1e-4;
        let on_bone = |at: Vec3| self.model.bones.iter().any(|b| b.distance(at) < near);
        self.moved = std::array::from_fn(|p| s.moved[p].filter(|at| !on_bone(*at)).or(self.model.joints[p]));
        self.skirt = s.skirt.unwrap_or_else(|| self.long_skirt());
        if !s.shifts.is_empty() { self.shift_to(s.shifts); }
        self.mark_gone();
        Ok((s.turns, s.height))
    }

    pub fn turn(&mut self, tip: bool) {
        // what was moved turns along
        self.model.turn(tip);
        let go = |v: &mut Vec3| *v = if tip { Vec3::new(v.x, v.z, -v.y) } else { Vec3::new(v.z, v.y, -v.x) };
        self.shifts.iter_mut().chain(self.moved.iter_mut().flatten()).for_each(go);
        for s in self.done.iter_mut().chain(&mut self.undone) { s.shifts.iter_mut().chain(s.moved.iter_mut().flatten()).for_each(go); }
    }
}

/// A skirt swings with the thighs, but only partly, or it would lift too much. The legs in it swing just as much less.
struct Skirt { top: f32, low: f32, middle: f32, wide: f32 }

const SWING: f32 = 0.35;

impl Skirt {
    fn new(c: &Canvas) -> Self {
        let (j, (low, wide)) = (c.joints(), c.hips_reach());
        Self { top: (j[9].y + j[12].y) / 2., low, middle: j[HIPS].x, wide }
    }

    /// Shares out one corner anew.
    fn share(&self, at: Vec3, from: &mut [f32; COUNT]) {
        let smooth = |t: f32| { let t = t.clamp(0., 1.); t * t * (3. - 2. * t) };
        let mut hips = from[HIPS];
        for f in &mut from[9..] { hips += *f * (1. - SWING); *f *= SWING; }
        // all of the swing is there soon below the legs' joints
        let swing = from[HIPS] * SWING * smooth((self.top - at.y) / (self.top - self.low).max(1e-6) / 0.3);
        let left = smooth((at.x - self.middle) / self.wide.max(1e-6) + 0.5);
        from[HIPS] = hips - swing;
        from[9] += swing * left;
        from[12] += swing * (1. - left);
    }
}

/// The name of the model that some saved paint belongs to.
pub fn model_name(text: &str) -> Result<String, String> {
    serde_json::from_str::<Saved>(text).map(|s| s.model).map_err(|_| "This file isn't saved paint.".into())
}

fn find_pieces(m: &Model) -> Vec<u32> {
    let mut above: Vec<u32> = (0..m.points.len() as u32).collect();
    fn top(above: &mut [u32], mut i: u32) -> u32 {
        while above[i as usize] != i { above[i as usize] = above[above[i as usize] as usize]; i = above[i as usize]; }
        i
    }
    for t in &m.triangles {
        let first = top(&mut above, m.weld[t[0] as usize]);
        for c in &t[1..] { let other = top(&mut above, m.weld[*c as usize]); above[other as usize] = first; }
    }
    let mut numbers = HashMap::new();
    m.weld.iter().map(|w| { let next = numbers.len() as u32; *numbers.entry(top(&mut above, *w)).or_insert(next) }).collect()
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

/// The middle of the space two pieces share, or of the gap between them.
fn between(a: &[Vec3], b: &[Vec3]) -> Vec3 {
    let corners = |p: &[Vec3]| (p.iter().copied().reduce(Vec3::min).expect("not empty"), p.iter().copied().reduce(Vec3::max).expect("not empty"));
    let ((a_low, a_high), (b_low, b_high)) = (corners(a), corners(b));
    (a_low.max(b_low) + a_high.min(b_high)) / 2.
}

/// The middle of the end of a piece that's closest to something else.
fn near_end(points: &[Vec3], way: Vec3, to: Vec3) -> Vec3 {
    let way = if (to - mean(points)).dot(way) < 0. { -way } else { way };
    let (low, high) = points.iter().map(|p| p.dot(way)).fold((f32::MAX, f32::MIN), |(a, b), d| (a.min(d), b.max(d)));
    mean(&points.iter().copied().filter(|p| p.dot(way) >= high - (high - low) * 0.2).collect::<Vec<_>>())
}

fn other_side(part: u8) -> u8 { PARTS.get(part as usize).map_or(part, |p| p.mirror as u8) }
