//! The camera, finding what's under the brush, and drawing the model.
use crate::{apart::Apart, model::Model, paint::Canvas, parts::{COUNT, PARTS}, REMOVED, UNPAINTED};
use eframe::glow::{self, HasContext};
use glam::{vec2, Affine3A, Mat4, Vec2, Vec3};
use std::sync::Arc;

#[derive(Clone, Copy)]
pub struct Camera { pub yaw: f32, pub pitch: f32, pub far: f32, pub target: Vec3, pub size: Vec2 }

const LENS: f32 = 0.6;

impl Camera {
    /// Shows the whole model from the front, a little from the side.
    pub fn around(m: &Model) -> Self {
        let (a, b) = m.bounds();
        Self { yaw: 0.35, pitch: 0.12, far: m.size() * 1.9, target: (a + b) / 2., size: vec2(1., 1.) }
    }

    /// Shows everything from the front while it's spread apart.
    pub fn around_apart(a: &Apart, m: &Model, size: Vec2) -> Self {
        let (wide, target) = a.bounds(m);
        let far = wide.y.max(wide.x * size.y / size.x.max(1.)) / 2. / (LENS / 2.).tan() * 1.12 + m.size() * 0.3;
        Self { yaw: 0., pitch: 0., far, target, size }
    }

    fn back(&self) -> Vec3 {
        let ((sy, cy), (sp, cp)) = (self.yaw.sin_cos(), self.pitch.sin_cos());
        Vec3::new(sy * cp, sp, cy * cp)
    }

    pub fn eye(&self) -> Vec3 { self.target + self.back() * self.far }

    pub fn matrix(&self) -> Mat4 {
        Mat4::perspective_rh_gl(LENS, (self.size.x / self.size.y).max(0.01), self.far * 0.01, self.far * 10.)
            * Mat4::look_at_rh(self.eye(), self.target, Vec3::Y)
    }

    pub fn rotate(&mut self, by: Vec2) {
        self.yaw -= by.x * 0.008;
        self.pitch = (self.pitch + by.y * 0.008).clamp(-1.55, 1.55);
    }

    /// How much of the model one dot of the screen covers at the target.
    fn dot(&self) -> f32 { 2. * self.far * (LENS / 2.).tan() / self.size.y }

    pub fn slide(&mut self, by: Vec2) {
        let across = Vec3::Y.cross(self.back()).normalize();
        let up = self.back().cross(across);
        self.target += (up * by.y - across * by.x) * self.dot();
    }

    pub fn zoom(&mut self, by: f32, whole: f32) { self.far = (self.far * by).clamp(whole * 0.05, whole * 8.); }

    /// Where a place shows on the screen, and how deep it is.
    pub fn show(&self, p: Vec3) -> Option<(Vec2, f32)> {
        let c = self.matrix() * p.extend(1.);
        (c.w > 0.).then(|| (vec2(c.x / c.w + 1., 1. - c.y / c.w) * self.size / 2., c.w))
    }

    /// The direction from the eye through a dot of the screen.
    pub fn ray(&self, at: Vec2) -> Vec3 {
        let p = vec2(at.x / self.size.x * 2. - 1., 1. - at.y / self.size.y * 2.);
        (self.matrix().inverse().project_point3(p.extend(0.5)) - self.eye()).normalize()
    }

    /// A place moved along with the mouse, keeping its distance.
    pub fn drag(&self, p: Vec3, to: Vec2) -> Vec3 {
        let ray = self.ray(to);
        let back = self.back();
        self.eye() + ray * ((p - self.eye()).dot(back) / ray.dot(back))
    }
}

/// The triangles that can be seen inside the brush.
pub fn under_brush(m: &Model, camera: &Camera, at: Vec2, radius: f32) -> Vec<usize> {
    let whole = camera.matrix();
    let shown: Vec<Option<Vec2>> = m.points.iter().map(|p| {
        let c = whole * p.extend(1.);
        (c.w > 0.).then(|| vec2(c.x / c.w + 1., 1. - c.y / c.w) * camera.size / 2.)
    }).collect();
    let near: Vec<usize> = (0..m.triangles.len()).filter(|t| m.there(*t)).filter(|t| {
        let [Some(a), Some(b), Some(c)] = m.triangles[*t].map(|c| shown[c as usize]) else { return true };
        let (low, high) = (a.min(b).min(c), a.max(b).max(c));
        low.x <= at.x + radius && low.y <= at.y + radius && high.x >= at.x - radius && high.y >= at.y - radius
    }).collect();
    let eye = camera.eye();
    let mut out: Vec<usize> = (0..200).filter_map(|i| {
        // evenly over the disc, from the middle outward
        let (r, turn) = (radius * (i as f32 / 200.).sqrt(), i as f32 * 2.399963);
        m.hit_among(near.iter().copied(), eye, camera.ray(at + Vec2::from_angle(turn) * r)).map(|h| h.0)
    }).collect();
    // small triangles can lie between those
    if near.len() <= 3000 {
        out.extend(near.iter().copied().filter(|t| {
            let middle = m.middle(*t);
            camera.show(middle).is_some_and(|(p, _)| p.distance(at) <= radius)
                && m.hit_among(near.iter().copied(), eye, (middle - eye).normalize()).is_some_and(|h| h.0 == *t)
        }));
    }
    out.sort();
    out.dedup();
    out
}

