//! Opens COLLADA (.dae) files, with their skeleton. Like the other kinds, it only reads pictures next to the file.
use crate::{bones::{self, Bone}, model::{beside, Material, Model, Raw, MOST_NODES, MOST_TRIANGLES}, parts::{COUNT, HEAD}, UNPAINTED};
use glam::{Mat4, Vec2, Vec3};
use std::{collections::{HashMap, HashSet}, path::Path};
use xml::reader::{EventReader, XmlEvent};

const BAD: &str = "This .dae file can't be read. Try exporting it again.";

#[derive(Default)]
struct Node { name: String, tags: HashMap<String, String>, text: String, inside: Vec<Node> }

impl Node {
    fn tag(&self, name: &str) -> &str { self.tags.get(name).map_or("", |s| s) }
    fn all<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a Node> { self.inside.iter().filter(move |n| n.name == name) }
    fn get(&self, name: &str) -> Option<&Node> { self.inside.iter().find(|n| n.name == name) }
    /// The first one anywhere below.
    fn find(&self, name: &str) -> Option<&Node> { self.inside.iter().find_map(|n| if n.name == name { Some(n) } else { n.find(name) }) }
    fn numbers<T: std::str::FromStr>(&self) -> Option<Vec<T>> { self.text.split_ascii_whitespace().map(|w| w.parse().ok()).collect() }
}

fn read(text: &str) -> Option<Node> {
    if text.contains("<!DOCTYPE") || text.contains("<!ENTITY") { return None; }
    let mut open = vec![Node::default()];
    for event in EventReader::from_str(text) {
        match event.ok()? {
            XmlEvent::StartElement { name, attributes, .. } => {
                if open.len() > 500 { return None; }
                open.push(Node { name: name.local_name, tags: attributes.into_iter().map(|a| (a.name.local_name, a.value)).collect(), ..Default::default() });
            }
            XmlEvent::EndElement { .. } => { let n = open.pop()?; open.last_mut()?.inside.push(n); }
            XmlEvent::Characters(s) | XmlEvent::CData(s) => open.last_mut()?.text.push_str(&s),
            _ => {}
        }
    }
    open.pop()?.inside.into_iter().find(|n| n.name == "COLLADA")
}

type Ids<'a> = HashMap<&'a str, &'a Node>;

fn list<'a>(n: &'a Node, ids: &mut Ids<'a>) {
    if let Some(id) = n.tags.get("id") { ids.entry(id).or_insert(n); }
    for i in &n.inside { list(i, ids); }
}

fn follow<'a>(ids: &Ids<'a>, link: &str) -> Option<&'a Node> { ids.get(link.strip_prefix('#')?).copied() }

fn matrix(n: &[f32]) -> Option<Mat4> { Some(Mat4::from_cols_array(n.get(..16)?.try_into().ok()?).transpose()) }

fn place(n: &Node) -> Mat4 {
    n.inside.iter().fold(Mat4::IDENTITY, |m, step| {
        let v: Vec<f32> = match step.name.as_str() { "translate" | "rotate" | "scale" | "matrix" => step.numbers().unwrap_or_default(), _ => return m };
        m * match (step.name.as_str(), &v[..]) {
            ("translate", [x, y, z]) => Mat4::from_translation(Vec3::new(*x, *y, *z)),
            ("scale", [x, y, z]) => Mat4::from_scale(Vec3::new(*x, *y, *z)),
            ("rotate", [x, y, z, angle]) => Vec3::new(*x, *y, *z).try_normalize().map_or(Mat4::IDENTITY, |a| Mat4::from_axis_angle(a, angle.to_radians())),
            ("matrix", v) => matrix(v).unwrap_or(Mat4::IDENTITY),
            _ => Mat4::IDENTITY,
        }
    })
}

/// Shapes and bones where they are in the scene.
#[derive(Default)]
struct Scene<'a> { shapes: Vec<(&'a Node, Mat4)>, bones: Vec<Bone>, known: HashMap<&'a str, usize>, nodes: usize }

