//! Writes a painted model as a DynOS actor file, the kind the game loads as a character.
use crate::{fill::{self, Corner}, model::Model, paint::Canvas, parts::{self, CHEST, COUNT, HEAD, HIPS}, skeleton::Skeleton, REMOVED, UNPAINTED};
use glam::Vec3;
use std::collections::{BTreeMap, BTreeSet, HashSet};

/// How tall Mario is, cap included, in the units his model is drawn in.
pub const HEIGHT: f32 = 600.;
/// How high Mario's hips are when he stands.
const HIP_HEIGHT: f32 = 189.;
const LARGEST_PICTURE: u32 = 512;
/// The round shadow that follows the player.
const SHADOW: i16 = 99;

/// The game keeps a bone's place under a number, and uses it again for the skin.
const BONE_KEEP: u32 = 0x424F4E00;
const BONE_USE: u32 = 0x424F4F00;
const MOST_KINDS: usize = 900;
/// Triangles drawn at once: the game has room for 64 corners.
const SKIN_BATCH: usize = 21;

const FUNCTION: u32 = 0x434E5546;
const POINTER: u32 = 0x52544E50;
const LIGHTS: u8 = 1;
const TEXTURE: u8 = 2;
const VERTICES: u8 = 3;
const LIST: u8 = 4;
const GEO: u8 = 5;

/// Functions of the game that a model can ask for, by their number.
mod does {
    /// The game's own way to lean, shared between hips and chest.
    pub const LEAN_HIPS: u32 = 100;
    pub const LEAN_CHEST: u32 = 101;
    pub const TURN_HEAD: u32 = 4;
    pub const PUNCH_SIZE: u32 = 6;
    pub const HOLD: u32 = 10;
    pub const MIRROR: u32 = 12;
    pub const FOLLOW: u32 = 37;
}

enum Value { Number(u32), Function(u32), Pointer(String, u32) }
use Value::*;

#[derive(Default)]
struct File { bytes: Vec<u8>, items: usize, commands: usize, pixels: usize }

impl File {
    fn number(&mut self, n: u32) { self.bytes.extend(n.to_le_bytes()); }
    fn name(&mut self, s: &str) { self.bytes.push(s.len() as u8); self.bytes.extend(s.bytes()); }
    fn start(&mut self, kind: u8, name: &str) { self.items += 1; self.bytes.push(kind); self.name(name); }
    fn value(&mut self, v: &Value) {
        match v {
            Number(n) => self.number(*n),
            Function(n) => { self.number(FUNCTION); self.number(*n); }
            Pointer(name, part) => { self.number(POINTER); self.name(name); self.number(*part); }
        }
    }
    /// `mix` is how far this bone pulls a corner that's already there. Zero puts it down.
    fn corner(&mut self, c: &Corner, whole: glam::Vec2, turn: glam::Mat3, joint: Vec3, scale: f32, mix: u16) -> Result<(), String> {
        let p = turn.transpose() * (c.at - joint) * scale;
        if p.abs().max_element() > 32000. { return Err("A joint is too far from its part.".into()); }
        for v in p.to_array() { self.bytes.extend((v.round() as i16).to_le_bytes()); }
        self.bytes.extend(mix.to_le_bytes());
        // the game counts pictures as 64 by 32, and adds half a dot of its own
        let uv = (c.uv - whole) * glam::vec2(64., 32.) * 32. - 16.;
        for v in uv.to_array() { self.bytes.extend((v.round().clamp(-32768., 32767.) as i16).to_le_bytes()); }
        let n = (turn.transpose() * c.normal).normalize_or(Vec3::X) * 127.;
        self.bytes.extend(n.to_array().map(|v| v.round() as i8 as u8));
        self.bytes.push(255);
        Ok(())
    }

