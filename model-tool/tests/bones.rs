//! Models that bring their own skeleton.
mod common;
use common::near;
use glam::{vec3, Vec3};
use model_tool::{bones::{self, Bone}, model, pack, paint::Canvas, skeleton::Skeleton, UNPAINTED};
use std::fs;

fn bone(name: &str, above: Option<usize>, at: [f32; 3]) -> Bone { Bone { name: name.into(), above, at: at.into() } }

fn named(bones: &[Bone]) -> Vec<Option<usize>> { bones::parts(bones) }

#[test]
fn bones_are_understood_by_name() {
    // three common ways to name the same arm and leg
    for names in [
        ["center", "chest_jnt", "neck_jnt", "Lshoulder_jnt", "LarmA_jnt", "LarmB_jnt", "cl_LhandA", "Lclotch_jnt", "LlegA_jnt", "LlegB_jnt", "Lfoot_jnt", "Ltoe_jnt"],
        ["mixamorig:Hips", "mixamorig:Spine", "mixamorig:Neck", "mixamorig:LeftShoulder", "mixamorig:LeftArm", "mixamorig:LeftForeArm", "mixamorig:LeftHand", "x", "mixamorig:LeftUpLeg", "mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase"],
        ["pelvis", "spine.001", "head", "clavicle.L", "upper_arm.L", "forearm.L", "hand.L", "hip.L", "thigh.L", "shin.L", "foot.L", "toe.L"],
    ] {
        let above = [None, Some(0), Some(1), Some(1), Some(3), Some(4), Some(5), Some(0), Some(7), Some(8), Some(9), Some(10)];
        let b: Vec<Bone> = names.iter().zip(above).enumerate().map(|(i, (n, a))| bone(n, a, [1., i as f32, 0.])).collect();
        let want = [0, 1, 2, 1, 3, 4, 5, 0, 9, 10, 11, 11].map(Some);
        assert_eq!(named(&b), want, "{names:?}");
    }
}

#[test]
fn the_right_side_is_told_from_the_left() {
    let b = [bone("root", None, [0.; 3]), bone("RarmA_jnt", Some(0), [0.; 3]), bone("arm_r", Some(0), [0.; 3]), bone("RightUpLeg", Some(0), [0.; 3]), bone("arm", Some(0), [-3., 0., 0.])];
    assert_eq!(named(&b), [Some(0), Some(6), Some(6), Some(12), Some(6)]);
}

/// Peach in Mario Party 8: every bone comes twice, legs are feet and feet are shoes.
#[test]
fn doubled_bones_and_legs_called_feet_are_understood() {
    let b: Vec<Bone> = [
        ("root", None, [0., 0., 0.]), ("root_body", Some(0), [0., 106., 0.]), ("ske_body", Some(1), [0., 106., 0.]),
        ("root_L_arm1", Some(2), [15., 127., 0.]), ("ske_L_arm1", Some(3), [15., 127., 0.]), ("eff_L_arm1", Some(4), [34., 127., 0.]),
        ("root_L_arm2", Some(4), [34., 127., 0.]), ("ske_L_arm2", Some(6), [34., 127., 0.]), ("root_L_hand", Some(7), [53., 127., 0.]),
        ("ske_l_arm_child2", Some(7), [51., 127., 0.]), ("ske_l_arm_child1", Some(4), [31., 127., 0.]),
        ("root_neck", Some(2), [0., 133., 0.]),
        ("root_R_foot", Some(0), [-4., 84., 0.]), ("ske_R_foot1", Some(12), [-4., 84., 0.]), ("ske_R_foot2", Some(13), [-4., 53., 0.]),
        ("eff_R_foot", Some(14), [-4., 0., 0.]), ("root_R_shoe", Some(14), [-4., 12., 0.]), ("ske_R_shoe2", Some(16), [-4., 2., 6.]),
    ].map(|(n, a, at)| bone(n, a, at)).into();
    let want = [0, 1, 1, 3, 3, 3, 4, 4, 5, 4, 3, 2, 12, 12, 13, 13, 14, 14].map(Some);
    let parts = named(&b);
    assert_eq!(parts, want);
    let j = bones::joints(&b, &parts, &[]);
    assert_eq!([j[4], j[13], j[14]], [Some(vec3(34., 127., 0.)), Some(vec3(-4., 53., 0.)), Some(vec3(-4., 12., 0.))]);
}

