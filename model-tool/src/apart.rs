//! Shows the extras of a model beside it. Files from games often have every item and hand in one place, on top of each other.
//! Nothing moves in the model itself: this is only for looking and choosing.
use crate::model::Model;
use glam::{Vec2, Vec3};
use std::collections::{HashMap, HashSet};

const NONE: u32 = u32::MAX;

pub struct Apart {
    /// Which thing each triangle is on: an object in the file, or a loose piece if the file has only one.
    thing: Vec<u32>,
    /// Things that fit the same place on the body, like an open hand and a fist, share a number.
    place: Vec<u32>,
    /// Whether a thing is on the body. The others are beside it.
    home: Vec<bool>,
    offset: Vec<Vec3>,
}

struct Thing { triangles: Vec<usize>, welds: HashSet<u32>, low: Vec3, high: Vec3, gone: bool }

impl Thing {
    fn middle(&self) -> Vec3 { (self.low + self.high) / 2. }
    fn size(&self) -> Vec3 { self.high - self.low }
}

impl Apart {
    /// `piece` says what's joined together, for each triangle.
    pub fn new(m: &Model, piece: impl Fn(usize) -> u32) -> Self {
        let whole = m.object.iter().all(|o| *o == m.object[0]);
        let mut numbers = HashMap::new();
        let thing: Vec<u32> = (0..m.triangles.len()).map(|t| {
            let next = numbers.len() as u32;
            *numbers.entry(if whole { piece(t) } else { m.object[t] }).or_insert(next)
        }).collect();
        let mut things: Vec<Thing> = numbers.iter().map(|_| Thing { triangles: vec![], welds: HashSet::new(), low: Vec3::MAX, high: Vec3::MIN, gone: true }).collect();
        for (t, n) in thing.iter().enumerate() {
            let i = &mut things[*n as usize];
            i.triangles.push(t);
            i.welds.extend(m.triangles[t].map(|c| m.weld[c as usize]));
            i.gone &= m.gone[t];
            for p in m.corners(t) { (i.low, i.high) = (i.low.min(p), i.high.max(p)); }
        }
        let (home, place) = body(&things);
        let mut out = Self { offset: vec![Vec3::ZERO; things.len()], thing, place, home };
        out.lay_out(&things, m.size());
        out
    }

    /// Puts everything that isn't on the body in columns to the left and right of it.
    fn lay_out(&mut self, things: &[Thing], size: f32) {
        let around = |all: bool| things.iter().enumerate().filter(|(i, t)| self.home[*i] && (all || !t.gone)).fold((Vec3::MAX, Vec3::MIN), |(a, b), (_, t)| (a.min(t.low), b.max(t.high)));
        let (mut low, mut high) = around(false);
        if low.x > high.x { (low, high) = around(true); }
        let gap = size * 0.03;
        let mut loose: Vec<usize> = (0..things.len()).filter(|i| !self.home[*i]).collect();
        loose.sort_by(|a, b| things[*b].size().x.total_cmp(&things[*a].size().x));
        // how far each side is filled
        let mut edge = [low.x - gap * 2., high.x + gap * 2.];
        let mut next = 0;
        while next < loose.len() {
            // the emptier side, so that the body stays in the middle
            let right = high.x - edge[1] >= edge[0] - low.x;
            let (mut y, wide) = (high.y, things[loose[next]].size().x);
            let first = next;
            while next < loose.len() {
                let s = things[loose[next]].size();
                if next > first && y - s.y < low.y { break; }
                let x = if right { edge[1] + wide / 2. } else { edge[0] - wide / 2. };
                self.offset[loose[next]] = Vec3::new(x, y - s.y / 2., (low.z + high.z) / 2.) - things[loose[next]].middle();
                y -= s.y + gap;
                next += 1;
            }
            if right { edge[1] += wide + gap; } else { edge[0] -= wide + gap; }
        }
    }

    pub fn thing_of(&self, t: usize) -> u32 { self.thing[t] }

    pub fn is_home(&self, t: usize) -> bool { self.home[self.thing[t] as usize] }

    pub fn offset(&self, t: usize) -> Vec3 { if self.is_home(t) { Vec3::ZERO } else { self.offset[self.thing[t] as usize] } }

    /// All triangles of the thing that a triangle is on.
    pub fn whole(&self, t: usize) -> Vec<usize> { (0..self.thing.len()).filter(|o| self.thing[*o] == self.thing[t]).collect() }

    /// Everything beside the body that's still there.
    pub fn extras(&self, m: &Model) -> Vec<usize> { (0..self.thing.len()).filter(|t| !m.gone[*t] && !self.is_home(*t)).collect() }

