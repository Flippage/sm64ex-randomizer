//! Writes a painted model as a DynOS actor file, the kind the game loads as a character.
use crate::{fill::{self, Corner}, model::Model, paint::Canvas, parts::{self, CHEST, COUNT, HEAD, HIPS}, skeleton::Skeleton, REMOVED, UNPAINTED};
use glam::Vec3;
use std::collections::BTreeMap;

/// How tall Mario is, cap included, in the units his model is drawn in.
pub const HEIGHT: f32 = 600.;
/// How high Mario's hips are when he stands.
const HIP_HEIGHT: f32 = 189.;
const LARGEST_PICTURE: u32 = 512;
/// The round shadow that follows the player.
const SHADOW: i16 = 99;

const FUNCTION: u32 = 0x434E5546;
const POINTER: u32 = 0x52544E50;
const LIGHTS: u8 = 1;
const TEXTURE: u8 = 2;
const VERTICES: u8 = 3;
const LIST: u8 = 4;
const GEO: u8 = 5;

/// Functions of the game that a model can ask for, by their number.
mod does {
    pub const TILT_CHEST: u32 = 3;
    pub const TURN_HEAD: u32 = 4;
    pub const PUNCH_SIZE: u32 = 6;
    pub const HOLD: u32 = 10;
    pub const MIRROR: u32 = 12;
    pub const FOLLOW: u32 = 37;
}

enum Value { Number(u32), Function(u32), Pointer(String, u32) }
use Value::*;

#[derive(Default)]
struct File(Vec<u8>);

impl File {
    fn number(&mut self, n: u32) { self.0.extend(n.to_le_bytes()); }
    fn name(&mut self, s: &str) { self.0.push(s.len() as u8); self.0.extend(s.bytes()); }
    fn start(&mut self, kind: u8, name: &str) { self.0.push(kind); self.name(name); }
    fn value(&mut self, v: &Value) {
        match v {
            Number(n) => self.number(*n),
            Function(n) => { self.number(FUNCTION); self.number(*n); }
            Pointer(name, part) => { self.number(POINTER); self.name(name); self.number(*part); }
        }
    }
    fn list(&mut self, name: &str, commands: &[(u32, Value)]) {
        self.start(LIST, name);
        self.number(commands.len() as u32);
        for (first, second) in commands { self.number(*first); self.value(second); }
    }
}

/// Triangles that are drawn the same way.
#[derive(Clone, PartialEq, Eq, PartialOrd, Ord)]
struct Look { see_through: bool, picture: Option<usize>, color: [u8; 3], double_sided: bool }

