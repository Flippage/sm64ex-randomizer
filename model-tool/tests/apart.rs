use glam::{vec3, Vec3};
use model_tool::{apart::Apart, model::{self, Model}, paint::Canvas, REMOVED};

/// One box as text for an .obj file. Every box has its own eight corners.
fn text(boxes: &[(&str, [f32; 3], [f32; 3])]) -> String {
    let mut out = String::new();
    for (n, (name, a, b)) in boxes.iter().enumerate() {
        out += &format!("o {name}\n");
        for i in 0..8 { let v = |x: usize| if i >> x & 1 == 1 { b[x] } else { a[x] }; out += &format!("v {} {} {}\n", v(0), v(1), v(2)); }
        for q in [[0, 2, 3, 1], [4, 5, 7, 6], [0, 1, 5, 4], [2, 6, 7, 3], [0, 4, 6, 2], [1, 3, 7, 5]] {
            for t in [[q[0], q[1], q[2]], [q[0], q[2], q[3]]] { let [a, b, c] = t.map(|c| c + n * 8 + 1); out += &format!("f {a} {b} {c}\n"); }
        }
    }
    out
}

fn open(name: &str, boxes: &[(&str, [f32; 3], [f32; 3])]) -> Model {
    let at = std::env::temp_dir().join(format!("apart-{}-{name}", std::process::id()));
    std::fs::create_dir_all(&at).unwrap();
    std::fs::write(at.join("m.obj"), text(boxes)).unwrap();
    let m = model::open(&at.join("m.obj")).unwrap();
    std::fs::remove_dir_all(at).unwrap();
    m
}

/// A body with a head joined on, two hands for the same wrist, one of which has a sword, and a shield in the middle of it all.
fn hero(name: &str) -> Canvas {
    Canvas::new(open(name, &[
        ("body", [-3., 0., -2.], [3., 10., 2.]), ("head", [-3., 10., -2.], [3., 15., 2.]),
        ("fist", [3., 0., -2.], [5., 10., 2.]), ("open", [3., 0., -2.], [6., 10., 2.]),
        ("sword", [5., 0., -2.], [5.5, 10., 9.]), ("shield", [-4., 3., -1.], [4., 9., 1.]),
    ]))
}
const HEAD: usize = 12;
const FIST: usize = 24;
const OPEN: usize = 36;
const SHIELD: usize = 60;

fn make(c: &Canvas) -> Apart { Apart::new(&c.model, |t| c.piece_of(t)) }

fn shown(c: &Canvas, a: &Apart, t: usize) -> (Vec3, Vec3) {
    a.whole(t).into_iter().flat_map(|t| c.model.corners(t).map(|p| p + a.offset(t))).fold((Vec3::MAX, Vec3::MIN), |(a, b), p| (a.min(p), b.max(p)))
}

#[test]
fn extras_are_shown_beside_the_body() {
    let c = hero("beside");
    let a = make(&c);
    assert!(a.is_home(0) && a.is_home(HEAD), "what's joined to the body stays");
    assert!(a.is_home(OPEN) && !a.is_home(FIST), "one hand stays, the one without an item");
    assert_eq!(a.count(&c.model), 3);
    // nothing overlaps from the front
    let all: Vec<_> = [0, HEAD, OPEN, FIST, 48, SHIELD].map(|t| shown(&c, &a, t)).into();
    for i in 0..all.len() { for j in 0..i {
        let ((a, b), (c, d)) = (all[i], all[j]);
        assert!(b.x <= c.x + 1e-3 || d.x <= a.x + 1e-3 || b.y <= c.y + 1e-3 || d.y <= a.y + 1e-3, "{i} and {j}");
    } }
}

#[test]
fn spreading_leaves_the_model_alone() {
    let c = hero("alone");
    let before = c.model.points.clone();
    let _ = make(&c);
    assert_eq!(before, c.model.points);
}

#[test]
fn the_mouse_finds_things_where_they_are_shown() {
    let c = hero("mouse");
    let a = make(&c);
    let (low, high) = shown(&c, &a, SHIELD);
    let hit = a.hit(&c.model, ((low + high) / 2.).with_z(100.), -Vec3::Z).unwrap();
    assert_eq!(a.thing_of(hit.0), a.thing_of(SHIELD));
    // and not where it really is
    assert_eq!(a.thing_of(a.hit(&c.model, vec3(0.1, 6.2, 100.), -Vec3::Z).unwrap().0), a.thing_of(0));
}

#[test]
fn hands_can_be_swapped() {
    let c = hero("swap");
    let mut a = make(&c);
    let spot = a.offset(FIST);
    a.swap(FIST);
    assert!(a.is_home(FIST) && !a.is_home(OPEN));
    assert_eq!(a.offset(OPEN), spot);
    a.swap(SHIELD);
    assert!(a.is_home(SHIELD) && a.offset(SHIELD) == Vec3::ZERO);
    a.swap(SHIELD);
    assert!(!a.is_home(SHIELD));
    assert!(!a.can_swap(0) && a.can_swap(SHIELD));
    a.swap(0);
    assert!(a.is_home(0), "the body stays");
}

#[test]
fn extras_can_be_removed_and_undone() {
    let mut c = hero("remove");
    let a = make(&c);
    c.begin();
    c.stroke(&a.extras(&c.model), REMOVED, false);
    c.end();
    assert_eq!(c.paint.iter().filter(|p| **p == REMOVED).count(), 36);
    assert_eq!(a.count(&c.model), 0);
    // opened again, it's the hand that was kept
    assert!(make(&c).is_home(OPEN));
    c.undo();
    assert_eq!(a.count(&c.model), 3);
}

#[test]
fn a_file_with_one_object_spreads_its_loose_pieces() {
    let mut boxes = text(&[("body", [-3., 0., -2.], [3., 10., 2.]), ("x", [0., 1., 0.], [1., 2., 1.])]);
    boxes = boxes.replace("o x\n", "");
    let at = std::env::temp_dir().join(format!("apart-{}-one.obj", std::process::id()));
    std::fs::write(&at, boxes).unwrap();
    let c = Canvas::new(model::open(&at).unwrap());
    std::fs::remove_file(at).unwrap();
    let a = make(&c);
    assert_eq!(a.count(&c.model), 1);
}