    pub fn count(&self, m: &Model) -> usize { self.extras(m).into_iter().map(|t| self.thing[t]).collect::<HashSet<_>>().len() }

    /// The body itself has nowhere to go.
    pub fn can_swap(&self, t: usize) -> bool { !self.is_home(t) || self.offset[self.thing[t] as usize] != Vec3::ZERO }

    /// Puts a thing on the body, in place of what's there now. If it's there already, takes it off.
    pub fn swap(&mut self, t: usize) {
        let new = self.thing[t] as usize;
        if self.home[new] {
            if !self.can_swap(t) { return; }
            self.home[new] = false;
            return;
        }
        let old = (0..self.home.len()).find(|o| self.home[*o] && self.place[new] != NONE && self.place[*o] == self.place[new]);
        if let Some(old) = old { self.home[old] = false; self.offset[old] = self.offset[new]; }
        self.home[new] = true;
    }

    /// Like the model's own, where things are shown.
    pub fn hit(&self, m: &Model, from: Vec3, along: Vec3) -> Option<(usize, f32)> {
        let mut by_thing: Vec<Vec<usize>> = vec![vec![]; self.home.len()];
        for (t, n) in self.thing.iter().enumerate() { by_thing[*n as usize].push(t); }
        by_thing.into_iter().filter_map(|some| { let first = *some.first()?; m.hit_among(some.into_iter(), from - self.offset(first), along) })
            .min_by(|a, b| a.1.total_cmp(&b.1))
    }

    /// The width and height of it all from the front, and its middle.
    pub fn bounds(&self, m: &Model) -> (Vec2, Vec3) {
        let (a, b) = (0..self.thing.len()).filter(|t| m.there(*t)).flat_map(|t| m.corners(t).map(|p| p + self.offset(t)))
            .fold((Vec3::MAX, Vec3::MIN), |(a, b), p| (a.min(p), b.max(p)));
        if a.x > b.x { return (Vec2::ONE, Vec3::ZERO); }
        ((b - a).truncate(), (a + b) / 2.)
    }
}

/// Which things are the body, and which ones fit the same place on it.
fn body(things: &[Thing]) -> (Vec<bool>, Vec<u32>) {
    let (mut home, mut place) = (vec![false; things.len()], vec![NONE; things.len()]);
    let Some(main) = (0..things.len()).max_by_key(|i| (!things[*i].gone, things[*i].triangles.len(), usize::MAX - i)) else { return (home, place) };
    home[main] = true;
    let mut skin = things[main].welds.clone();
    let mut places = 0;
    loop {
        // what's joined to the body, and where
        let joined: Vec<(usize, HashSet<u32>)> = (0..things.len()).filter(|i| !home[*i] && place[*i] == NONE)
            .map(|i| (i, things[i].welds.intersection(&skin).copied().collect::<HashSet<_>>())).filter(|j| j.1.len() >= 3).collect();
        if joined.is_empty() { break; }
        let mut done = HashSet::new();
        for (i, at) in &joined {
            if !done.insert(*i) { continue; }
            let same: Vec<usize> = joined.iter().filter(|(o, there)| at.intersection(there).count() * 10 >= at.union(there).count() * 9 && !done.contains(o)).map(|j| j.0).collect();
            done.extend(&same);
            let rivals: Vec<usize> = std::iter::once(*i).chain(same).collect();
            if rivals.len() > 1 { for r in &rivals { place[*r] = places; } places += 1; }
            // the plain one: not part of an item, and with a partner on the other side
            let best = *rivals.iter().max_by_key(|r| {
                let me = &things[**r];
                let holds = (0..things.len()).any(|o| !home[o] && !rivals.contains(&o) && !things[o].welds.is_disjoint(&me.welds));
                (!me.gone, !holds, has_twin(things, **r, things[main].middle().x), me.triangles.len(), usize::MAX - **r)
            }).expect("at least one");
            home[best] = true;
        }
        for (i, _) in joined.iter().filter(|j| home[j.0]) { skin.extend(&things[*i].welds); }
    }
    (home, place)
}

fn has_twin(things: &[Thing], i: usize, middle: f32) -> bool {
    let me = &things[i];
    let near = me.size().max_element() * 0.05;
    let (a, b) = (me.low, me.high);
    let (low, high) = (Vec3::new(2. * middle - b.x, a.y, a.z), Vec3::new(2. * middle - a.x, b.y, b.z));
    things.iter().enumerate().any(|(o, t)| o != i && t.triangles.len() == me.triangles.len() && t.low.distance(low) < near && t.high.distance(high) < near)
}
