//! Opens .glb and .obj files, and .dae with `dae`. They may come from strangers, so nothing outside the file's own folder is read.
use crate::{parts::COUNT, UNPAINTED};
use glam::{Mat4, Vec2, Vec3};
use std::{collections::HashMap, path::Path};

pub(crate) const MOST_TRIANGLES: usize = 60_000;
/// Parts of parts can hold each other, so a small file can ask for endlessly many.
pub(crate) const MOST_NODES: usize = 100_000;

#[derive(Clone)]
pub struct Material { pub color: [u8; 3], pub picture: Option<image::RgbaImage>, pub double_sided: bool }

impl Material {
    pub fn plain(color: [u8; 3]) -> Self { Self { color, picture: None, double_sided: false } }
}

pub struct Model {
    pub points: Vec<Vec3>,
    pub normals: Vec<Vec3>,
    pub uv: Vec<Vec2>,
    /// Paint baked into the corners, multiplied with the material's color.
    pub tint: Vec<Vec3>,
    pub triangles: Vec<[u32; 3]>,
    pub material: Vec<u32>,
    pub materials: Vec<Material>,
    /// Corners in the same place share a number, even when the file keeps them apart.
    pub weld: Vec<u32>,
    /// Triangles that were removed. They don't count for anything, unless `show_gone` lets the mouse find them.
    pub gone: Vec<bool>,
    pub show_gone: bool,
    /// The part of each triangle and the joints, when the model's own skeleton tells.
    pub hints: Vec<u8>,
    pub joints: [Option<Vec3>; COUNT],
    /// Where all bones of that skeleton are.
    pub bones: Vec<Vec3>,
    /// How much each corner follows each part, when the model's own skeleton tells.
    pub follows: Vec<[f32; COUNT]>,
    /// Which object of the file each triangle comes from.
    pub object: Vec<u32>,
}

#[derive(Default)]
pub(crate) struct Raw { points: Vec<Vec3>, normals: Vec<Vec3>, uv: Vec<Vec2>, tint: Vec<Vec3>, triangles: Vec<[u32; 3]>, material: Vec<u32>, hints: Vec<u8>, pub(crate) follows: Vec<[f32; COUNT]>, object: Vec<u32>, objects: u32 }

impl Raw {
    fn add(&mut self, points: Vec<Vec3>, normals: Vec<Vec3>, uv: Vec<Vec2>, tint: Vec<Vec3>, triangles: &[[u32; 3]], material: u32) {
        self.add_painted(points, normals, uv, tint, triangles, material, &[]);
    }

    /// Adds one piece. Pieces without normals get flat ones, which needs corners of their own.
    #[allow(clippy::too_many_arguments)]
    pub(crate) fn add_painted(&mut self, points: Vec<Vec3>, normals: Vec<Vec3>, uv: Vec<Vec2>, tint: Vec<Vec3>, triangles: &[[u32; 3]], material: u32, hints: &[u8]) {
        let at = self.points.len() as u32;
        self.objects += 1;
        let flat = normals.len() != points.len();
        let uv_at = |i: usize| uv.get(i).copied().unwrap_or(Vec2::ZERO);
        let tint_at = |i: usize| tint.get(i).copied().unwrap_or(Vec3::ONE);
        if !flat {
            for i in 0..points.len() { self.uv.push(uv_at(i)); self.tint.push(tint_at(i)); }
            self.points.extend(&points);
            self.normals.extend(normals);
        }
        for (i, t) in triangles.iter().enumerate() {
            if t.iter().any(|c| *c as usize >= points.len()) { continue; }
            let [a, b, c] = t.map(|c| points[c as usize]);
            let normal = (b - a).cross(c - a);
            if !normal.is_finite() || normal == Vec3::ZERO { continue; } // no area, so nothing to see
            if flat {
                let first = self.points.len() as u32;
                for &c in t {
                    self.points.push(points[c as usize]);
                    self.normals.push(normal.normalize_or(Vec3::Y));
                    self.uv.push(uv_at(c as usize));
                    self.tint.push(tint_at(c as usize));
                }
                self.triangles.push([first, first + 1, first + 2]);
            } else {
                self.triangles.push(t.map(|c| c + at));
            }
            self.material.push(material);
            self.object.push(self.objects);
            self.hints.push(hints.get(i).copied().unwrap_or(UNPAINTED));
        }
    }