    /// Adds the tree of bones, and squeezes it all.
    fn end(mut self, geo: &[Value]) -> Result<Vec<u8>, String> {
        self.start(GEO, "character_geo");
        self.number(geo.len() as u32);
        for v in geo { self.value(v); }
        let mut out = b"DYNOSBIN".to_vec();
        out.extend((self.bytes.len() as u64).to_le_bytes());
        out.extend(miniz_oxide::deflate::compress_to_vec_zlib(&self.bytes, 8));
        // the limits of rando_character.c
        if out.len() >= 16 << 20 || self.bytes.len() > 64 << 20 || self.items > 4096 || self.commands > 500_000 || self.pixels > 64 << 20 { return Err("This model is too big for the game. Use smaller pictures or fewer triangles.".into()); }
        Ok(out)
    }

    fn list(&mut self, name: &str, commands: &[(u32, Value)]) {
        self.commands += commands.len();
        self.start(LIST, name);
        self.number(commands.len() as u32);
        for (first, second) in commands { self.number(*first); self.value(second); }
    }
}

/// Triangles that are drawn the same way. Two-sided ones come last: they end with the usual side hidden, which is wrong in the castle's mirror.
#[derive(Clone, PartialEq, Eq, PartialOrd, Ord)]
struct Look { see_through: bool, double_sided: bool, picture: Option<usize>, color: [u8; 3] }

/// Which triangles have another one of their part in the same place that faces the other way. If both showed from both sides, each would hide the other.
fn backed(c: &Canvas) -> Vec<bool> {
    let m = &c.model;
    let place = |t: usize, turned: bool| {
        let [a, b, d] = m.triangles[t].map(|c| m.weld[c as usize]);
        let mut w = if turned { [a, d, b] } else { [a, b, d] };
        let first = (0..3).min_by_key(|i| w[*i]).expect("three");
        w.rotate_left(first);
        (c.paint[t], m.material[t], w)
    };
    let there = |t: &usize| c.paint[*t] != REMOVED;
    let all: HashSet<_> = (0..m.triangles.len()).filter(there).map(|t| place(t, false)).collect();
    (0..m.triangles.len()).map(|t| all.contains(&place(t, true))).collect()
}

/// Colors are rounded to steps of `step`, and tinted ones to steps of 8 at least.
fn look(m: &Model, t: usize, see_through: &[bool], backed: &[bool], step: f32) -> Look {
    let index = m.material[t] as usize;
    let material = &m.materials[index];
    let tint = m.triangles[t].iter().map(|c| m.tint[*c as usize]).sum::<Vec3>() / 3.;
    // so slightly different ones share a list
    let step = if tint == Vec3::ONE { step } else { step.max(8.) };
    let color = std::array::from_fn(|i| {
        let c = (material.color[i] as f32 * tint[i]).clamp(0., 255.);
        ((c / step).round() * step).min(255.) as u8
    });
    Look { see_through: see_through[index], picture: material.picture.is_some().then_some(index), color, double_sided: (material.double_sided || see_through[index]) && !backed[t] } // the mirror only flips solid ones
}

