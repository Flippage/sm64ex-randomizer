mod common;
use common::{figure, near};
use glam::Vec3;
use model_tool::{model::Material, pack, paint::Canvas, skeleton::Skeleton, UNPAINTED};

fn painted() -> Canvas { let (m, p) = figure(); let mut c = Canvas::new(m); c.paint = p; c.fill_gaps = false; c.stretchy = false; c }

#[test]
fn bones_point_the_way_marios_do() {
    let c = painted();
    let f = Skeleton::new(c.joints()).frames();
    let axis = |p: usize, a: usize| f[p].0.col(a);
    // body and head: up, forward, to its left
    for p in 0..3 { assert!(near(axis(p, 0), Vec3::Y, 0.01) && near(axis(p, 1), Vec3::Z, 0.01) && near(axis(p, 2), Vec3::X, 0.01)); }
    // arms: along the arm, backward
    assert!(near(axis(3, 0), Vec3::X, 0.05) && near(axis(3, 1), -Vec3::Z, 0.05), "{} {}", axis(3, 0), axis(3, 1));
    assert!(near(axis(6, 0), -Vec3::X, 0.05) && near(axis(6, 1), -Vec3::Z, 0.05));
    // legs: down, backward; feet: forward, down
    assert!(near(axis(9, 0), -Vec3::Y, 0.1) && near(axis(9, 1), -Vec3::Z, 0.1));
    assert!(axis(11, 0).z > 0.9 && axis(11, 1).y < -0.9);
    for m in f { assert!((m.0.determinant() - 1.).abs() < 0.001, "a bone is inside out"); }
}

#[test]
fn bending_an_elbow_moves_only_the_arm_below_it() {
    let c = painted();
    let mut bend = [0.; 15];
    bend[4] = 1.;
    let pose = Skeleton::new(c.joints()).pose(&bend);
    let p = Vec3::new(10., 14., 0.);
    for part in 0..15 { assert_eq!(!near(pose[part].transform_point3(p), p, 0.01), part == 4 || part == 5, "{part}"); }
}

#[test]
fn the_file_opens_and_ends_with_the_whole_model() {
    let file = pack::write(&painted(), 600.).unwrap();
    assert_eq!(&file[..8], b"DYNOSBIN");
    let items = pack::read(&file).unwrap();
    let last = items.last().unwrap();
    assert_eq!(last.kind, 5);
    assert_eq!(last.name, "character_geo");
    assert_eq!(last.values[0], 0x16 | 99 << 16, "starts with the shadow");
    assert_eq!(last.values.iter().filter(|v| **v & 0xFF == 0x13 && **v >> 8 & 0xF0 == 0).count() >= 20, true);
}

#[test]
fn every_corner_comes_back_to_where_it_was() {
    let c = painted();
    let s = Skeleton::new(c.joints());
    let scale = 600. / 22.;
    let back = pack::corners(&pack::read(&pack::write(&c, 600.).unwrap()).unwrap());
    assert_eq!(back.iter().map(|(_, v)| v.len()).sum::<usize>(), 15 * 36);
    let frames = s.frames();
    for (part, corners) in back {
        let (a, b) = common::BOXES[part];
        for local in corners {
            let p = frames[part].0 * (local / scale) + frames[part].1;
            let (d, e) = (p - Vec3::from(a), Vec3::from(b) - p);
            assert!(d.min_element() > -0.05 && e.min_element() > -0.05, "part {part}: {p}");
        }
    }
}

#[test]
fn unpainted_places_stop_it() {
    let mut c = painted();
    c.paint[3] = UNPAINTED;
    c.paint[90] = UNPAINTED;
    assert!(pack::write(&c, 600.).unwrap_err().contains("2 triangles"));
}

#[test]
fn a_texture_is_stored_once_as_a_png() {
    let mut c = painted();
    let picture = image::RgbaImage::from_pixel(700, 300, image::Rgba([1, 2, 3, 255]));
    c.model.materials = vec![Material { color: [255; 3], picture: Some(picture), double_sided: false }];
    let items = pack::read(&pack::write(&c, 600.).unwrap()).unwrap();
    let t: Vec<_> = items.iter().filter(|i| i.kind == 2).collect();
    assert_eq!(t.len(), 1);
    let back = image::load_from_memory(&t[0].bytes).unwrap().to_rgba8();
    assert!(back.width() <= 512 && back.height() <= 512);
    assert_eq!(back.get_pixel(5, 5).0, [1, 2, 3, 255]);
}

#[test]
fn removed_pieces_are_left_out() {
    let mut c = painted();
    c.remove_piece(2 * 12);
    let back = pack::corners(&pack::read(&pack::write(&c, 600.).unwrap()).unwrap());
    assert!(back.iter().all(|(part, _)| *part != 2));
    assert_eq!(back.iter().map(|(_, v)| v.len()).sum::<usize>(), 14 * 36);
}