impl<'a> Scene<'a> {
    fn add(&mut self, n: &'a Node, above: Mat4, bone: Option<usize>, ids: &Ids<'a>, depth: usize) {
        self.nodes += 1; // a node can be in many places, and each of them holds others
        if depth > 500 || self.nodes > MOST_NODES || self.shapes.len() + self.bones.len() > 10_000 { return; }
        let here = above * place(n);
        let mut bone = bone;
        if n.tag("type") == "JOINT" {
            let name = ["name", "sid", "id"].into_iter().map(|t| n.tag(t)).find(|s| !s.is_empty()).unwrap_or("");
            self.bones.push(Bone { name: name.into(), above: bone, at: here.w_axis.truncate() });
            bone = Some(self.bones.len() - 1);
            for t in ["sid", "id", "name"] { if let Some(s) = n.tags.get(t) { self.known.entry(s).or_insert(self.bones.len() - 1); } }
        }
        self.shapes.extend(n.inside.iter().filter(|i| i.name == "instance_geometry" || i.name == "instance_controller").map(|i| (i, here)));
        for i in n.all("node") { self.add(i, here, bone, ids, depth + 1); }
        for i in n.all("instance_node") { if let Some(i) = follow(ids, i.tag("url")) { self.add(i, here, bone, ids, depth + 1); } }
    }
}

/// How much each corner follows each part.
/// `pull` is the middle of the bones that each corner follows.
/// `load` is how much follows each bone.
struct Skin { rest: Mat4, follows: Vec<[f32; COUNT]>, pull: Vec<Option<Vec3>>, load: Vec<f32> }

impl Skin {
    /// How far the shape is from its bones.
    fn off(&self, points: &[Vec3], put: Mat4) -> f32 { points.iter().zip(&self.pull).filter_map(|(p, to)| Some(put.transform_point3(*p).distance((*to)?))).sum() }
}

fn points_of(shape: &Node, ids: &Ids) -> Option<Vec<Vec3>> {
    let vertices = follow(ids, shape.all("input").find(|i| i.tag("semantic") == "VERTEX")?.tag("source"))?;
    let all: Vec<f32> = follow(ids, vertices.all("input").find(|i| i.tag("semantic") == "POSITION")?.tag("source"))?.get("float_array")?.numbers()?;
    Some(all.chunks_exact(3).map(Vec3::from_slice).collect())
}

fn faces(mesh: &Node) -> impl Iterator<Item = &Node> { mesh.inside.iter().filter(|n| matches!(n.name.as_str(), "triangles" | "polylist")) }

fn numbers_of<'a>(source: Option<&'a Node>, kind: &str) -> Option<Vec<&'a str>> { Some(source?.get(kind)?.text.split_ascii_whitespace().collect()) }

fn input<'a>(n: &Node, what: &str, ids: &Ids<'a>) -> Option<(Option<&'a Node>, usize)> {
    n.all("input").find(|i| i.tag("semantic") == what).map(|i| (follow(ids, i.tag("source")), i.tag("offset").parse().unwrap_or(0)))
}

fn bones_of(list: &Node, ids: &Ids, scene: &Scene) -> Option<Vec<Option<usize>>> {
    let (joints, _) = input(list, "JOINT", ids)?;
    let names = numbers_of(joints, "Name_array").or_else(|| numbers_of(joints, "IDREF_array"))?;
    Some(names.iter().map(|n| scene.known.get(n).copied()).collect())
}

/// Puts the bones where they were when the skin was put on.
fn rest(s: &Node, ids: &Ids, scene: &mut Scene) -> Option<()> {
    let list = s.get("joints")?;
    let all: Vec<f32> = input(list, "INV_BIND_MATRIX", ids)?.0?.get("float_array")?.numbers()?;
    // one that has them all in the middle doesn't know
    if all.len() > 16 && all.chunks_exact(16).all(|m| matrix(m) == Some(Mat4::IDENTITY)) { return None; }
    for (b, m) in bones_of(list, ids, scene)?.iter().zip(all.chunks_exact(16)) {
        if let (Some(b), Some(m)) = (b, matrix(m).filter(|m| m.determinant().abs() > 1e-12)) { scene.bones[*b].at = m.inverse().w_axis.truncate(); }
    }
    Some(())
}

fn skin(s: &Node, ids: &Ids, scene: &Scene, parts: &[Option<usize>]) -> Option<Skin> {
    let rest = s.get("bind_shape_matrix").and_then(|m| matrix(&m.numbers::<f32>()?)).unwrap_or(Mat4::IDENTITY);
    let weights = s.get("vertex_weights")?;
    let ((_, joint_at), (amounts, amount_at)) = (input(weights, "JOINT", ids)?, input(weights, "WEIGHT", ids)?);
    let bones = bones_of(weights, ids, scene)?;
    let amounts: Vec<f32> = amounts?.get("float_array")?.numbers()?;
    let step = weights.all("input").filter_map(|i| i.tag("offset").parse::<usize>().ok()).max()?.min(100) + 1;
    let order: Vec<i64> = weights.get("v")?.numbers()?;
    let mut pairs = order.chunks_exact(step);
    let mut load = vec![0.; scene.bones.len()];
    let (follows, pull) = weights.get("vcount")?.numbers::<usize>()?.into_iter().map(|count| {
        let mut f = [0.; COUNT];
        let mut sum = Vec3::ZERO.extend(0.);
        for _ in 0..count {
            let Some(pair) = pairs.next() else { break };
            let bone = usize::try_from(pair[joint_at.min(step - 1)]).ok().and_then(|j| *bones.get(j)?);
            let part = bone.and_then(|b| parts.get(b).copied().flatten());
            let amount = usize::try_from(pair[amount_at.min(step - 1)]).ok().and_then(|a| amounts.get(a)).copied();
            if let (Some(p), Some(a)) = (part, amount) { f[p] += a; }
            if let (Some(b), Some(a)) = (bone, amount) { load[b] += a; sum += scene.bones[b].at.extend(1.) * a; }
        }
        (f, (sum.w > 0.01).then(|| sum.truncate() / sum.w))
    }).unzip();
    Some(Skin { rest, follows, pull, load })
}