/// `height` is the finished character's, in the units of `HEIGHT`.
pub fn write(c: &Canvas, height: f32) -> Result<Vec<u8>, String> {
    let m = &c.model;
    match c.unpainted() {
        0 => {}
        1 => return Err("1 triangle isn't painted yet.".into()),
        n => return Err(format!("{n} triangles aren't painted yet.")),
    }
    if c.paint.iter().all(|p| *p == REMOVED) { return Err("Everything was removed, so there's nothing to save.".into()); }
    let (low, high) = m.bounds();
    let scale = height / (high.y - low.y);
    if !scale.is_finite() || !(50. ..=3000.).contains(&height) { return Err("This model has no height. Turn it so that it stands up.".into()); }
    let mut skeleton = Skeleton::new(c.joints());
    let feet = [11, 14].map(|foot| {
        let x = || (0..c.paint.len()).filter(|t| c.paint[*t] == foot).flat_map(|t| m.corners(t)).map(|p| p.x);
        x().reduce(f32::max).zip(x().reduce(f32::min)).map_or(0., |(a, b)| a - b)
    });
    skeleton.make_room((feet[0] + feet[1]) / 2.);
    let frames = skeleton.frames();
    let see_through: Vec<bool> = m.materials.iter().map(|m| m.picture.as_ref().is_some_and(|p| p.pixels().any(|p| p[3] < 200))).collect();

    let backed = backed(c);

    // Each kind of surface takes a few of the file's parts, and the game only takes so many.
    let kinds = |step: f32| (0..m.triangles.len()).filter(|t| c.paint[*t] != REMOVED).map(|t| (if c.stretchy { 0 } else { c.paint[t] }, look(m, t, &see_through, &backed, step))).collect::<BTreeSet<_>>().len();
    let step = [1., 8., 12., 16., 24., 32., 48., 64.].into_iter().find(|s| kinds(*s) <= MOST_KINDS).unwrap_or(128.);
    let look = |t: usize| look(m, t, &see_through, &backed, step);

    let mut groups: BTreeMap<(usize, Look), Vec<[Corner; 3]>> = BTreeMap::new();
    for t in (0..m.triangles.len()).filter(|t| c.paint[*t] != REMOVED) {
        let corners = m.triangles[t].map(|c| c as usize).map(|c| Corner { at: m.points[c], normal: m.normals[c], uv: m.uv[c], point: c });
        groups.entry((c.paint[t] as usize, look(t))).or_default().push(corners);
    }
    if c.fill_gaps && !c.stretchy {
        for (t, corners) in fill::ends(c, &skeleton) { groups.entry((c.paint[t] as usize, look(t))).or_default().push(corners); }
    }

    let mut f = File::default();
    let mut colors: Vec<[u8; 3]> = groups.keys().map(|k| k.1.color).collect();
    colors.sort();
    colors.dedup();
    for (i, [r, g, b]) in colors.iter().enumerate() {
        f.start(LIGHTS, &format!("color_{i}"));
        let shade = [r / 2, g / 2, b / 2, 0];
        for four in [shade, shade, [*r, *g, *b, 0], [*r, *g, *b, 0], [0x28, 0x28, 0x28, 0], [0; 4]] { f.bytes.extend(four); }
    }
    let mut pictures: Vec<usize> = groups.keys().filter_map(|k| k.1.picture).collect();
    pictures.sort();
    pictures.dedup();
    for i in pictures {
        let picture = m.materials[i].picture.as_ref().expect("checked by look");
        let (w, h) = picture.dimensions();
        let side = |n: u32| n.clamp(1, LARGEST_PICTURE);
        let small = image::imageops::resize(picture, side(w), side(h), image::imageops::FilterType::Triangle);
        let mut png = std::io::Cursor::new(vec![]);
        f.pixels += (small.width() * small.height()) as usize;
        small.write_to(&mut png, image::ImageFormat::Png).map_err(|e| format!("A picture can't be saved: {e}"))?;
        f.start(TEXTURE, &format!("picture_{i}"));
        f.number(png.get_ref().len() as u32);
        f.bytes.extend(png.into_inner());
    }

    if c.stretchy { return stretchy(f, c, &skeleton, scale, low.y, groups, &colors); }

    // for each part: its solid lists, and its lists with holes in them
    let mut lists: Vec<[Vec<String>; 2]> = vec![Default::default(); COUNT];
    for (n, ((part, look), triangles)) in groups.iter().enumerate() {
        let (corners, list) = (format!("part_{part}_{n}_corners"), format!("part_{part}_{n}"));
        let (turn, joint) = frames[*part];
        f.start(VERTICES, &corners);
        f.number(triangles.len() as u32 * 3);
        for t in triangles {
            let whole = steps(t);
            for c in t { f.corner(c, whole, turn, joint, scale, 0)?; }
        }
        f.list(&list, &commands(look, colors.binary_search(&look.color).expect("listed"), draw(&corners, triangles.len())));
        lists[*part][look.see_through as usize].push(list);
    }
    let mut whole: Vec<[Option<String>; 2]> = vec![[None, None]; COUNT];
    for (part, kinds) in lists.iter().enumerate() {
        for (kind, names) in kinds.iter().enumerate().filter(|(_, n)| !n.is_empty()) {
            let name = format!("part_{part}_{}", ["solid", "holes"][kind]);
            let mut all: Vec<_> = names.iter().map(|n| (0xDE000000, Pointer(n.clone(), 0))).collect();
            all.push((0xDF000000, Number(0)));
            f.list(&name, &all);
            whole[part][kind] = Some(name);
        }
    }

    let geo = layout(&skeleton, scale, (skeleton.joints[HIPS].y - low.y) * scale - HIP_HEIGHT, &whole, &[None, None]);
    f.end(&geo)
}

