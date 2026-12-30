//! A made-up figure of plain boxes, one for each part, standing with its arms out.
#![allow(dead_code)]
use glam::{vec3, Vec3};
use model_tool::model::{Material, Model};

pub const BOXES: [([f32; 3], [f32; 3]); 15] = [
    ([-3., 8., -2.], [3., 11., 2.]), ([-3., 11., -2.], [3., 16., 2.]), ([-3., 16., -3.], [3., 22., 3.]),
    ([3., 13., -1.], [6., 15., 1.]), ([6., 13., -1.], [9., 15., 1.]), ([9., 13., -1.], [11., 15., 1.]),
    ([-6., 13., -1.], [-3., 15., 1.]), ([-9., 13., -1.], [-6., 15., 1.]), ([-11., 13., -1.], [-9., 15., 1.]),
    ([1., 5., -1.], [3., 8., 1.]), ([1., 1., -1.], [3., 5., 1.]), ([1., 0., -1.], [3., 1., 3.]),
    ([-3., 5., -1.], [-1., 8., 1.]), ([-3., 1., -1.], [-1., 5., 1.]), ([-3., 0., -1.], [-1., 1., 3.]),
];

pub fn figure() -> (Model, Vec<u8>) {
    let (mut points, mut triangles, mut paint) = (vec![], vec![], vec![]);
    for (part, (a, b)) in BOXES.iter().enumerate() {
        let at = points.len() as u32;
        for i in 0..8 {
            let pick = |axis: usize| if i >> axis & 1 == 1 { b[axis] } else { a[axis] };
            points.push(vec3(pick(0), pick(1), pick(2)));
        }
        for q in [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]] {
            for t in [[q[0], q[1], q[2]], [q[0], q[2], q[3]]] {
                triangles.push(t.map(|c| c + at));
                paint.push(part as u8);
            }
        }
    }
    let count = triangles.len();
    (Model::new(points, triangles, vec![0; count], vec![Material::plain([200, 40, 90])]), paint)
}

pub fn near(a: Vec3, b: Vec3, by: f32) -> bool { (a - b).length() <= by }
