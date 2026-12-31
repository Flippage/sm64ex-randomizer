mod common;
use common::figure;
use model_tool::{model::Model, paint::Canvas, parts, UNPAINTED};

fn blank() -> Canvas { Canvas::new(figure().0) }

#[test]
fn a_new_model_is_unpainted() { assert_eq!(blank().unpainted(), 15 * 12); }

#[test]
fn fill_stops_at_the_edge_of_a_piece() {
    let mut c = blank();
    c.fill(2 * 12, 2, false);
    assert!((0..c.paint.len()).all(|t| (c.paint[t] == 2) == (t / 12 == 2)));
}

#[test]
fn fill_stops_at_other_paint() {
    // a strip of four squares; the second one is already painted
    let mut points = vec![];
    for x in 0..5 { for y in 0..2 { points.push(glam::vec3(x as f32, y as f32, 0.)); } }
    let mut tris = vec![];
    for x in 0..4u32 { let a = x * 2; tris.push([a, a + 2, a + 3]); tris.push([a, a + 3, a + 1]); }
    let mut c = Canvas::new(Model::new(points, tris, vec![0; 8], vec![model_tool::model::Material::plain([9; 3])]));
    c.stroke(&[2, 3], 1, false);
    c.fill(0, 0, false);
    assert_eq!(c.paint, [0, 0, 1, 1, UNPAINTED, UNPAINTED, UNPAINTED, UNPAINTED]);
}

#[test]
fn mirror_paints_the_other_side_with_the_other_name() {
    let mut c = blank();
    c.fill(3 * 12, 3, true);
    assert_eq!(c.paint[3 * 12], 3);
    assert!(c.paint[6 * 12..7 * 12].iter().all(|p| *p == 6), "{:?}", &c.paint[6 * 12..7 * 12]);
}

#[test]
fn undo_and_redo_take_whole_strokes() {
    let mut c = blank();
    c.begin(); c.stroke(&[0], 1, false); c.stroke(&[1, 2], 1, false); c.end();
    c.begin(); c.stroke(&[5], 2, false); c.end();
    c.undo();
    assert_eq!((c.paint[1], c.paint[5]), (1, UNPAINTED));
    c.undo();
    assert_eq!(c.unpainted(), 180);
    c.redo();
    assert_eq!(c.paint[2], 1);
}

#[test]
fn joints_come_from_where_the_painted_parts_meet() {
    let (m, paint) = figure();
    let mut c = Canvas::new(m);
    c.paint = paint;
    let j = c.joints();
    for (part, at) in [(4, [6., 14., 0.]), (7, [-6., 14., 0.]), (10, [2., 5., 0.]), (2, [0., 16., 0.]), (5, [9., 14., 0.])] {
        assert!(common::near(j[part], at.into(), 0.3), "{}: {}", parts::PARTS[part].name, j[part]);
    }
}

#[test]
fn a_joint_moved_by_hand_stays_put_and_can_be_undone() {
    let mut c = blank();
    c.begin(); c.move_joint(4, glam::vec3(7., 14., 0.), true); c.end();
    assert_eq!(c.joints()[4], glam::vec3(7., 14., 0.));
    assert!(common::near(c.joints()[7], glam::vec3(-7., 14., 0.), 0.001));
    c.undo();
    assert_ne!(c.joints()[4], glam::vec3(7., 14., 0.));
}

#[test]
fn a_ray_hits_the_nearest_triangle() {
    let c = blank();
    let t = c.model.hit(glam::vec3(0., 19., 50.), glam::vec3(0., 0., -1.)).unwrap();
    assert_eq!(t.0 / 12, 2);
    assert!((t.1 - 47.).abs() < 0.01);
    assert!(c.model.hit(glam::vec3(0., 90., 50.), glam::vec3(0., 0., -1.)).is_none());
}

#[test]
fn work_can_be_saved_and_opened_again() {
    let mut c = blank();
    c.stroke(&[0, 7], 3, false);
    c.move_joint(4, glam::vec3(7., 14., 0.), false);
    let text = c.save("figure.glb");
    let mut again = blank();
    again.restore(&text).unwrap();
    assert_eq!((again.paint.clone(), again.joints()), (c.paint.clone(), c.joints()));
    assert_eq!(model_tool::paint::model_name(&text).unwrap(), "figure.glb");
    let small = Model::new(vec![glam::Vec3::ZERO, glam::Vec3::X, glam::Vec3::Y], vec![[0, 1, 2]], vec![0], vec![model_tool::model::Material::plain([9; 3])]);
    assert!(Canvas::new(small).restore(&text).unwrap_err().contains("different model"));
}

/// How many loose pieces there are can change a little when a model is opened in a better way.
#[test]
fn paint_opens_with_another_number_of_unmoved_pieces() {
    let mut c = blank();
    c.stroke(&[0], 3, false);
    let text = c.save("figure.glb").replacen("\"shifts\":[", "\"shifts\":[[0.0,0.0,0.0],", 1);
    let mut again = blank();
    again.restore(&text).unwrap();
    assert_eq!(again.paint, c.paint);
    let moved = text.replacen("[0.0,0.0,0.0]", "[1.0,0.0,0.0]", 1);
    assert!(blank().restore(&moved).is_err(), "nobody knows which piece that was");
}

#[test]
fn the_rest_is_painted_like_what_it_lies_next_to() {
    let (m, paint) = figure();
    let mut c = Canvas::new(m);
    c.paint = paint.clone();
    for t in [5, 40, 100] { c.stroke(&[t], UNPAINTED, false); }
    c.finish();
    assert_eq!(c.paint, paint);
}

