use model_tool::model;
use std::{fs, path::PathBuf};

fn folder(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("model-tool-{}-{name}", std::process::id()));
    fs::create_dir_all(&d).unwrap();
    d
}
const FACE: &str = "v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nusemtl a\nf 1/1 2/2 3/3\nf 2 4 3\n";

#[test]
fn obj_with_a_color_and_a_picture() {
    let d = folder("obj");
    image::RgbaImage::from_pixel(4, 4, image::Rgba([7, 8, 9, 255])).save(d.join("p.png")).unwrap();
    fs::write(d.join("m.mtl"), "newmtl a\nKd 1 0.5 0\nmap_Kd p.png\n").unwrap();
    fs::write(d.join("m.obj"), format!("mtllib m.mtl\n{FACE}")).unwrap();
    let m = model::open(&d.join("m.obj")).unwrap();
    assert_eq!((m.triangles.len(), m.materials[m.material[0] as usize].color), (2, [255, 128, 0]));
    assert!(m.materials[m.material[0] as usize].picture.is_some());
    assert_eq!(m.uv[m.triangles[0][0] as usize].y, 1., "pictures start at the top");
}

/// 3ds Max can write black for whatever has a picture.
#[test]
fn a_picture_isnt_painted_black() {
    let d = folder("black");
    image::RgbaImage::from_pixel(4, 4, image::Rgba([7, 8, 9, 255])).save(d.join("p.png")).unwrap();
    fs::write(d.join("m.mtl"), "newmtl a\nKd 0 0 0\nmap_Kd p.png\n").unwrap();
    fs::write(d.join("m.obj"), format!("mtllib m.mtl\n{FACE}")).unwrap();
    let m = model::open(&d.join("m.obj")).unwrap();
    assert_eq!(m.materials[m.material[0] as usize].color, [255; 3]);
}

#[test]
fn an_obj_only_reads_pictures_next_to_it() {
    let d = folder("away");
    fs::create_dir_all(d.join("in")).unwrap();
    image::RgbaImage::from_pixel(4, 4, image::Rgba([7, 8, 9, 255])).save(d.join("p.png")).unwrap();
    fs::write(d.join("in/m.mtl"), "newmtl a\nKd 1 1 1\nmap_Kd ../p.png\n").unwrap();
    fs::write(d.join("in/m.obj"), format!("mtllib m.mtl\n{FACE}")).unwrap();
    let m = model::open(&d.join("in/m.obj")).unwrap();
    assert!(m.materials[m.material[0] as usize].picture.is_none());
}

fn glb(json: &str, bin: &[u8]) -> Vec<u8> {
    let mut json = json.to_string();
    while json.len() % 4 != 0 { json.push(' '); }
    let mut f = b"glTF".to_vec();
    for n in [2, (12 + 8 + json.len() + 8 + bin.len()) as u32, json.len() as u32, 0x4E4F534A] { f.extend(n.to_le_bytes()); }
    f.extend(json.bytes());
    for n in [bin.len() as u32, 0x004E4942] { f.extend(n.to_le_bytes()); }
    f.extend(bin);
    f
}

#[test]
fn glb_with_a_moved_node() {
    let d = folder("glb");
    let mut bin: Vec<u8> = [0f32, 0., 0., 1., 0., 0., 0., 1., 0.].iter().flat_map(|f| f.to_le_bytes()).collect();
    for i in [0u16, 1, 2, 0] { bin.extend(i.to_le_bytes()); }
    let json = r#"{"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0,"translation":[0,5,0]}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0},"indices":1,"material":0}]}],"materials":[{"doubleSided":true,"pbrMetallicRoughness":{"baseColorFactor":[1,0,0,1]}}],
"buffers":[{"byteLength":44}],"bufferViews":[{"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":6}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},{"bufferView":1,"componentType":5123,"count":3,"type":"SCALAR"}]}"#;
    fs::write(d.join("m.glb"), glb(json, &bin)).unwrap();
    let m = model::open(&d.join("m.glb")).unwrap();
    assert_eq!((m.points[0].y, m.materials[0].color, m.materials[0].double_sided), (5., [255, 0, 0], true));
    assert!((m.normals[0].z - 1.).abs() < 0.01);
}