/// Pictures repeat, so whole steps can go: the numbers have to stay small.
fn steps(t: &[Corner; 3]) -> glam::Vec2 { t.iter().map(|c| c.uv).reduce(|a, b| a.min(b)).expect("three").floor() }

/// Bones only remember where they are. All of the skin is drawn after them, and each corner is placed by the bones it follows.
fn stretchy(mut f: File, c: &Canvas, skeleton: &Skeleton, scale: f32, low: f32, groups: BTreeMap<(usize, Look), Vec<[Corner; 3]>>, colors: &[[u8; 3]]) -> Result<Vec<u8>, String> {
    let (frames, follows) = (skeleton.frames(), c.follows());
    let mut looks: BTreeMap<Look, Vec<[Corner; 3]>> = BTreeMap::new();
    for ((_, look), t) in groups { looks.entry(look).or_default().extend(t); }
    let holes = looks.keys().any(|l| l.see_through);
    let solid = looks.keys().any(|l| !l.see_through);

    let mut skins: [Vec<String>; 2] = Default::default();
    for (n, (look, triangles)) in looks.iter().enumerate() {
        let (corners, list) = (format!("skin_{n}_corners"), format!("skin_{n}"));
        let (mut bytes, mut count, mut drawing) = (File::default(), 0u32, vec![]);
        for some in triangles.chunks(SKIN_BATCH) {
            let all: Vec<(&Corner, glam::Vec2)> = some.iter().flat_map(|t| t.iter().map(|c| (c, steps(t)))).collect();
            let mut placed = vec![0f32; all.len()];
            for (part, (turn, joint)) in frames.iter().enumerate() {
                let share = |i: usize| follows[all[i].0.point].iter().find(|f| f.0 == part).map(|f| f.1);
                let mut i = 0;
                let mut used = false;
                while i < all.len() {
                    if share(i).is_none() { i += 1; continue; }
                    let (first, from) = (i, count);
                    while let Some(s) = (i < all.len()).then(|| share(i)).flatten() {
                        placed[i] += s;
                        // the first bone puts the corner down, and each next one pulls it over by its share so far
                        let mix = if placed[i] == s { 0 } else { (s / placed[i] * 65535.).round().max(1.) as u16 };
                        bytes.corner(all[i].0, all[i].1, *turn, *joint, scale, mix)?;
                        (i, count) = (i + 1, count + 1);
                    }
                    if !std::mem::replace(&mut used, true) { drawing.push((0, Number(BONE_USE | part as u32))); }
                    drawing.push((0x01000000 | ((i - first) as u32) << 12 | (i as u32) << 1, Pointer(corners.clone(), from)));
                }
            }
            drawing.extend(three(some.len()));
        }
        f.start(VERTICES, &corners);
        f.number(count);
        f.bytes.extend(bytes.bytes);
        f.list(&list, &commands(look, colors.binary_search(&look.color).expect("listed"), drawing));
        skins[look.see_through as usize].push(list);
    }
    let skin = [0, 1].map(|kind| (!skins[kind].is_empty()).then(|| {
        let name = format!("skin_{}", ["solid", "holes"][kind]);
        let mut all: Vec<_> = skins[kind].iter().map(|n| (0xDE000000, Pointer(n.clone(), 0))).collect();
        all.push((0xDF000000, Number(0)));
        f.list(&name, &all);
        name
    }));
    // the game draws everything solid first, so each kind needs to be told anew
    let bones: Vec<[Option<String>; 2]> = (0..COUNT).map(|p| {
        let name = format!("bone_{p}");
        f.list(&name, &[(0, Number(BONE_KEEP | p as u32)), (0xDF000000, Number(0))]);
        [solid.then(|| name.clone()), holes.then_some(name)]
    }).collect();
    let geo = layout(skeleton, scale, (skeleton.joints[HIPS].y - low) * scale - HIP_HEIGHT, &bones, &skin);
    f.end(&geo)
}