#[test]
fn see_through_places_show_from_both_sides() {
    // the castle's mirror turns the character inside out, and only makes up for it where things are solid
    let mut c = painted();
    let picture = image::RgbaImage::from_pixel(4, 4, image::Rgba([1, 2, 3, 0]));
    c.model.materials = vec![Material { color: [255; 3], picture: Some(picture), double_sided: false }];
    for stretchy in [false, true] {
        c.stretchy = stretchy;
        let items = pack::read(&pack::write(&c, 600.).unwrap()).unwrap();
        let drawing: Vec<_> = items.iter().filter(|i| i.kind == 4 && i.values.iter().step_by(2).any(|v| v >> 24 == 5)).collect();
        assert!(!drawing.is_empty() && drawing.iter().all(|l| l.values.contains(&0xD9FFF9FF)));
    }
}

/// Peach's lace in Smash Bros.: one layer faces out, and another in the same place faces in.
#[test]
fn a_layer_with_its_own_back_shows_each_from_its_side() {
    let mut c = painted();
    let back: Vec<[u32; 3]> = c.model.triangles.iter().map(|t| [t[0], t[2], t[1]]).collect();
    let mut triangles = c.model.triangles.clone();
    triangles.extend(back);
    let picture = image::RgbaImage::from_pixel(4, 4, image::Rgba([1, 2, 3, 0]));
    let material = Material { color: [255; 3], picture: Some(picture), double_sided: true };
    let (points, count) = (c.model.points.clone(), triangles.len());
    let paint = c.paint.repeat(2);
    c = Canvas::new(model_tool::model::Model::new(points, triangles, vec![0; count], vec![material]));
    (c.paint, c.fill_gaps) = (paint, false);
    let two_sided = |c: &Canvas| pack::read(&pack::write(c, 600.).unwrap()).unwrap().iter().any(|l| l.kind == 4 && l.values.contains(&0xD9FFF9FF));
    for stretchy in [false, true] {
        c.stretchy = stretchy;
        assert!(!two_sided(&c));
    }
    let half = c.paint.len() / 2;
    c.paint[half..].fill(model_tool::REMOVED);
    assert!(two_sided(&c), "a back that was removed doesn't count");
}

#[test]
fn the_body_leans_from_its_waist() {
    // Mario leans from between his legs, which drags the belt of anyone slimmer to the side
    let c = painted();
    let items = pack::read(&pack::write(&c, 600.).unwrap()).unwrap();
    let geo = &items.last().unwrap().values;
    let high = |v: u32| (v >> 16) as u16 as i16;
    let leans: Vec<usize> = (0..geo.len()).filter(|i| geo[*i] == 0x12).collect();
    assert_eq!(geo[leans[0] + 3] & 0xFF, 0x15, "the hips are drawn leaning");
    let lean = leans[1];
    let bone = lean + 3;
    assert_eq!((geo[bone] & 0xFF, high(geo[bone]), geo[bone + 1]), (0x13, 0, 0), "the chest starts where it leans");
    let j = c.joints();
    let (a, b) = c.model.bounds();
    let waist = ((j[1].y - j[0].y) * 600. / (b.y - a.y)).round() as i16;
    let moved = lean - 5;
    assert_eq!((geo[moved] & 0xFF, high(geo[moved])), (0x11, waist), "{:?}", &geo[moved..bone + 2]);
}

#[test]
fn a_model_with_thousands_of_colors_still_fits_the_game() {
    let (m, p) = figure();
    let (mut points, mut triangles, mut paint) = (vec![], vec![], vec![]);
    for n in 0..20 { // the figure, many times over
        for (t, part) in p.iter().enumerate() {
            triangles.push([0, 1, 2].map(|i| (points.len() + i) as u32));
            points.extend(m.corners(t).map(|c| c + Vec3::Z * n as f32 * 0.01));
            paint.push(*part);
        }
    }
    let count = triangles.len();
    let materials = (0..count).map(|i| Material::plain([i as u8, (i >> 8) as u8 * 16, (i % 7) as u8 * 30])).collect();
    let mut c = Canvas::new(model_tool::model::Model::new(points, triangles, (0..count as u32).collect(), materials));
    c.paint = paint;
    for (stretchy, colors) in [(false, 10), (true, 500)] { // each stiff part needs its own of every color
        c.stretchy = stretchy;
        let items = pack::read(&pack::write(&c, 600.).unwrap()).unwrap();
        assert!(items.len() <= 4096, "{} parts", items.len());
        assert!(items.iter().filter(|i| i.kind == 1).count() > colors, "only {} colors", items.iter().filter(|i| i.kind == 1).count());
    }
}