/// The picture or color of a material. The way there is long: material, effect, sampler, surface, image.
fn look(material: &Node, ids: &Ids, path: &Path) -> Option<Material> {
    let effect = follow(ids, material.get("instance_effect")?.tag("url"))?;
    let params: HashMap<&str, &Node> = effect.get("profile_COMMON")?.all("newparam").map(|p| (p.tag("sid"), p)).collect();
    let shine = effect.find("technique")?;
    let double_sided = effect.find("double_sided").is_some_and(|d| d.text.trim() == "1");
    let base = shine.find("diffuse").or_else(|| shine.find("emission"))?;
    if let Some(c) = base.get("color").and_then(|c| c.numbers::<f32>()).filter(|c| c.len() >= 3) {
        return Some(Material { double_sided, ..Material::plain(std::array::from_fn(|i| (c[i].clamp(0., 1.) * 255.).round() as u8)) });
    }
    let mut name = base.get("texture")?.tag("texture");
    for _ in 0..3 {
        let Some(p) = params.get(name) else { break };
        name = p.find("source").or_else(|| p.find("init_from"))?.text.trim();
        if let Some(i) = p.find("instance_image") { name = i.tag("url").trim_start_matches('#'); }
    }
    let from = ids.get(name)?.find("init_from")?;
    let file = from.find("ref").unwrap_or(from).text.trim().trim_start_matches("./").replace("%20", " ");
    let picture = beside(path, &file).and_then(|p| image::open(p).ok()).map(|p| p.to_rgba8()).map(|mut p| {
        let solid = shine.find("transparent").is_some_and(|t| t.tag("opaque") == "A_ONE" && t.get("color").and_then(|c| c.numbers::<f32>()).is_some_and(|c| c.get(3) == Some(&1.)));
        if solid { p.pixels_mut().for_each(|p| p[3] = 255); }
        p
    });
    let color = if picture.is_some() { [255; 3] } else { [200; 3] };
    Some(Material { color, picture, double_sided })
}

/// Corners of one shape: where it is in the file's list of points, its picture place and its direction.
struct Corner { point: usize, uv: Vec2, normal: Option<Vec3> }

fn triangles(shape: &Node, ids: &Ids) -> Option<Vec<[Corner; 3]>> {
    struct Input { at: usize, values: Vec<f32>, step: usize }
    fn value(i: &Input, n: usize) -> Option<&[f32]> { let from = n.checked_mul(i.step)?; i.values.get(from..from.checked_add(i.step)?) }
    let input = |semantic: &str, from: &[&Node]| -> Option<Input> {
        let i = from.iter().flat_map(|n| n.all("input")).find(|i| i.tag("semantic") == semantic)?;
        let source = follow(ids, i.tag("source"))?;
        let step = source.find("accessor").and_then(|a| a.tag("stride").parse().ok()).unwrap_or(1).clamp(1, 64);
        Some(Input { at: i.tag("offset").parse().unwrap_or(0), values: source.get("float_array")?.numbers()?, step })
    };
    let step = shape.all("input").filter_map(|i| i.tag("offset").parse::<usize>().ok()).max()?.min(100) + 1;
    let point_at: usize = shape.all("input").find(|i| i.tag("semantic") == "VERTEX")?.tag("offset").parse().ok()?;
    let points = follow(ids, shape.all("input").find(|i| i.tag("semantic") == "VERTEX")?.tag("source"))?;
    let (uv, normal) = (input("TEXCOORD", &[shape]), input("NORMAL", &[shape]));
    let (shared_uv, shared) = (input("TEXCOORD", &[points]), input("NORMAL", &[points]));
    let order: Vec<usize> = shape.all("p").filter_map(|p| p.numbers::<usize>()).flatten().collect();
    let corner = |c: usize| -> Option<Corner> {
        let c = order.get(c.checked_mul(step)?..)?.get(..step)?;
        let point = *c.get(point_at)?;
        let three = |v: &[f32]| (v.len() >= 3).then(|| Vec3::new(v[0], v[1], v[2]));
        Some(Corner {
            point,
            uv: uv.as_ref().and_then(|i| value(i, *c.get(i.at)?)).or_else(|| shared_uv.as_ref().and_then(|i| value(i, point))).filter(|v| v.len() >= 2).map_or(Vec2::ZERO, |v| Vec2::new(v[0], 1. - v[1])),
            normal: normal.as_ref().and_then(|i| three(value(i, *c.get(i.at)?)?)).or_else(|| shared.as_ref().and_then(|i| three(value(i, point)?))),
        })
    };
    let counts: Vec<usize> = match shape.get("vcount") { Some(v) => v.numbers()?, None => vec![3; order.len() / step / 3] };
    let (mut out, mut at) = (vec![], 0usize);
    for count in counts {
        for i in 2..count.min(1000) { if let (Some(a), Some(b), Some(c)) = (corner(at), corner(at + i - 1), corner(at + i)) { out.push([a, b, c]); } }
        at = at.saturating_add(count);
    }
    Some(out)
}