const NUMBERS: usize = 15;

/// What's sent to the graphics card, sorted by material: place, direction, picture place, model color, paint.
pub struct Scene { numbers: Vec<f32>, runs: Vec<(u32, i32, i32)>, camera: Mat4, light: Vec3, size: f32 }

/// `piece` is a triangle on what's picked.
pub struct Options<'a> { pub paint: f32, pub missing: bool, pub lines: bool, pub piece: Option<usize>, pub apart: Option<&'a Apart> }

pub fn scene(c: &Canvas, camera: &Camera, pose: Option<&[Affine3A; COUNT]>, o: &Options) -> Scene {
    let m = &c.model;
    let follows = pose.filter(|_| c.stretchy).map(|_| c.follows());
    let mut order: Vec<usize> = (0..m.triangles.len()).filter(|t| m.there(*t)).collect();
    order.sort_by_key(|t| m.material[*t]);
    let mut numbers = Vec::with_capacity(order.len() * 3 * NUMBERS);
    let mut runs: Vec<(u32, i32, i32)> = vec![];
    for (i, t) in order.into_iter().enumerate() {
        let material = m.material[t];
        match runs.last_mut() { Some(r) if r.0 == material => r.2 += 3, _ => runs.push((material, i as i32 * 3, 3)) }
        let part = c.paint[t];
        let color = Vec3::from(m.materials[material as usize].color.map(|c| c as f32 / 255.));
        let (paint, strength) = match part {
            _ if o.piece.is_some_and(|p| o.apart.map_or(c.piece_of(p) == c.piece_of(t), |a| a.thing_of(p) == a.thing_of(t))) => (Vec3::new(1., 0.95, 0.4), 0.6),
            REMOVED => (Vec3::new(0.75, 0.1, 0.1), 0.75),
            UNPAINTED if o.missing => (Vec3::new(1., 0., 0.85), 1.),
            UNPAINTED => (Vec3::ONE, 0.),
            p => (Vec3::from(PARTS[p as usize].color.map(|c| c as f32 / 255.)), if o.missing { 0.25 } else { o.paint }),
        };
        let place = pose.filter(|_| (part as usize) < COUNT).map_or(Affine3A::IDENTITY, |p| p[part as usize]);
        let beside = o.apart.map_or(Vec3::ZERO, |a| a.offset(t));
        for corner in m.triangles[t].map(|c| c as usize) {
            let (mut at, mut way) = (place.transform_point3(m.points[corner]), place.transform_vector3(m.normals[corner]));
            if let (Some(f), Some(pose)) = (follows.as_ref().map(|f| &f[corner]).filter(|f| !f.is_empty()), pose) {
                at = f.iter().map(|(p, share)| pose[*p].transform_point3(m.points[corner]) * *share).sum();
                way = f.iter().map(|(p, share)| pose[*p].transform_vector3(m.normals[corner]) * *share).sum();
            }
            numbers.extend((Vec3::from(at) + beside).to_array());
            numbers.extend(way.to_array());
            numbers.extend(m.uv[corner].to_array());
            numbers.extend((color * m.tint[corner]).to_array());
            numbers.extend(paint.extend(strength).to_array());
        }
    }
    let light = (camera.back() + Vec3::new(0.3, 0.5, 0.2)).normalize();
    Scene { numbers, runs, camera: camera.matrix(), light, size: if o.lines { 1. } else { 0. } }
}

const CORNER: &str = "#version 330
layout(location=0) in vec3 place; layout(location=1) in vec3 way; layout(location=2) in vec2 at;
layout(location=3) in vec3 color; layout(location=4) in vec4 paint;
uniform mat4 camera; out vec3 w, c, edge; out vec2 uv; out vec4 p;
void main() {
  gl_Position = camera * vec4(place, 1); w = way; c = color; uv = at; p = paint;
  edge = vec3(gl_VertexID % 3 == 0, gl_VertexID % 3 == 1, gl_VertexID % 3 == 2);
}";
const DOT: &str = "#version 330
in vec3 w, c, edge; in vec2 uv; in vec4 p; out vec4 seen;
uniform sampler2D picture; uniform float has_picture, lines; uniform vec3 light;
void main() {
  vec4 base = vec4(c, 1);
  if (has_picture > 0.5) base *= texture(picture, uv);
  if (base.a < 0.5) discard;
  float shade = 0.45 + 0.55 * abs(dot(normalize(w), light));
  vec3 mixed = mix(base.rgb, p.rgb, p.a) * shade;
  vec3 near = edge / max(fwidth(edge), vec3(1e-6));
  float line = 1.0 - smoothstep(0.4, 1.3, min(near.x, min(near.y, near.z)));
  seen = vec4(mix(mixed, mixed * 0.55, line * lines), 1);
}";

