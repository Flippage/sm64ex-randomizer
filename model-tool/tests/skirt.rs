//! Long skirts, painted as hips, make way for the legs.
mod common;
use common::BOXES;
use glam::{vec3, Vec3};
use model_tool::{model::{Material, Model}, paint::Canvas, skeleton::Skeleton, UNPAINTED};

/// The figure in a wide bell that reaches almost to the ground. Its first triangles are the bell's.
fn lady() -> Canvas {
    let (mut points, mut triangles, mut paint) = (vec![], vec![], vec![]);
    let rings = [(9., 2.5), (7., 4.), (5., 5.), (3., 6.), (1., 7.)];
    for (y, r) in rings { for i in 0..24 { let a = i as f32 / 24. * std::f32::consts::TAU; points.push(vec3(a.sin() * r, y, a.cos() * r)); } }
    for ring in 0..4 { for i in 0..24u32 {
        let (a, b) = (ring * 24 + i, ring * 24 + (i + 1) % 24);
        for t in [[a, a + 24, b], [b, a + 24, b + 24]] { triangles.push(t); paint.push(0); }
    } }
    let (body, colors) = common::figure();
    let at = points.len() as u32;
    points.extend(&body.points);
    triangles.extend(body.triangles.iter().map(|t| t.map(|c| c + at)));
    paint.extend(colors);
    let count = triangles.len();
    let mut c = Canvas::new(Model::new(points, triangles, vec![0; count], vec![Material::plain([200; 3])]));
    c.paint = paint;
    c
}
const BELL: usize = 192;

/// Where every triangle is with the joints bent.
fn posed(c: &Canvas, bend: [f32; 15]) -> Vec<[Vec3; 3]> {
    let (pose, follows) = (Skeleton::new(c.joints()).pose(&bend), c.follows());
    c.model.triangles.iter().map(|t| t.map(|k| follows[k as usize].iter().map(|(p, share)| pose[*p].transform_point3(c.model.points[k as usize]) * *share).sum())).collect()
}

/// How many corners of the legs are outside the bell, seen from the middle of the body at their height or above.
fn outside(shape: &[[Vec3; 3]], c: &Canvas) -> usize {
    let middle = |t: &[Vec3; 3]| t.iter().sum::<Vec3>() / 3.;
    let bell: Vec<&[Vec3; 3]> = shape[..BELL].iter().collect();
    (BELL..shape.len()).filter(|t| c.paint[*t] >= 9 && c.paint[*t] < 15).filter(|t| {
        let to = middle(&shape[*t]);
        let from = vec3(0., 8.5, 0.);
        let along = to - from;
        bell.iter().any(|[a, b, c]| {
            let (e, f) = (*b - *a, *c - *a);
            let p = along.cross(f);
            let d = e.dot(p);
            if d.abs() < 1e-9 { return false; }
            let s = from - *a;
            let u = s.dot(p) / d;
            let q = s.cross(e);
            let v = along.dot(q) / d;
            let far = f.dot(q) / d;
            (0. ..=1.).contains(&u) && v >= 0. && u + v <= 1. && far > 0. && far < 1.
        })
    }).count()
}

fn poses() -> [[f32; 15]; 3] {
    let bend = |l: f32, r: f32, knees: f32| { let mut b = [0.; 15]; (b[9], b[12], b[10], b[13]) = (l, r, knees, knees); b };
    [bend(0.9, -0.9, 0.), bend(-0.9, 0.9, 0.), bend(-1.5, -1.5, 0.3)]
}

#[test]
fn legs_stay_under_the_skirt() {
    let mut c = lady();
    c.skirt = false;
    assert!(poses().iter().any(|p| outside(&posed(&c, *p), &c) > 0), "a stiff one lets them through");
    c.skirt = true;
    for p in poses() { assert_eq!(outside(&posed(&c, p), &c), 0, "{p:?}"); }
}

#[test]
fn a_skirt_rests_where_it_is_and_keeps_its_waist() {
    let mut c = lady();
    c.skirt = true;
    for (t, now) in posed(&c, [0.; 15]).iter().enumerate() { for (a, b) in now.iter().zip(c.model.corners(t)) { assert!(a.distance(b) < 1e-3); } }
    let follows = c.follows();
    for f in &follows { assert!((f.iter().map(|f| f.1).sum::<f32>() - 1.).abs() < 1e-3 && f.len() <= 4); }
    assert_eq!(follows[0], [(0, 1.)], "the waist is hips alone");
}

#[test]
fn only_long_skirts_are_noticed() {
    let c = lady();
    let mut again = lady();
    again.paint.fill(UNPAINTED);
    again.restore(&c.save("m.obj").replace("\"skirt\":false", "\"skirt\":null")).unwrap();
    assert!(again.skirt, "paint from before this existed gets it when the hips reach below the knees");
    let (m, paint) = common::figure();
    let mut plain = Canvas::new(m);
    plain.paint = paint;
    let mut again = Canvas::new(common::figure().0);
    again.restore(&plain.save("m.obj").replace("\"skirt\":false", "\"skirt\":null")).unwrap();
    assert!(!again.skirt);
    assert!(BOXES[0].0[1] > 5., "the figure's own hips are short");
}

#[test]
fn the_choice_is_saved() {
    let mut c = lady();
    for on in [true, false] {
        c.skirt = on;
        let mut again = lady();
        again.skirt = !on;
        again.restore(&c.save("m.obj")).unwrap();
        assert_eq!(again.skirt, on);
    }
}