/// Directions for a shape that has none: smooth, except over sharp edges.
fn smooth(points: &[Vec3], triangles: &[[Corner; 3]]) -> Vec<[Vec3; 3]> {
    let flat: Vec<Vec3> = triangles.iter().map(|t| { let [a, b, c] = [0, 1, 2].map(|i| points[t[i].point]); (b - a).cross(c - a) }).collect();
    let key = |p: usize| points[p].to_array().map(f32::to_bits);
    let mut around: HashMap<_, Vec<usize>> = HashMap::new();
    for (i, t) in triangles.iter().enumerate() { for c in t { around.entry(key(c.point)).or_default().push(i); } }
    triangles.iter().enumerate().map(|(i, t)| {
        let own = flat[i].normalize_or(Vec3::Y);
        [0, 1, 2].map(|c| around[&key(t[c].point)].iter().map(|o| flat[*o]).filter(|n| n.normalize_or_zero().dot(own) > 0.3).sum::<Vec3>().normalize_or(own))
    }).collect()
}

pub fn open(path: &Path) -> Result<Model, String> {
    let text = std::fs::read_to_string(path).map_err(|e| if e.kind() == std::io::ErrorKind::InvalidData { BAD.into() } else { format!("This file can't be opened: {e}") })?;
    let root = read(&text).ok_or(BAD)?;
    let mut ids = HashMap::new();
    list(&root, &mut ids);
    let mut scene = Scene::default();
    let shown = root.get("scene").and_then(|s| follow(&ids, s.get("instance_visual_scene")?.tag("url"))).or_else(|| root.find("visual_scene")).ok_or(BAD)?;
    for n in shown.all("node") { scene.add(n, Mat4::IDENTITY, None, &ids, 0); }
    if scene.nodes > MOST_NODES { return Err(BAD.into()); }
    let shapes = std::mem::take(&mut scene.shapes);
    for s in shapes.iter().filter_map(|(i, _)| follow(&ids, i.tag("url"))?.get("skin")) { rest(s, &ids, &mut scene); }
    let parts = bones::parts(&scene.bones);
    let shapes: Vec<_> = shapes.into_iter().filter_map(|(instance, here)| {
        let target = follow(&ids, instance.tag("url"))?;
        let skin_node = target.get("skin");
        let mesh = match skin_node { Some(s) => follow(&ids, s.tag("source")), None => Some(target) }?.get("mesh")?;
        Some((instance, here, skin_node.and_then(|s| skin(s, &ids, &scene, &parts)), mesh))
    }).collect();
    let mut load = vec![0.; scene.bones.len()];
    for s in shapes.iter().filter_map(|s| s.2.as_ref()) { for (l, s) in load.iter_mut().zip(&s.load) { *l += s; } }
    let up = match root.get("asset").and_then(|a| a.get("up_axis")).map(|u| u.text.trim()) {
        Some("Z_UP") => Mat4::from_rotation_x(-std::f32::consts::FRAC_PI_2),
        Some("X_UP") => Mat4::from_rotation_z(std::f32::consts::FRAC_PI_2),
        _ => Mat4::IDENTITY,
    };
    // Some files say the wrong thing: the head isn't level with the feet.
    let known = bones::joints(&scene.bones, &parts, &load);
    let up = match (known[HEAD], known[11], known[14]) {
        (Some(head), Some(l), Some(r)) => {
            let body = head - (l + r) / 2.;
            let stands = |up: &Mat4| up.transform_vector3(body).y > body.length() * 0.7;
            [up, Mat4::IDENTITY, Mat4::from_rotation_x(-std::f32::consts::FRAC_PI_2)].into_iter().find(stands).unwrap_or(up)
        }
        _ => up,
    };

    let (mut raw, mut materials, mut numbers) = (Raw::default(), vec![Material::plain([200; 3])], HashMap::new());
    let (mut seen, mut looked_at) = (HashSet::new(), 0);
    // The place of a skin's node shouldn't count, but in some files the body only fits its bones with it.
    let (mut still, mut moved) = (0., 0.);
    for (_, here, worn, mesh) in &shapes {
        let (Some(w), Some(points)) = (worn, faces(mesh).next().and_then(|f| points_of(f, &ids))) else { continue };
        still += w.off(&points, w.rest);
        moved += w.off(&points, *here * w.rest);
    }
    let with_node = moved < still * 0.5;
    for (instance, here, worn, mesh) in shapes {
        let put = up * match &worn { Some(w) if with_node => here * w.rest, Some(w) => w.rest, None => here };
        let tilt = put.inverse().transpose();
        let targets: HashMap<&str, &str> = instance.find("bind_material").and_then(|b| b.find("technique_common")).into_iter()
            .flat_map(|t| t.all("instance_material")).map(|i| (i.tag("symbol"), i.tag("target"))).collect();
        for shape in faces(mesh) {
            let points: Vec<Vec3> = points_of(shape, &ids).ok_or(BAD)?.into_iter().map(|p| put.transform_point3(p)).collect();
            let mut triangles = triangles(shape, &ids).ok_or(BAD)?;
            triangles.retain(|t| t.iter().all(|c| c.point < points.len()));
            looked_at += triangles.len();
            if looked_at > 20 * MOST_TRIANGLES { return Err(BAD.into()); }
            if put.determinant() < 0. { for t in &mut triangles { t.swap(1, 2); } }
            let name = targets.get(shape.tag("material")).copied().unwrap_or("");
            let material = *numbers.entry(name).or_insert_with(|| match follow(&ids, name).and_then(|m| look(m, &ids, path)) {
                Some(m) => { materials.push(m); materials.len() as u32 - 1 }
                None => 0,
            });
            // the same triangle again, looking the same, is a leftover of a trick the first game did
            let same = materials.iter().position(|m| m.color == materials[material as usize].color && m.picture == materials[material as usize].picture);
            let step = points.iter().map(|p| p.abs().max_element()).fold(1e-6, f32::max) * 1e-4;
            let rough = |c: &Corner| ((points[c.point] / step).round().as_ivec3(), (c.uv * 1e4).round().as_ivec2());
            triangles.retain(|t| seen.insert((same, t.each_ref().map(rough))));
            let normals = smooth(&points, &triangles);
            let hints: Vec<u8> = triangles.iter().map(|t| {
                let Some(worn) = &worn else { return UNPAINTED };
                let mut sum = [0.; COUNT];
                for f in t.iter().filter_map(|c| worn.follows.get(c.point)) { for (s, f) in sum.iter_mut().zip(f) { *s += f; } }
                (0..COUNT).filter(|p| sum[*p] > 0.).max_by(|a, b| sum[*a].total_cmp(&sum[*b])).map_or(UNPAINTED, |p| p as u8)
            }).collect();
            let corners: Vec<&Corner> = triangles.iter().flatten().collect();
            let count = corners.len() as u32;
            raw.follows.extend(corners.iter().map(|c| worn.as_ref().and_then(|w| w.follows.get(c.point)).copied().unwrap_or([0.; COUNT])));
            raw.add_painted(corners.iter().map(|c| points[c.point]).collect(),
                corners.iter().zip(normals.iter().flatten()).map(|(c, n)| c.normal.map_or(*n, |n| tilt.transform_vector3(n).normalize_or(Vec3::Y))).collect(),
                corners.iter().map(|c| c.uv).collect(), vec![], &(0..count / 3).map(|t| [t * 3, t * 3 + 1, t * 3 + 2]).collect::<Vec<_>>(), material, &hints);
        }
    }
    let joints = bones::joints(&scene.bones, &parts, &load).map(|j| j.map(|j| up.transform_point3(j)).filter(|j| j.is_finite()));
    let mut m = raw.finish(materials)?;
    m.joints = joints;
    m.bones = scene.bones.iter().map(|b| up.transform_point3(b.at)).filter(|b| b.is_finite()).collect();
    Ok(m)
}