    pub(crate) fn finish(mut self, mut materials: Vec<Material>) -> Result<Model, String> {
        if self.triangles.is_empty() { return Err("There's no shape in this file.".into()); }
        if self.triangles.len() > MOST_TRIANGLES {
            return Err(format!("This model has {} triangles, and the most is {MOST_TRIANGLES}. Make it simpler first, for example with Blender's Decimate.", self.triangles.len()));
        }
        if self.points.iter().any(|p| !p.is_finite()) { return Err("This model is damaged.".into()); }
        if materials.is_empty() { materials.push(Material::plain([200; 3])); }
        if self.follows.len() != self.points.len() { self.follows = vec![[0.; COUNT]; self.points.len()]; }
        let gone = vec![false; self.triangles.len()];
        let mut m = Model { bones: vec![], object: self.object, follows: self.follows, gone, show_gone: false, hints: self.hints, joints: [None; COUNT], points: self.points, normals: self.normals, uv: self.uv, tint: self.tint, triangles: self.triangles, material: self.material, materials, weld: vec![] };
        m.join_corners();
        Ok(m)
    }
}

impl Model {
    pub fn new(points: Vec<Vec3>, triangles: Vec<[u32; 3]>, material: Vec<u32>, materials: Vec<Material>) -> Self {
        let mut raw = Raw::default();
        raw.add(points, vec![], vec![], vec![], &triangles, 0);
        if material.len() == raw.material.len() { raw.material = material; }
        raw.finish(materials).expect("a model")
    }

    pub fn bounds(&self) -> (Vec3, Vec3) {
        let around = |all: bool| (0..self.triangles.len()).filter(|t| all || !self.gone[*t]).flat_map(|t| self.corners(t))
            .fold((Vec3::MAX, Vec3::MIN), |(a, b), p| (a.min(p), b.max(p)));
        let (a, b) = around(false);
        if a.x <= b.x { (a, b) } else { around(true) }
    }

    pub fn size(&self) -> f32 { let (a, b) = self.bounds(); (b - a).length().max(1e-6) }

    fn join_corners(&mut self) {
        let step = self.size() * 1e-5;
        let mut seen = HashMap::new();
        self.weld = self.points.iter().map(|p| {
            let next = seen.len() as u32;
            *seen.entry((*p / step).round().as_ivec3()).or_insert(next)
        }).collect();
    }

    /// Whether the mouse can find a triangle.
    pub fn there(&self, t: usize) -> bool { self.show_gone || !self.gone[t] }

    pub fn corners(&self, t: usize) -> [Vec3; 3] { self.triangles[t].map(|c| self.points[c as usize]) }

    pub fn middle(&self, t: usize) -> Vec3 { self.corners(t).iter().sum::<Vec3>() / 3. }

    /// The triangle closest to a place, if there's one within reach.
    pub fn nearest(&self, p: Vec3, reach: f32) -> Option<usize> {
        let mut best = (None, reach);
        for t in (0..self.triangles.len()).filter(|t| self.there(*t)) {
            let [a, b, c] = self.corners(t);
            if (a.min(b).min(c) - p).max_element() > best.1 || (p - a.max(b).max(c)).max_element() > best.1 { continue; }
            let far = away(p, a, b, c);
            if far < best.1 { best = (Some(t), far); }
        }
        best.0
    }

    /// A quarter turn to its left, for models that don't face the front. Or tips it forward, for ones lying down.
    pub fn turn(&mut self, tip: bool) {
        let go = |v: &mut Vec3| *v = if tip { Vec3::new(v.x, v.z, -v.y) } else { Vec3::new(v.z, v.y, -v.x) };
        self.points.iter_mut().for_each(go);
        self.normals.iter_mut().for_each(go);
        self.joints.iter_mut().flatten().for_each(go);
        self.bones.iter_mut().for_each(go);
    }

    /// The first triangle along a line, and how far away it is.
    pub fn hit(&self, from: Vec3, along: Vec3) -> Option<(usize, f32)> { self.hit_among(0..self.triangles.len(), from, along) }