fn look(m: &Model, t: usize, see_through: &[bool]) -> Look {
    let index = m.material[t] as usize;
    let material = &m.materials[index];
    let tint = m.triangles[t].iter().map(|c| m.tint[*c as usize]).sum::<Vec3>() / 3.;
    // steps of 8, so slightly different tints share a list
    let color = std::array::from_fn(|i| {
        let c = (material.color[i] as f32 * tint[i]).clamp(0., 255.);
        if tint == Vec3::ONE { c as u8 } else { ((c / 8.).round() * 8.).min(255.) as u8 }
    });
    Look { see_through: see_through[index], picture: material.picture.is_some().then_some(index), color, double_sided: material.double_sided }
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
    let skeleton = Skeleton::new(c.joints());
    let frames = skeleton.frames();
    let see_through: Vec<bool> = m.materials.iter().map(|m| m.picture.as_ref().is_some_and(|p| p.pixels().any(|p| p[3] < 200))).collect();

    let mut groups: BTreeMap<(usize, Look), Vec<[Corner; 3]>> = BTreeMap::new();
    for t in (0..m.triangles.len()).filter(|t| c.paint[*t] != REMOVED) {
        let corners = m.triangles[t].map(|c| c as usize).map(|c| Corner { at: m.points[c], normal: m.normals[c], uv: m.uv[c] });
        groups.entry((c.paint[t] as usize, look(m, t, &see_through))).or_default().push(corners);
    }
    if c.fill_gaps {
        for (t, corners) in fill::ends(c, &skeleton) { groups.entry((c.paint[t] as usize, look(m, t, &see_through))).or_default().push(corners); }
    }

    let mut f = File::default();
    let mut colors: Vec<[u8; 3]> = groups.keys().map(|k| k.1.color).collect();
    colors.sort();
    colors.dedup();
    for (i, [r, g, b]) in colors.iter().enumerate() {
        f.start(LIGHTS, &format!("color_{i}"));
        let shade = [r / 2, g / 2, b / 2, 0];
        for four in [shade, shade, [*r, *g, *b, 0], [*r, *g, *b, 0], [0x28, 0x28, 0x28, 0], [0; 4]] { f.0.extend(four); }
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
        small.write_to(&mut png, image::ImageFormat::Png).map_err(|e| format!("A picture can't be saved: {e}"))?;
        f.start(TEXTURE, &format!("picture_{i}"));
        f.number(png.get_ref().len() as u32);
        f.0.extend(png.into_inner());
    }

    // for each part: its solid lists, and its lists with holes in them
    let mut lists: Vec<[Vec<String>; 2]> = vec![Default::default(); COUNT];
    for (n, ((part, look), triangles)) in groups.iter().enumerate() {
        let (corners, list) = (format!("part_{part}_{n}_corners"), format!("part_{part}_{n}"));
        let (turn, joint) = frames[*part];
        f.start(VERTICES, &corners);
        f.number(triangles.len() as u32 * 3);
        for t in triangles {
            // pictures repeat, so whole steps can go: the numbers have to stay small
            let whole = t.iter().map(|c| c.uv).reduce(|a, b| a.min(b)).expect("three").floor();
            for c in t {
                let p = turn.transpose() * (c.at - joint) * scale;
                if p.abs().max_element() > 32000. { return Err("A joint is too far from its part.".into()); }
                for v in p.to_array() { f.0.extend((v.round() as i16).to_le_bytes()); }
                f.0.extend([0; 2]);
                // the game counts pictures as 64 by 32, and adds half a dot of its own
                let uv = (c.uv - whole) * glam::vec2(64., 32.) * 32. - 16.;
                for v in uv.to_array() { f.0.extend((v.round().clamp(-32768., 32767.) as i16).to_le_bytes()); }
                let n = (turn.transpose() * c.normal).normalize_or(Vec3::X) * 127.;
                f.0.extend(n.to_array().map(|v| v.round() as i8 as u8));
                f.0.push(255);
            }
        }
        f.list(&list, &commands(look, &corners, triangles.len(), colors.binary_search(&look.color).expect("listed")));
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

    let geo = layout(&skeleton, scale, (skeleton.joints[HIPS].y - low.y) * scale - HIP_HEIGHT, &whole);
    f.start(GEO, "character_geo");
    f.number(geo.len() as u32);
    for v in &geo { f.value(v); }

    let mut out = b"DYNOSBIN".to_vec();
    out.extend((f.0.len() as u64).to_le_bytes());
    out.extend(miniz_oxide::deflate::compress_to_vec_zlib(&f.0, 8));
    if out.len() >= 16 << 20 || f.0.len() > 64 << 20 { return Err("This model is too big for the game. Use smaller pictures or fewer triangles.".into()); }
    Ok(out)
}

fn commands(look: &Look, corners: &str, triangles: usize, color: usize) -> Vec<(u32, Value)> {
    let color = |part| Pointer(format!("color_{color}"), part);
    let mut c = vec![(0xE7000000, Number(0))];
    if look.double_sided { c.push((0xD9FFFBFF, Number(0))); }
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
    for first in (0..triangles).step_by(10) {
        let count = (triangles - first).min(10) as u32;
        c.push((0x01000000 | (count * 3) << 12 | (count * 3) << 1, Pointer(corners.into(), first as u32 * 3)));
        c.extend((0..count).map(|t| t * 6).map(|v| (0x05000000 | v << 16 | (v + 2) << 8 | (v + 4), Number(0))));
    }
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

fn layout(skeleton: &Skeleton, scale: f32, lift: f32, lists: &[[Option<String>; 2]]) -> Vec<Value> {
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
            l.inside(|l| l.bone(Vec3::ZERO, None, |l| l.bone(Vec3::ZERO, Some(HIPS), |l| {
                l.call(does::FOLLOW, 0);
                l.call(does::TILT_CHEST, 0);
                l.turned(|l| l.bone(skeleton.offset(CHEST), Some(CHEST), |l| {
                    l.bone(skeleton.offset(HEAD), None, |l| {
                        l.call(does::TURN_HEAD, 0);
                        l.turned(|l| l.part(HEAD));
                    });
                    l.arm(3, 1);
                    l.arm(6, 0);
                }));
                l.leg(9);
                l.leg(12);
            })));
            l.call(does::MIRROR, 1);
        });
    });
    l.command(1, 0, 0);
    l.out
}

/// One thing in a file, for checking what was written.
pub struct Item { pub kind: u8, pub name: String, pub bytes: Vec<u8>, pub values: Vec<u32> }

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
        let mut item = Item { kind, name: name(&mut rest)?, bytes: vec![], values: vec![] };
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
                if v == POINTER { name(&mut rest)?; number(&mut rest)?; }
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