/// Smash Bros. calls the upper arm a shoulder and the forearm an arm, and has one bone for both legs together.
#[test]
fn arms_called_shoulders_and_a_bone_for_both_legs_are_understood() {
    let b: Vec<Bone> = [
        ("Hip", None, [0., 5., 0.]), ("Waist", Some(0), [0., 6., 0.]), ("Bust", Some(1), [0., 8., 0.]), ("ClavicleC", Some(2), [0., 9., 0.]),
        ("ClavicleL", Some(3), [1., 9., 0.]), ("ShoulderL", Some(4), [2., 9., 0.]), ("ArmL", Some(5), [4., 9., 0.]), ("HandL", Some(6), [6., 9., 0.]),
        ("LegC", Some(0), [0., 5., 0.]), ("LegR", Some(8), [-1., 4., 0.]), ("KneeR", Some(9), [-1., 2., 0.]), ("LegL", Some(8), [1., 4., 0.]), ("KneeL", Some(11), [1., 2., 0.]), ("FootL", Some(12), [1., 0., 0.]),
    ].map(|(n, a, at)| bone(n, a, at)).into();
    assert_eq!(named(&b), [0, 0, 1, 1, 1, 3, 4, 5, 0, 12, 13, 9, 10, 11].map(Some));
}

/// Falco has an extra elbow bone that nothing hangs from. His arms are still named the Smash Bros. way.
#[test]
fn an_extra_elbow_doesnt_hide_the_upper_arm() {
    let b: Vec<Bone> = [
        ("Bust", None, [0., 8., 0.]), ("ClavicleL", Some(0), [1., 9., 0.]), ("ShoulderL", Some(1), [2., 9., 0.]), ("ArmL", Some(2), [4., 9., 0.]),
        ("HandL", Some(3), [6., 9., 0.]), ("H_ElbowL", Some(3), [4., 9., 0.]),
    ].map(|(n, a, at)| bone(n, a, at)).into();
    assert_eq!(named(&b), [1, 1, 3, 4, 5, 4].map(Some));
}

/// Mr. Game & Watch has one beside his forearm, called an arm as well.
#[test]
fn an_extra_arm_doesnt_hide_the_upper_arm() {
    let b: Vec<Bone> = [
        ("Bust", None, [0., 8., 0.]), ("ClavicleL", Some(0), [1., 9., 0.]), ("ShoulderL", Some(1), [2., 9., 0.]), ("ArmL", Some(2), [4., 9., 0.]),
        ("HandL", Some(3), [6., 9., 0.]), ("H_ArmL", Some(2), [4., 9., 0.]), ("LegL", Some(0), [1., 4., 0.]), ("KneeL", Some(6), [1., 2., 0.]), ("FootL", Some(7), [1., 0., 0.]),
    ].map(|(n, a, at)| bone(n, a, at)).into();
    assert_eq!(named(&b)[..5], [1, 1, 3, 4, 5].map(Some));
}

#[test]
fn a_tie_isnt_part_of_the_neck() {
    let b: Vec<Bone> = [("Hip", None, [0., 5., 0.]), ("Bust", Some(0), [0., 8., 0.]), ("Neck", Some(1), [0., 9., 0.]), ("Necktie", Some(1), [0., 9., 1.]), ("S_Necktie2", Some(3), [0., 7., 1.]), ("ArmL", Some(1), [2., 9., 0.])]
        .map(|(n, a, at)| bone(n, a, at)).into();
    assert_eq!(named(&b), [0, 1, 2, 1, 1, 3].map(Some));
}