    pub fn hit_among(&self, some: impl Iterator<Item = usize>, from: Vec3, along: Vec3) -> Option<(usize, f32)> {
        let mut best: Option<(usize, f32)> = None;
        for t in some.filter(|t| self.there(*t)) {
            let [a, b, c] = self.corners(t);
            let (e, f) = (b - a, c - a);
            let p = along.cross(f);
            let d = e.dot(p);
            if d.abs() < 1e-12 { continue; }
            let s = from - a;
            let u = s.dot(p) / d;
            if !(0. ..=1.).contains(&u) { continue; }
            let q = s.cross(e);
            let v = along.dot(q) / d;
            if v < 0. || u + v > 1. { continue; }
            let far = f.dot(q) / d;
            if far > 0. && best.is_none_or(|b| far < b.1) { best = Some((t, far)); }
        }
        best
    }
}

/// How far a place is from a triangle.
fn away(p: Vec3, a: Vec3, b: Vec3, c: Vec3) -> f32 {
    let flat = (b - a).cross(c - a).normalize_or_zero();
    let over = [(a, b), (b, c), (c, a)].iter().all(|(s, e)| (*e - *s).cross(p - *s).dot(flat) >= 0.);
    if over { return (p - a).dot(flat).abs(); }
    [(a, b), (b, c), (c, a)].iter().map(|(s, e)| {
        let way = *e - *s;
        p.distance(*s + way * ((p - *s).dot(way) / way.length_squared()).clamp(0., 1.))
    }).fold(f32::MAX, f32::min)
}

pub fn open(path: &Path) -> Result<Model, String> {
    // the libraries that read models can panic over broken ones
    std::panic::catch_unwind(|| read(path)).unwrap_or_else(|_| Err("This model is damaged. Try exporting it again.".into()))
}

fn read(path: &Path) -> Result<Model, String> {
    let kind = path.extension().and_then(|e| e.to_str()).unwrap_or("").to_lowercase();
    match kind.as_str() {
        "glb" => open_glb(path),
        "obj" => open_obj(path),
        "dae" => crate::dae::open(path),
        _ => Err("Only .glb, .obj and .dae models can be opened. Blender can save the first two.".into()),
    }
}

/// A file that a model names, if it's in the model's folder or one inside it.
pub(crate) fn beside(model: &Path, name: &str) -> Option<std::path::PathBuf> {
    use std::path::Component::*;
    let name = name.replace('\\', "/");
    let inside = Path::new(&name).components().all(|c| matches!(c, Normal(_) | CurDir)) && !name.contains(':');
    (inside && Path::new(&name).file_name().is_some()).then(|| model.with_file_name(name))
}

fn open_glb(path: &Path) -> Result<Model, String> {
    const BAD: &str = "This .glb file can't be read. Try exporting it again.";
    let bytes = std::fs::read(path).map_err(|e| format!("This file can't be opened: {e}"))?;
    let gltf::Gltf { document, blob } = gltf::Gltf::from_slice(&bytes).map_err(|_| BAD.to_string())?;
    // no folder is passed on, so a file that points elsewhere is refused
    let buffers = gltf::import_buffers(&document, None, blob).map_err(|_| BAD.to_string())?;
    let bright = |c: f32| if c <= 0.0031308 { c * 12.92 } else { 1.055 * c.powf(1. / 2.4) - 0.055 };
    let materials = document.materials().map(|m| {
        let look = m.pbr_metallic_roughness();
        let color = look.base_color_factor();
        let picture = look.base_color_texture()
            .and_then(|t| gltf::image::Data::from_source(t.texture().source().source(), None, &buffers).ok())
            .and_then(to_picture);
        Material { color: std::array::from_fn(|i| (bright(color[i]) * 255.).round() as u8), picture, double_sided: m.double_sided() }
    }).chain([Material::plain([200; 3])]).collect::<Vec<_>>();
    let mut raw = Raw::default();
    let scene = document.default_scene().or_else(|| document.scenes().next()).ok_or(BAD)?;
    let mut todo: Vec<(gltf::Node, Mat4, u32)> = scene.nodes().map(|n| (n, Mat4::IDENTITY, 0)).collect();
    let mut nodes = 0;
    while let Some((node, above, depth)) = todo.pop() {
        nodes += 1;
        if raw.triangles.len() > MOST_TRIANGLES { break; }
        if depth > 200 || nodes > MOST_NODES { return Err(BAD.into()); }
        let here = above * Mat4::from_cols_array_2d(&node.transform().matrix());
        // a mesh with bones of its own is stored in its resting pose, and ignores where its node is
        let place = if node.skin().is_some() { Mat4::IDENTITY } else { here };
        let tilt = place.inverse().transpose();
        for piece in node.mesh().iter().flat_map(|m| m.primitives()) {
            if piece.mode() != gltf::mesh::Mode::Triangles { continue; }
            let get = piece.reader(|b| buffers.get(b.index()).map(|d| &d.0[..]));
            let Some(points) = get.read_positions() else { continue };
            let points: Vec<Vec3> = points.map(|p| place.transform_point3(p.into())).collect();
            let normals = get.read_normals().map_or(vec![], |n| n.map(|n| tilt.transform_vector3(n.into()).normalize_or(Vec3::Y)).collect());
            let uv = piece.material().pbr_metallic_roughness().base_color_texture()
                .and_then(|t| get.read_tex_coords(t.tex_coord()))
                .map_or(vec![], |u| u.into_f32().map(Vec2::from).collect());
            let tint = get.read_colors(0).map_or(vec![], |c| c.into_rgb_f32().map(|c| Vec3::from(c.map(bright))).collect());
            let order: Vec<u32> = get.read_indices().map_or((0..points.len() as u32).collect(), |i| i.into_u32().collect());
            let flip = place.determinant() < 0.;
            let triangles: Vec<_> = order.chunks_exact(3).map(|t| if flip { [t[0], t[2], t[1]] } else { [t[0], t[1], t[2]] }).collect();
            raw.add(points, normals, uv, tint, &triangles, piece.material().index().unwrap_or(materials.len() - 1) as u32);
        }
        todo.extend(node.children().map(|n| (n, here, depth + 1)));
    }
    raw.finish(materials)
}