/// Loads corners that belong to one bone, and draws them.
fn draw(corners: &str, triangles: usize) -> Vec<(u32, Value)> {
    let mut c = vec![];
    for first in (0..triangles).step_by(10) {
        let count = (triangles - first).min(10);
        c.push((0x01000000 | (count as u32 * 3) << 12 | (count as u32 * 3) << 1, Pointer(corners.into(), first as u32 * 3)));
        c.extend(three(count));
    }
    c
}

fn three(count: usize) -> impl Iterator<Item = (u32, Value)> {
    (0..count as u32).map(|t| t * 6).map(|v| (0x05000000 | v << 16 | (v + 2) << 8 | (v + 4), Number(0)))
}

fn commands(look: &Look, color: usize, drawing: Vec<(u32, Value)>) -> Vec<(u32, Value)> {
    let color = |part| Pointer(format!("color_{color}"), part);
    let mut c = vec![(0xE7000000, Number(0))];
    if look.double_sided { c.push((0xD9FFF9FF, Number(0))); }
    c.push(match (look.picture, look.see_through) {
        (None, _) => (0xFCFFFFFF, Number(0xFFFE793C)),
        (_, false) => (0xFC127E24, Number(0xFFFFF9FC)),
        (_, true) => (0xFC121824, Number(0xFF33FFFF)),
    });
    if let Some(i) = look.picture {
        c.extend([
            (0xFD100000, Pointer(format!("picture_{i}"), 0)),
            (0xF5100000, Number(0x07000000)),
            (0xF3000000, Number(0x077FF080)),
            (0xF5102000, Number(0x00014060)),
            (0xF2000000, Number(0x000FC07C)),
            (0xD7000002, Number(0xFFFFFFFF)),
        ]);
    }
    c.extend([(0xDB020000, Number(0x18)), (0xDC08060A, color(1)), (0xDC08090A, color(0))]);
    c.extend(drawing);
    c.push((0xE7000000, Number(0)));
    // leave things as Mario's own lists do
    if look.picture.is_some() { c.extend([(0xD7000000, Number(0xFFFFFFFF)), (0xFCFFFFFF, Number(0xFFFE793C))]); }
    if look.double_sided { c.push((0xD9FFFFFF, Number(0x400))); }
    c.push((0xDF000000, Number(0)));
    c
}

/// The tree of moving parts. The twenty animated ones must come in the order of Mario's animations.
struct Layout<'a> { out: Vec<Value>, skeleton: &'a Skeleton, scale: f32, lists: &'a [[Option<String>; 2]] }

const SOLID: u32 = 1;
const HOLES: u32 = 4;