/// Yoshi in Super Mario Odyssey: the side comes right after the word, with a number behind it.
#[test]
fn a_side_right_after_the_word_counts() {
    let b = [bone("root", None, [0.; 3]), bone("ArmR1", Some(0), [2., 0., 0.]), bone("HandR", Some(1), [3., 0., 0.]), bone("LegL1", Some(0), [-1., 0., 0.]), bone("Armor", Some(0), [1., 0., 0.])];
    assert_eq!(named(&b), [0, 6, 8, 9, 3].map(Some));
}

/// Fox has bones for his faces on the floor, before the rest of him, and nothing follows them.
#[test]
fn a_joint_comes_from_the_bone_that_moves_the_most() {
    let b = [bone("Top", None, [0.; 3]), bone("FacePattern", Some(0), [0.; 3]), bone("BlinkM", Some(1), [0.; 3]), bone("FaceM", Some(1), [0.; 3]), bone("Hip", Some(0), [0., 5., 0.]), bone("Neck", Some(4), [0., 9., 0.]), bone("Head", Some(5), [0., 10., 0.]), bone("LArm", Some(4), [2., 8., 0.])];
    assert_eq!(bones::joints(&b, &named(&b), &[0., 0., 0., 0., 5., 0., 3., 1.])[2], Some(vec3(0., 9., 0.)));
}

/// Yoshi's shell says that every bone is in the middle, which would undo what the rest of him says.
#[test]
fn a_skin_that_puts_all_bones_in_the_middle_says_nothing_about_them() {
    let s = arm();
    let from = s.find("<controller").unwrap();
    let to = s.find("</controller>").unwrap() + "</controller>".len();
    let mut shell = s[from..to].to_string();
    for id in ["k", "n", "q", "w"] { shell = shell.replace(&format!("id=\"{id}\""), &format!("id=\"{id}2\"")).replace(&format!("\"#{id}\""), &format!("\"#{id}2\"")); }
    let at = shell.find("<float_array count=\"48\">").unwrap() + 24;
    let end = at + shell[at..].find('<').unwrap();
    shell.replace_range(at..end, &"1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1 ".repeat(3));
    let s = s.replace("</controller>", &format!("</controller>{shell}")).replace("<node id=\"b0\"", "<node id=\"s\"><instance_controller url=\"#k2\"/></node><node id=\"b0\"");
    let c = Canvas::new(open("shell", &s).unwrap());
    assert!(near(c.joints()[4], vec3(6., 14., 0.), 0.01), "{}", c.joints()[4]);
}

#[test]
fn a_skeleton_that_says_nothing_is_left_alone() {
    assert_eq!(named(&[bone("a", None, [0.; 3]), bone("b", Some(0), [0.; 3])]), [None, None]);
}