fn to_picture(d: gltf::image::Data) -> Option<image::RgbaImage> {
    use gltf::image::Format::*;
    let pixels: Vec<u8> = match d.format {
        R8G8B8A8 => d.pixels,
        R8G8B8 => d.pixels.chunks_exact(3).flat_map(|p| [p[0], p[1], p[2], 255]).collect(),
        R8 => d.pixels.iter().flat_map(|p| [*p, *p, *p, 255]).collect(),
        R8G8 => d.pixels.chunks_exact(2).flat_map(|p| [p[0], p[0], p[0], p[1]]).collect(),
        _ => return None,
    };
    image::RgbaImage::from_raw(d.width, d.height, pixels)
}

fn open_obj(path: &Path) -> Result<Model, String> {
    const BAD: &str = "This .obj file can't be read. Try exporting it again.";
    let beside = |name: &str| beside(path, name);
    let how = tobj::LoadOptions { triangulate: true, single_index: true, ..Default::default() };
    let mut text = std::io::BufReader::new(std::fs::File::open(path).map_err(|e| format!("This file can't be opened: {e}"))?);
    let (pieces, looks) = tobj::load_obj_buf(&mut text, &how, |name| {
        match beside(&name.to_string_lossy()).and_then(|p| std::fs::File::open(p).ok()) {
            Some(f) => tobj::load_mtl_buf(&mut std::io::BufReader::new(f)),
            None => Err(tobj::LoadError::OpenFileFailed),
        }
    }).map_err(|_| BAD.to_string())?;
    let mut materials: Vec<Material> = looks.unwrap_or_default().iter().map(|m| {
        let picture = m.diffuse_texture.as_deref().and_then(beside).and_then(|p| image::open(p).ok()).map(|p| p.to_rgba8());
        // 3ds Max can write black for whatever has a picture
        let color = m.diffuse.filter(|c| picture.is_none() || *c != [0.; 3]).unwrap_or(if picture.is_some() { [1.; 3] } else { [0.8; 3] });
        Material { color: color.map(|c| (c.clamp(0., 1.) * 255.).round() as u8), picture, double_sided: false }
    }).collect();
    materials.push(Material::plain([200; 3]));
    let mut raw = Raw::default();
    for piece in &pieces {
        let m = &piece.mesh;
        let three = |v: &[f32]| v.chunks_exact(3).map(Vec3::from_slice).collect::<Vec<_>>();
        let uv = m.texcoords.chunks_exact(2).map(|u| Vec2::new(u[0], 1. - u[1])).collect();
        let triangles: Vec<_> = m.indices.chunks_exact(3).map(|t| [t[0], t[1], t[2]]).collect();
        raw.add(three(&m.positions), three(&m.normals), uv, three(&m.vertex_color), &triangles, m.material_id.unwrap_or(materials.len() - 1) as u32);
    }
    raw.finish(materials)
}