impl Layout<'_> {
    fn command(&mut self, kind: u32, a: u32, b: i16) { self.out.push(Number(kind | a << 8 | (b as u16 as u32) << 16)); }
    fn pair(&mut self, a: i16, b: i16) { self.out.push(Number(a as u16 as u32 | (b as u16 as u32) << 16)); }
    fn inside(&mut self, what: impl FnOnce(&mut Self)) { self.command(4, 0, 0); what(self); self.command(5, 0, 0); }
    fn call(&mut self, function: u32, with: i16) { self.command(0x18, 0, with); self.out.push(Function(function)); }
    fn turned(&mut self, what: impl FnOnce(&mut Self)) { self.command(0x12, 0, 0); self.pair(0, 0); self.inside(what); }

    /// A bone. `drawn` is the part shown on it.
    fn bone(&mut self, at: Vec3, drawn: Option<usize>, what: impl FnOnce(&mut Self)) {
        let [x, y, z] = (at * self.scale).to_array().map(|v| v.round() as i16);
        self.command(0x13, SOLID, x);
        self.pair(y, z);
        let lists = self.lists;
        self.out.push(drawn.and_then(|p| lists[p][0].as_ref()).map_or(Number(0), |n| Pointer(n.clone(), 0)));
        self.inside(|l| {
            if let Some(n) = drawn.and_then(|p| lists[p][1].as_ref()) { l.show(HOLES, n); }
            what(l);
        });
    }

    fn show(&mut self, layer: u32, list: &str) { self.command(0x15, layer, 0); self.out.push(Pointer(list.into(), 0)); }

    fn part(&mut self, p: usize) {
        let lists = self.lists;
        for (layer, n) in [SOLID, HOLES].into_iter().zip(&lists[p]) { if let Some(n) = n { self.show(layer, n); } }
    }

    /// A hand or foot that grows when it hits something.
    fn growing(&mut self, p: usize, which: i16) {
        self.call(does::PUNCH_SIZE, which);
        self.command(0x1D, 0, 0);
        self.out.push(Number(65536));
        self.inside(|l| l.part(p));
    }

    fn arm(&mut self, top: usize, which: i16) {
        let s = self.skeleton;
        self.bone(s.offset(top), None, |l| l.bone(Vec3::ZERO, Some(top), |l| l.bone(s.offset(top + 1), Some(top + 1), |l| {
            l.bone(s.offset(top + 2), None, |l| {
                l.growing(top + 2, which);
                if which == 0 { // things are carried in the right hand
                    l.command(0x1C, 0, 0);
                    l.pair(0, 0);
                    l.out.push(Function(does::HOLD));
                }
            });
        })));
    }

    fn leg(&mut self, top: usize) {
        let s = self.skeleton;
        self.bone(s.offset(top), None, |l| l.bone(Vec3::ZERO, Some(top), |l| l.bone(s.offset(top + 1), Some(top + 1), |l| {
            if top == 12 { l.bone(s.offset(top + 2), None, |l| l.growing(top + 2, 2)); }
            else { l.bone(s.offset(top + 2), Some(top + 2), |_| {}); }
        })));
    }
}

fn layout(skeleton: &Skeleton, scale: f32, lift: f32, lists: &[[Option<String>; 2]], skin: &[Option<String>; 2]) -> Vec<Value> {
    debug_assert!(parts::is_foot(14) && parts::is_hand(8));
    let mut l = Layout { out: vec![], skeleton, scale, lists };
    l.command(0x16, 0, SHADOW);
    l.pair(0xB4, 100);
    l.inside(|l| {
        l.command(0x1D, 0, 0);
        l.out.push(Number(16384)); // Mario's model is drawn at a quarter of its size
        l.inside(|l| {
            l.call(does::MIRROR, 0);
            l.command(0x11, 0, 0);
            l.pair(lift.round() as i16, 0);
            l.inside(|l| l.bone(Vec3::ZERO, None, |l| l.bone(Vec3::ZERO, None, |l| {
                l.call(does::FOLLOW, 0);
                // the hips lean a bit, and the chest the rest, from the waist
                let [x, y, z] = (skeleton.offset(CHEST) * scale).to_array().map(|v| v.round() as i16);
                l.call(does::LEAN_HIPS, 0);
                l.turned(|l| {
                    l.part(HIPS);
                    l.command(0x11, 0, x);
                    l.pair(y, z);
                    l.inside(|l| {
                        l.call(does::LEAN_CHEST, 0);
                        l.turned(|l| l.bone(Vec3::ZERO, Some(CHEST), |l| {
                            l.bone(skeleton.offset(HEAD), None, |l| {
                                l.call(does::TURN_HEAD, 0);
                                l.turned(|l| l.part(HEAD));
                            });
                            l.arm(3, 1);
                            l.arm(6, 0);
                        }));
                    });
                });
                l.leg(9);
                l.leg(12);
            })));
            for (layer, n) in [SOLID, HOLES].into_iter().zip(skin) { if let Some(n) = n { l.show(layer, n); } }
            l.call(does::MIRROR, 1);
        });
    });
    l.command(1, 0, 0);
    l.out
}

/// One thing in a file, for checking what was written.
pub struct Item { pub kind: u8, pub name: String, pub bytes: Vec<u8>, pub values: Vec<u32>, pub links: Vec<(String, u32)> }