/// The drawing side. It lives as long as the window.
pub struct Painter { program: glow::Program, corners: glow::Buffer, shape: glow::VertexArray, pictures: Vec<Option<glow::Texture>> }

impl Painter {
    pub fn new(gl: &glow::Context) -> Result<Self, String> {
        // SAFETY: plain OpenGL calls with a live context, which eframe makes current
        unsafe {
            let program = gl.create_program()?;
            for (kind, text) in [(glow::VERTEX_SHADER, CORNER), (glow::FRAGMENT_SHADER, DOT)] {
                let s = gl.create_shader(kind)?;
                gl.shader_source(s, text);
                gl.compile_shader(s);
                if !gl.get_shader_compile_status(s) { return Err(gl.get_shader_info_log(s)); }
                gl.attach_shader(program, s);
                gl.delete_shader(s);
            }
            gl.link_program(program);
            if !gl.get_program_link_status(program) { return Err(gl.get_program_info_log(program)); }
            let (shape, corners) = (gl.create_vertex_array()?, gl.create_buffer()?);
            gl.bind_vertex_array(Some(shape));
            gl.bind_buffer(glow::ARRAY_BUFFER, Some(corners));
            let mut at = 0;
            for (i, n) in [3, 3, 2, 3, 4].into_iter().enumerate() {
                gl.enable_vertex_attrib_array(i as u32);
                gl.vertex_attrib_pointer_f32(i as u32, n, glow::FLOAT, false, NUMBERS as i32 * 4, at * 4);
                at += n;
            }
            gl.bind_vertex_array(None);
            Ok(Self { program, corners, shape, pictures: vec![] })
        }
    }

    pub fn set_pictures(&mut self, gl: &glow::Context, m: &Model) {
        // SAFETY: as above; each picture holds width * height * 4 bytes
        unsafe {
            for t in self.pictures.drain(..).flatten() { gl.delete_texture(t); }
            let most = gl.get_parameter_i32(glow::MAX_TEXTURE_SIZE) as u32;
            for material in &m.materials {
                self.pictures.push(material.picture.as_ref().filter(|p| p.width() <= most && p.height() <= most).and_then(|p| {
                    let t = gl.create_texture().ok()?;
                    gl.bind_texture(glow::TEXTURE_2D, Some(t));
                    gl.tex_image_2d(glow::TEXTURE_2D, 0, glow::RGBA8 as i32, p.width() as i32, p.height() as i32, 0, glow::RGBA, glow::UNSIGNED_BYTE, glow::PixelUnpackData::Slice(Some(p.as_raw())));
                    gl.generate_mipmap(glow::TEXTURE_2D);
                    Some(t)
                }));
            }
            gl.bind_texture(glow::TEXTURE_2D, None);
        }
    }

    pub fn draw(&self, gl: &glow::Context, s: &Scene) {
        // SAFETY: as above; the numbers are plain floats, read as bytes
        unsafe {
            gl.enable(glow::DEPTH_TEST);
            gl.depth_mask(true);
            gl.clear(glow::DEPTH_BUFFER_BIT);
            gl.disable(glow::BLEND);
            gl.disable(glow::CULL_FACE);
            gl.use_program(Some(self.program));
            let at = |n| gl.get_uniform_location(self.program, n);
            gl.uniform_matrix_4_f32_slice(at("camera").as_ref(), false, &s.camera.to_cols_array());
            gl.uniform_3_f32(at("light").as_ref(), s.light.x, s.light.y, s.light.z);
            gl.uniform_1_f32(at("lines").as_ref(), s.size);
            gl.uniform_1_i32(at("picture").as_ref(), 0);
            gl.bind_vertex_array(Some(self.shape));
            gl.bind_buffer(glow::ARRAY_BUFFER, Some(self.corners));
            let bytes = std::slice::from_raw_parts(s.numbers.as_ptr() as *const u8, s.numbers.len() * 4);
            gl.buffer_data_u8_slice(glow::ARRAY_BUFFER, bytes, glow::STREAM_DRAW);
            gl.active_texture(glow::TEXTURE0);
            for (material, first, count) in &s.runs {
                let picture = self.pictures.get(*material as usize).copied().flatten();
                gl.bind_texture(glow::TEXTURE_2D, picture);
                gl.uniform_1_f32(at("has_picture").as_ref(), if picture.is_some() { 1. } else { 0. });
                gl.draw_arrays(glow::TRIANGLES, *first, *count);
            }
            gl.bind_texture(glow::TEXTURE_2D, None);
            gl.bind_vertex_array(None);
            gl.disable(glow::DEPTH_TEST);
            gl.enable(glow::BLEND);
        }
    }
}

pub type SharedPainter = Arc<std::sync::Mutex<Painter>>;