/// An arm of two halves in one skin, the second in front twice, and one flat face without bones.
fn arm() -> String {
    let mut p = String::new();
    for x in [3., 5., 6., 7., 9.] { for (y, z) in [(-1, -1), (1, -1), (1, 1), (-1, 1)] { p += &format!("{x} {} {z} ", 14 + y); } }
    let mut order = String::new();
    let mut count = 0;
    for ring in 0..4 { for i in 0..4 {
        let (a, b) = (ring * 4 + i, ring * 4 + (i + 1) % 4);
        for t in [[a, b, b + 4], [a, b + 4, a + 4]] { for c in t { order += &format!("{c} 0 "); } count += 1; }
    } }
    order = order.clone() + &order; // the same surface once more
    count *= 2;
    let weights: String = (0..5).flat_map(|ring| [if ring < 2 { "1 0 " } else if ring == 2 { "2 0 " } else { "2 0 " }; 4]).collect();
    let back = |x: f32| format!("1 0 0 {} 0 1 0 -14 0 0 1 0 0 0 0 1 ", -x);
    format!(r##"<?xml version="1.0"?><COLLADA xmlns="http://www.collada.org/2005/11/COLLADASchema" version="1.4.1"><asset><up_axis>Y_UP</up_axis></asset>
<library_images><image id="i"><init_from>p.png</init_from></image><image id="j"><init_from>../p.png</init_from></image></library_images>
<library_effects><effect id="e"><profile_COMMON><newparam sid="s"><surface type="2D"><init_from>i</init_from></surface></newparam><newparam sid="t"><sampler2D><source>s</source></sampler2D></newparam>
<technique sid="c"><blinn><diffuse><texture texture="t" texcoord="U"/></diffuse></blinn></technique></profile_COMMON></effect></library_effects>
<library_materials><material id="m"><instance_effect url="#e"/></material></library_materials>
<library_geometries><geometry id="g"><mesh><source id="p"><float_array count="60">{p}</float_array><technique_common><accessor count="20" source="#x" stride="3"/></technique_common></source>
<source id="u"><float_array count="2">0.25 0.25</float_array><technique_common><accessor count="1" source="#y" stride="2"/></technique_common></source>
<vertices id="v"><input semantic="POSITION" source="#p"/></vertices><polylist count="{count}" material="M"><input offset="0" semantic="VERTEX" source="#v"/><input offset="1" semantic="TEXCOORD" source="#u" set="0"/>
<vcount>{}</vcount><p>{order}</p></polylist></mesh></geometry></library_geometries>
<library_controllers><controller id="k"><skin source="#g"><bind_shape_matrix>1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1</bind_shape_matrix>
<source id="n"><Name_array count="3">b0 b1 b2</Name_array></source><source id="q"><float_array count="48">{}{}{}</float_array></source><source id="w"><float_array count="1">1</float_array></source>
<joints><input semantic="JOINT" source="#n"/><input semantic="INV_BIND_MATRIX" source="#q"/></joints>
<vertex_weights count="20"><input semantic="JOINT" offset="0" source="#n"/><input semantic="WEIGHT" offset="1" source="#w"/><vcount>{}</vcount><v>{weights}</v></vertex_weights></skin></controller></library_controllers>
<library_visual_scenes><visual_scene id="z"><node id="a"><instance_controller url="#k"><bind_material><technique_common><instance_material symbol="M" target="#m"/></technique_common></bind_material></instance_controller></node>
<node id="b0" name="chest" sid="b0" type="JOINT"><node id="b1" name="LarmA" sid="b1" type="JOINT"><translate>3 0 0</translate><node id="b2" name="LarmB" sid="b2" type="JOINT"/></node></node></visual_scene></library_visual_scenes>
<scene><instance_visual_scene url="#z"/></scene></COLLADA>"##, "3 ".repeat(count), back(0.), back(3.), back(6.), "1 ".repeat(20))
}

fn open(name: &str, text: &str) -> Result<model::Model, String> {
    let d = std::env::temp_dir().join(format!("model-tool-{}-{name}", std::process::id()));
    fs::create_dir_all(&d).unwrap();
    image::RgbaImage::from_pixel(4, 4, image::Rgba([7, 8, 9, 255])).save(d.join("p.png")).unwrap();
    fs::write(d.join("m.dae"), text).unwrap();
    model::open(&d.join("m.dae"))
}

#[test]
fn dae_opens_with_its_picture_paint_and_joints() {
    let m = open("dae", &arm()).unwrap();
    assert_eq!(m.triangles.len(), 32, "exact doubles are left out");
    let look = &m.materials[m.material[0] as usize];
    assert_eq!(look.picture.as_ref().unwrap().get_pixel(0, 0).0, [7, 8, 9, 255]);
    assert_eq!(m.uv[m.triangles[0][0] as usize].y, 0.75, "pictures start at the top");
    // it's a round limb, so its light is smooth or at least points outward
    for t in 0..32 { for c in m.triangles[t] { let p = m.points[c as usize]; assert!(m.normals[c as usize].dot(p - vec3(p.x, 14., 0.)) > 0.); } }
    let c = Canvas::new(m);
    for t in 0..32 { assert_eq!(c.paint[t], if c.model.middle(t).x < 5.5 { 3 } else { 4 }, "{t}"); }
    assert!(near(c.joints()[3], vec3(3., 14., 0.), 0.01) && near(c.joints()[4], vec3(6., 14., 0.), 0.01));
}

/// The same arm, but the node above it all tips it over, and only the bones know about that.
fn tipped() -> String {
    let tip = "<matrix>1 0 0 0 0 0 -1 0 0 1 0 0 0 0 0 1</matrix>";
    // where the bones are after tipping: (x, 0, 14), so back again is (x, z, -y)
    let back = |x: f32, y: f32| format!("1 0 0 {} 0 0 1 {} 0 -1 0 0 0 0 0 1 ", -x, -y);
    let old = |x: f32| format!("1 0 0 {} 0 1 0 -14 0 0 1 0 0 0 0 1 ", -x);
    let mut s = arm().replace("Y_UP", "Z_UP").replace(r##"<node id="a">"##, &format!(r##"<node id="a">{tip}"##));
    for x in [0., 3., 6.] { s = s.replacen(&old(x), &back(x, 14.), 1); }
    s
}

#[test]
fn a_body_lying_beside_its_own_bones_is_stood_up() {
    let c = Canvas::new(open("tipped", &tipped()).unwrap());
    let (low, high) = c.model.bounds();
    assert!(near(low, vec3(3., 13., -1.), 0.01) && near(high, vec3(9., 15., 1.), 0.01), "{low} {high}");
    assert!(near(c.joints()[3], vec3(3., 14., 0.), 0.01) && near(c.joints()[4], vec3(6., 14., 0.), 0.01));
}

/// Eyes often hang from a bone at the very bottom, which fits just as well lying down.
#[test]
fn every_shape_stands_up_together() {
    let mut s = tipped();
    let cut = |s: &str, from: &str, to: &str| { let i = s.find(from).unwrap(); s[i..i + s[i..].find(to).unwrap() + to.len()].to_string() };
    let skin = cut(&s, "<controller id=\"k\"", "</controller>");
    let eye = skin.replace("id=\"k\"", "id=\"k2\"").replace("b0 b1 b2", "low low low").replace("INV_BIND_MATRIX", "NONE").replace("id=\"n\"", "id=\"n2\"").replace("#n\"", "#n2\"");
    s = s.replace(&skin, &format!("{skin}{eye}"));
    let node = cut(&s, "<node id=\"a\">", "</node>");
    s = s.replace(&node, &format!("{node}{}<node id=\"low\" name=\"eye\" sid=\"low\" type=\"JOINT\"/>", node.replace("id=\"a\"", "id=\"a2\"").replace("#k", "#k2").replace("symbol=\"M\"", "symbol=\"N\"")));
    let c = open("together", &s).unwrap();
    let (low, high) = c.bounds();
    assert!(c.triangles.len() > 32, "both are there");
    assert!(near(low, vec3(3., 13., -1.), 0.01) && near(high, vec3(9., 15., 1.), 0.01), "{low} {high}");
}

/// Joints that came from the skeleton aren't the user's choice, so paint saved with a wrong guess gets the better one.
#[test]
fn joints_taken_from_bones_are_taken_again_when_opened() {
    let mut old = Canvas::new(open("again", &arm()).unwrap());
    old.move_joint(4, vec3(3., 14., 0.), false); // the other bone
    old.move_joint(3, vec3(3.5, 14., 0.), false); // by hand
    let mut new = Canvas::new(open("again", &arm()).unwrap());
    new.restore(&old.save("m.dae")).unwrap();
    assert!(near(new.joints()[4], vec3(6., 14., 0.), 0.01), "{}", new.joints()[4]);
    assert!(near(new.joints()[3], vec3(3.5, 14., 0.), 0.01));
}

#[test]
fn dae_only_reads_pictures_next_to_it() {
    let m = open("dae-away", &arm().replace("<init_from>i<", "<init_from>j<")).unwrap();
    assert!(m.materials[m.material[0] as usize].picture.is_none());
}

/// Wario-Man: each point has its place in the picture, so the triangles don't mention it.
#[test]
fn picture_places_can_belong_to_the_points() {
    let places = "0.25 0.75 ".repeat(20);
    let s = arm().replace("<float_array count=\"2\">0.25 0.25</float_array>", &format!("<float_array count=\"40\">{places}</float_array>"))
        .replace("<input offset=\"1\" semantic=\"TEXCOORD\" source=\"#u\" set=\"0\"/>", "<input offset=\"1\" semantic=\"OTHER\" source=\"#u\"/>")
        .replace("<input semantic=\"POSITION\" source=\"#p\"/>", "<input semantic=\"POSITION\" source=\"#p\"/><input semantic=\"TEXCOORD\" source=\"#u\"/>");
    let m = open("points", &s).unwrap();
    assert_eq!(m.uv[m.triangles[0][0] as usize].to_array(), [0.25, 0.25]);
}

/// Files of Smash Bros. models say Z is up, when it's Y.
#[test]
fn a_file_that_is_wrong_about_up_stands_like_its_skeleton() {
    let more = r#"<node name="head" type="JOINT"><translate>0 20 0</translate></node><node name="Lfoot" type="JOINT"/><node name="Rfoot" type="JOINT"/><node id="b0""#;
    for said in ["Y_UP", "Z_UP"] {
        let m = open(said, &arm().replace("Y_UP", said).replace("<node id=\"b0\"", more)).unwrap();
        let (low, high) = m.bounds();
        assert!(near(low, vec3(3., 13., -1.), 0.01) && near(high, vec3(9., 15., 1.), 0.01), "{said}: {low} {high}");
    }
}

/// Sonic's eyes: the picture has holes, but the model says that the surface is solid.
#[test]
fn a_solid_surface_has_no_holes() {
    let d = std::env::temp_dir().join(format!("model-tool-{}-solid", std::process::id()));
    fs::create_dir_all(&d).unwrap();
    image::RgbaImage::from_pixel(4, 4, image::Rgba([255, 255, 255, 0])).save(d.join("eye.png")).unwrap();
    for (clear, alpha) in [("", 0), ("<transparent opaque=\"A_ONE\"><color>1 1 1 1</color></transparent>", 255), ("<transparent opaque=\"A_ONE\"><texture texture=\"t\" texcoord=\"U\"/></transparent>", 0)] {
        let m = open("solid", &arm().replace("<init_from>p.png<", "<init_from>eye.png<").replace("</diffuse>", &format!("</diffuse>{clear}"))).unwrap();
        assert_eq!(m.materials[m.material[0] as usize].picture.as_ref().unwrap().get_pixel(0, 0)[3], alpha, "{clear}");
    }
}

#[test]
fn pictures_may_be_in_a_folder_next_to_the_model() {
    open("folder", &arm()).unwrap();
    let d = std::env::temp_dir().join(format!("model-tool-{}-folder", std::process::id()));
    fs::create_dir_all(d.join("images")).unwrap();
    fs::copy(d.join("p.png"), d.join("images/q.png")).unwrap();
    for (place, there) in [("./images/q.png", true), ("images\\q.png", true), ("images/../../q.png", false), ("/images/q.png", false)] {
        let m = open("folder", &arm().replace("<init_from>i<", "<init_from>place<").replace("<image id=\"i\">", &format!("<image id=\"place\"><init_from>{place}</init_from></image><image id=\"i\">"))).unwrap();
        assert_eq!(m.materials[m.material[0] as usize].picture.is_some(), there, "{place}");
    }
}

#[test]
fn a_broken_dae_is_refused_in_plain_words() {
    for (i, bad) in ["hello", "<COLLADA>", "<COLLADA/>", &arm()[..2500], &arm().replace("0 0 1 0", "9999 7 1 "), &arm().replace("1 0 2 0", "-4 x")].iter().enumerate() {
        if let Err(e) = open(&format!("bad{i}"), bad) { assert!(e.contains("dae") || e.contains("shape"), "{e}"); }
    }
    let bomb = arm().replace("?>", "?><!DOCTYPE a [<!ENTITY b \"bbbbbbbbbb\">]>");
    assert!(open("bomb", &bomb).is_err(), "nothing useful needs its own entities");
}

#[test]
fn joints_from_bones_turn_with_the_model() {
    let mut c = Canvas::new(open("turn", &arm()).unwrap());
    c.turn(false);
    assert!(near(c.joints()[4], vec3(0., 14., -6.), 0.01), "{}", c.joints()[4]);
}

/// How far the outside of a bent elbow is from being closed.
fn worst_hole(c: &Canvas) -> f32 {
    let s = Skeleton::new(c.joints());
    let (low, high) = c.model.bounds();
    let scale = 600. / (high.y - low.y);
    let frames = s.frames();
    let mut bend = [0.; 15];
    bend[4] = 1.2;
    let pose = s.pose(&bend);
    let mut all: Vec<[Vec3; 3]> = vec![];
    for (part, corners) in pack::corners(&pack::read(&pack::write(c, 600.).unwrap()).unwrap()) {
        let world: Vec<Vec3> = corners.iter().map(|l| pose[part].transform_point3(frames[part].0 * (*l / scale) + frames[part].1)).collect();
        all.extend(world.chunks_exact(3).map(|t| [t[0], t[1], t[2]]));
    }
    // look at the joint from all around, on the plane it bends in
    let hits = |from: Vec3, way: Vec3| all.iter().any(|[a, b, c]| {
        let (e, f) = (*b - *a, *c - *a);
        let p = way.cross(f);
        let d = e.dot(p);
        if d.abs() < 1e-9 { return false; }
        let s = from - *a;
        let (u, q) = (s.dot(p) / d, s.cross(e));
        let v = way.dot(q) / d;
        u >= -1e-3 && v >= -1e-3 && u + v <= 1.001 && f.dot(q) / d > 0.
    });
    let j = c.joints()[4];
    let missed = (0..360).filter(|i| { let a = (*i as f32).to_radians(); !hits(j + vec3(0., 0., 0.01), vec3(a.cos(), 0.02, a.sin())) }).count();
    missed as f32
}

#[test]
fn a_bent_joint_has_no_gap() {
    let mut c = Canvas::new(open("gap", &arm()).unwrap());
    (c.fill_gaps, c.stretchy) = (false, false);
    let open_ends = 100.; // both ends of this test arm are open
    let before = worst_hole(&c);
    c.fill_gaps = true;
    let after = worst_hole(&c);
    assert!(before > after + 20., "{before} {after}");
    assert!(after < open_ends, "{after}");
}

#[test]
fn filling_keeps_the_choice_when_saved() {
    let mut c = Canvas::new(open("keep", &arm()).unwrap());
    (c.fill_gaps, c.stretchy) = (false, false);
    let text = c.save("m.dae");
    let mut again = Canvas::new(open("keep", &arm()).unwrap());
    again.restore(&text).unwrap();
    assert!(!again.fill_gaps && !again.stretchy);
    assert!(again.paint.iter().all(|p| *p != UNPAINTED));
}

/// The skin as the game shows it, back in the model's own measure.
fn shown(c: &Canvas, bend: [f32; 15]) -> Vec<[Vec3; 3]> {
    let s = Skeleton::new(c.joints());
    let (low, high) = c.model.bounds();
    let (frames, pose, scale) = (s.frames(), s.pose(&bend), 600. / (high.y - low.y));
    let bones = std::array::from_fn(|p| pose[p] * glam::Affine3A::from_mat3_translation(frames[p].0 / scale, frames[p].1));
    pack::draw_skin(&pack::read(&pack::write(c, 600.).unwrap()).unwrap(), &bones)
}

#[test]
fn stretchy_skin_rests_where_the_model_is() {
    let c = Canvas::new(open("rest", &arm()).unwrap());
    let all = shown(&c, [0.; 15]);
    assert_eq!(all.len(), 32);
    for t in 0..32 { for p in c.model.corners(t) { assert!(all.iter().flatten().any(|q| near(*q, p, 0.01)), "{p}"); } }
}

#[test]
fn stretchy_skin_stays_closed_when_it_bends() {
    // once with the model's own shares, once with paint alone
    for repaint in [false, true] {
        let mut c = Canvas::new(open("bend", &arm()).unwrap());
        if repaint { for t in 0..32 { c.paint[t] = if c.model.middle(t).x < 6.5 { 3 } else { 4 }; } }
        let mut bend = [0.; 15];
        bend[4] = 1.4;
        let all = shown(&c, bend);
        assert!(!near(all[31][0], c.model.corners(31)[0], 0.5), "it did bend");
        let mut edges = std::collections::HashMap::new();
        let key = |p: Vec3| (p * 20.).round().as_ivec3();
        for t in &all { for i in 0..3 { let (a, b) = (key(t[i]), key(t[(i + 1) % 3])); *edges.entry(if a.to_array() < b.to_array() { (a, b) } else { (b, a) }).or_insert(0) += 1; } }
        // only the two open ends of the tube, with four edges each, may be loose
        assert_eq!(edges.values().filter(|n| **n == 1).count(), 8, "{repaint}");
    }
}

#[test]
fn a_corner_between_parts_follows_both() {
    let mut c = Canvas::new(open("both", &arm()).unwrap());
    for t in 0..32 { c.paint[t] = if c.model.middle(t).x < 6. { 3 } else { 4 }; }
    let f = c.follows();
    for (i, p) in c.model.points.iter().enumerate() {
        let want: &[(usize, f32)] = if p.x < 5.5 { &[(3, 1.)] } else if p.x < 6.5 { &[(3, 0.5), (4, 0.5)] } else { &[(4, 1.)] };
        assert_eq!(f[i], want, "{p}");
    }
}

/// How far apart the ankles are when the game stands someone like Mario.
fn standing(s: &Skeleton) -> f32 {
    let f = s.frames();
    let ankle = |top: usize, side: f32| {
        let mut at = s.joints[top].x;
        for (i, out) in model_tool::skeleton::STANDING.into_iter().enumerate() {
            let x = Vec3::new(side * out, -(1. - out * out).sqrt(), 0.);
            let y = -Vec3::Z;
            let now = glam::Mat3::from_cols(x, y, x.cross(y));
            at += (now * f[top + i].0.transpose() * (s.joints[top + i + 1] - s.joints[top + i])).x;
        }
        at
    };
    ankle(9, 1.) - ankle(12, -1.)
}

#[test]
fn big_shoes_get_room() {
    let legs = |hip: f32, thigh: f32, shin: f32| {
        let mut j = [Vec3::ZERO; 15];
        for (top, side) in [(9, 1.), (12, -1.)] { for (i, y) in [0., -thigh, -thigh - shin].into_iter().enumerate() { j[top + i] = Vec3::new(side * hip, y, 0.); } }
        Skeleton::new(j)
    };
    // narrow hips and shoes 90 wide
    let mut luigi = legs(30., 66., 60.);
    assert!(standing(&luigi) < 100.);
    luigi.make_room(90.);
    assert!((standing(&luigi) - 144.).abs() < 8., "{}", standing(&luigi));
    // Mario's own legs are fine as they are
    let mut mario = legs(42., 89., 67.);
    mario.make_room(80.);
    assert_eq!(mario.spread, [0.; 2]);
}