pub fn read(file: &[u8]) -> Option<Vec<Item>> {
    let data = miniz_oxide::inflate::decompress_to_vec_zlib_with_limit(file.strip_prefix(b"DYNOSBIN")?.get(8..)?, 64 << 20).ok()?;
    let mut rest = &data[..];
    fn take<'a>(rest: &mut &'a [u8], n: usize) -> Option<&'a [u8]> {
        let (a, b) = rest.split_at_checked(n)?;
        *rest = b;
        Some(a)
    }
    fn number(rest: &mut &[u8]) -> Option<u32> { Some(u32::from_le_bytes(take(rest, 4)?.try_into().ok()?)) }
    fn name(rest: &mut &[u8]) -> Option<String> { let n = take(rest, 1)?[0]; String::from_utf8(take(rest, n as usize)?.to_vec()).ok() }
    let mut out = vec![];
    while !rest.is_empty() {
        let kind = take(&mut rest, 1)?[0];
        let mut item = Item { kind, name: name(&mut rest)?, bytes: vec![], values: vec![], links: vec![] };
        if kind == LIGHTS { item.bytes = take(&mut rest, 24)?.to_vec(); out.push(item); continue; }
        let count = number(&mut rest)? as usize;
        match kind {
            TEXTURE => item.bytes = take(&mut rest, count)?.to_vec(),
            VERTICES => item.bytes = take(&mut rest, count * 16)?.to_vec(),
            LIST | GEO => for _ in 0..count {
                if kind == LIST { item.values.push(number(&mut rest)?); }
                let v = number(&mut rest)?;
                item.values.push(v);
                if v == FUNCTION { number(&mut rest)?; }
                if v == POINTER { let to = name(&mut rest)?; item.links.push((to, number(&mut rest)?)); }
            },
            _ => return None,
        }
        out.push(item);
    }
    Some(out)
}

/// Every corner in a file by part, as seen from its bone.
pub fn corners(items: &[Item]) -> Vec<(usize, Vec<Vec3>)> {
    items.iter().filter(|i| i.kind == VERTICES).map(|i| {
        let part = i.name.split('_').nth(1).and_then(|n| n.parse().ok()).unwrap_or(UNPAINTED as usize);
        (part, i.bytes.chunks_exact(16).map(|v| Vec3::from_array(std::array::from_fn(|a| i16::from_le_bytes([v[a * 2], v[a * 2 + 1]]) as f32))).collect())
    }).collect()
}

/// Draws the stretchy skin the way the game does, with each bone where `bones` says. Gives the triangles.
pub fn draw_skin(items: &[Item], bones: &[glam::Affine3A; COUNT]) -> Vec<[Vec3; 3]> {
    let mut out = vec![];
    for list in items.iter().filter(|i| i.kind == LIST && i.name.starts_with("skin_") && i.name[5..].parse::<usize>().is_ok()) {
        let (mut links, mut room, mut bone) = (list.links.iter(), [Vec3::NAN; 64], glam::Affine3A::IDENTITY);
        for c in list.values.chunks_exact(2) {
            let link = if c[1] == POINTER { links.next() } else { None };
            match c[0] >> 24 {
                0 if c[1] & !0xFF == BONE_USE => bone = bones[(c[1] & 0xFF) as usize],
                1 => {
                    let (name, first) = link.expect("corners");
                    let from = items.iter().find(|i| i.kind == VERTICES && i.name == *name).expect("there");
                    let (count, end) = ((c[0] >> 12 & 0xFF) as usize, (c[0] >> 1 & 0x7F) as usize);
                    for (i, v) in from.bytes.chunks_exact(16).skip(*first as usize).take(count).enumerate() {
                        let n = |a: usize| i16::from_le_bytes([v[a * 2], v[a * 2 + 1]]);
                        let at = bone.transform_point3(Vec3::new(n(0) as f32, n(1) as f32, n(2) as f32));
                        let mix = n(3) as u16 as f32 / 65535.;
                        let spot = &mut room[end - count + i];
                        *spot = if mix > 0. { spot.lerp(at, mix) } else { at };
                    }
                }
                5 => out.push([c[0] >> 16, c[0] >> 8, c[0]].map(|n| room[(n & 0xFF) as usize / 2])),
                _ => {}
            }
        }
    }
    out
}