#[test]
fn a_triangle_hidden_behind_its_double_can_be_finished() {
    let p = |x: f32, y: f32| glam::vec3(x, y, 0.);
    let mut c = Canvas::new(Model::new(vec![p(0., 0.), p(1., 0.), p(0., 1.)], vec![[0, 1, 2], [2, 1, 0]], vec![0; 2], vec![model_tool::model::Material::plain([9; 3])]));
    c.stroke(&[0], 2, false);
    c.finish();
    assert_eq!(c.paint, [2, 2]);
}

#[test]
fn removed_places_are_out_of_the_way() {
    let mut c = blank();
    let ray = |c: &Canvas| c.model.hit(glam::vec3(0., 19., 50.), glam::vec3(0., 0., -1.)).map(|h| h.0 / 12);
    assert_eq!(ray(&c), Some(2));
    c.begin(); c.remove_piece(2 * 12); c.end();
    assert_eq!(ray(&c), None);
    assert_eq!(c.model.bounds().1.y, 16., "its size no longer counts");
    assert_eq!(c.unpainted(), 14 * 12);
    c.model.show_gone = true;
    assert_eq!(ray(&c), Some(2));
    c.model.show_gone = false;
    c.undo();
    assert_eq!(ray(&c), Some(2));
}

#[test]
fn turning_keeps_joints_placed_by_hand_and_what_can_be_undone() {
    let mut c = blank();
    c.begin(); c.move_joint(4, glam::vec3(7., 14., 1.), false); c.end();
    c.begin(); c.stroke(&[0], 1, false); c.end();
    c.turn(false);
    assert_eq!(c.joints()[4], glam::vec3(1., 14., -7.));
    c.undo();
    assert_eq!((c.paint[0], c.joints()[4]), (UNPAINTED, glam::vec3(1., 14., -7.)));
    c.turn(true);
    c.redo();
    assert_eq!((c.paint[0], c.joints()[4]), (1, glam::vec3(1., -7., -14.)));
}

#[test]
fn a_piece_moves_alone_and_can_be_undone() {
    let mut c = blank();
    c.begin(); c.move_piece(2 * 12, glam::vec3(0., 5., 0.)); c.move_piece(2 * 12, glam::vec3(0., 1., 0.)); c.end();
    assert_eq!(c.model.bounds().1.y, 28.);
    assert_eq!(c.model.corners(0), blank().model.corners(0));
    let text = c.save("m.glb");
    c.undo();
    assert_eq!(c.model.bounds().1.y, 22.);
    let mut again = blank();
    again.restore(&text).unwrap();
    assert_eq!(again.model.bounds().1.y, 28.);
}

#[test]
fn paint_saved_by_the_first_version_still_opens() {
    let paint = vec!["3"; 180].join(",");
    let moved = vec!["null"; 15].join(",");
    let mut c = blank();
    c.restore(&format!(r#"{{"model":"m.obj","turns":[],"height":600.0,"paint":[{paint}],"moved":[{moved}]}}"#)).unwrap();
    assert_eq!(c.unpainted(), 0);
}

#[test]
fn a_loose_bit_inside_follows_what_surrounds_it() {
    // a wide chest box, with a small painted arm box poking in right next to a tiny loose square
    let cube = |points: &mut Vec<glam::Vec3>, tris: &mut Vec<[u32; 3]>, mid: glam::Vec3, half: glam::Vec3| {
        let at = points.len() as u32;
        for i in 0..8 { points.push(mid + half * glam::vec3((i & 1) as f32 * 2. - 1., (i >> 1 & 1) as f32 * 2. - 1., (i >> 2) as f32 * 2. - 1.)); }
        for q in [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]] {
            tris.push([q[0] + at, q[1] + at, q[2] + at]);
            tris.push([q[0] + at, q[2] + at, q[3] + at]);
        }
    };
    let (mut points, mut tris) = (vec![], vec![]);
    cube(&mut points, &mut tris, glam::Vec3::ZERO, glam::Vec3::splat(10.));
    cube(&mut points, &mut tris, glam::vec3(9., 0., 0.), glam::vec3(6., 1., 1.));
    cube(&mut points, &mut tris, glam::Vec3::ZERO, glam::Vec3::splat(1.));
    let mut c = Canvas::new(Model::new(points, tris, vec![0; 36], vec![model_tool::model::Material::plain([9; 3])]));
    c.fill(0, 1, false);
    c.fill(12, 3, false);
    c.finish();
    assert_eq!(c.paint[24..], [1; 12]);
}

#[test]
fn joints_of_loose_pieces_are_where_the_pieces_overlap() {
    // boxes stuck into each other: a hip box deep inside the chest, and shins deeper than they are tall
    let boxes = [
        (0u8, [-3., 8., -1.], [3., 9., 1.]), (1, [-3., 5., -2.], [3., 16., 2.]),
        (10, [1., 2., -3.], [3., 5., 2.]), (11, [0.5, 0., -3.], [4., 3., 6.]),
    ];
    let (mut points, mut triangles, mut paint) = (vec![], vec![], vec![]);
    for (part, a, b) in boxes {
        let first = points.len() as u32;
        for i in 0..8 { points.push(glam::Vec3::from_array(std::array::from_fn(|axis| if i >> axis & 1 == 1 { b[axis] } else { a[axis] }))); }
        for q in [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]] {
            for t in [[q[0], q[1], q[2]], [q[0], q[2], q[3]]] { triangles.push(t.map(|c| c + first)); paint.push(part); }
        }
    }
    let mut c = Canvas::new(Model::new(points, triangles, vec![0; 48], vec![model_tool::model::Material::plain([9; 3])]));
    c.paint = paint;
    let j = c.joints();
    assert!(common::near(j[11], glam::vec3(2., 2.5, -0.5), 0.01), "ankle {}", j[11]);
    assert!(common::near(j[1], glam::vec3(0., 8.5, 0.), 0.01), "waist {}", j[1]);
}