#[test]
fn junk_is_refused_in_plain_words() {
    let d = folder("junk");
    for name in ["a.glb", "a.obj", "a.txt"] {
        fs::write(d.join(name), "hello there, not a model").unwrap();
        assert!(!model::open(&d.join(name)).err().expect(name).is_empty());
    }
}

#[test]
fn broken_files_are_refused_and_nothing_stops_working() {
    let d = folder("broken");
    let refused = |name: &str, bytes: &[u8]| {
        fs::write(d.join(name), bytes).unwrap();
        assert!(!model::open(&d.join(name)).err().expect(name).is_empty());
    };
    // points at something that isn't there
    refused("a.glb", &glb(r#"{"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"meshes":[{"primitives":[{"attributes":{"POSITION":0}}]}],
"buffers":[{"byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],"accessors":[{"bufferView":0,"componentType":5126,"count":30000,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}]}"#, &[0; 36]));
    // every level holds the one below it twice
    let many: Vec<String> = (0..60).map(|i| if i == 59 { "{}".into() } else { format!(r#"{{"children":[{0},{0}]}}"#, i + 1) }).collect();
    refused("b.glb", &glb(&format!(r#"{{"asset":{{"version":"2.0"}},"scene":0,"scenes":[{{"nodes":[0]}}],"nodes":[{}]}}"#, many.join(",")), &[]));
    let many: String = (0..60).map(|i| format!(r##"<node id="n{i}"><instance_node url="#n{0}"/><instance_node url="#n{0}"/></node>"##, i + 1)).collect();
    refused("b.dae", format!(r#"<COLLADA><library_visual_scenes><visual_scene>{many}</visual_scene></library_visual_scenes></COLLADA>"#).as_bytes());
    // a corner that starts outside of itself
    refused("c.dae", br##"<COLLADA><library_geometries><geometry id="g"><mesh><source id="s"><float_array>0 0 0 1 0 0 0 1 0</float_array></source>
<vertices id="v"><input semantic="POSITION" source="#s"/></vertices><triangles><input semantic="VERTEX" source="#v" offset="200"/><p>0 1 2</p></triangles></mesh></geometry></library_geometries>
<library_visual_scenes><visual_scene><node><instance_geometry url="#g"/></node></visual_scene></library_visual_scenes></COLLADA>"##);
}

#[test]
fn saved_paint_comes_back_with_its_model_and_is_never_lost() {
    use model_tool::work;
    let d = folder(&format!("work-{:?}", std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos()));
    let at = d.join("m.obj");
    fs::write(&at, FACE).unwrap();
    let mut w = work::open(&at).unwrap();
    assert!(!w.painted);
    w.canvas.paint = vec![3, 4];
    let to = w.save().unwrap();
    assert_eq!(to, d.join("m.obj.paint.json"));
    for path in [&at, &to] {
        let again = work::open(path).unwrap();
        assert_eq!((again.painted, &again.canvas.paint[..], &again.path), (true, &[3, 4][..], &at));
    }
    // paint that doesn't fit any more is put aside instead of overwritten
    let old = fs::read_to_string(&to).unwrap();
    fs::write(&at, format!("{FACE}f 1 2 4\n")).unwrap();
    let mut w = work::open(&at).unwrap();
    assert!(!w.painted);
    assert!(work::open(&to).is_err());
    w.save().unwrap();
    w.save().unwrap();
    assert_eq!(fs::read_to_string(d.join("m.obj.paint.old.json")).unwrap(), old);
    assert_eq!(fs::read_dir(&d).unwrap().count(), 3, "nothing half done stays behind");
}
