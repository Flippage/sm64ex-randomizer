//! Works out which part each bone of a model's own skeleton belongs to, from its name.
use crate::parts::{CHEST, COUNT, HEAD, HIPS};
use glam::Vec3;

pub struct Bone { pub name: String, pub above: Option<usize>, pub at: Vec3 }

#[derive(Clone, Copy, PartialEq)]
enum Kind { Hips, Chest, Head, Shoulder, Arm, Forearm, Hand, Leg, Shin, Foot }

/// Longer words come first: a forearm is also an arm.
const WORDS: [(&str, Kind); 50] = [
    ("forearm", Kind::Forearm), ("lowerarm", Kind::Forearm), ("lower_arm", Kind::Forearm), ("elbow", Kind::Forearm),
    ("shoulder", Kind::Shoulder), ("clavicle", Kind::Shoulder), ("collar", Kind::Shoulder),
    ("hand", Kind::Hand), ("wrist", Kind::Hand), ("finger", Kind::Hand), ("thumb", Kind::Hand), ("index", Kind::Hand), ("pinky", Kind::Hand),
    ("foot", Kind::Foot), ("ankle", Kind::Foot), ("toe", Kind::Foot),
    ("shin", Kind::Shin), ("knee", Kind::Shin), ("calf", Kind::Shin), ("lowerleg", Kind::Shin), ("lower_leg", Kind::Shin),
    ("thigh", Kind::Leg), ("leg", Kind::Leg), ("arm", Kind::Arm),
    ("head", Kind::Head), ("neck", Kind::Head), ("hair", Kind::Head), ("eye", Kind::Head), ("jaw", Kind::Head), ("chin", Kind::Head), ("mouth", Kind::Head),
    ("nose", Kind::Head), ("face", Kind::Head), ("brow", Kind::Head), ("cheek", Kind::Head), ("tongue", Kind::Head), ("lip", Kind::Head), ("ear", Kind::Head), ("hat", Kind::Head),
    ("chest", Kind::Chest), ("spine", Kind::Chest), ("stomach", Kind::Chest), ("torso", Kind::Chest), ("breast", Kind::Chest), ("belly", Kind::Chest),
    ("hips", Kind::Hips), ("pelvis", Kind::Hips), ("waist", Kind::Hips), ("hip", Kind::Hips), ("cog", Kind::Hips),
];

fn kind(name: &str) -> Option<(Kind, usize)> {
    let edge = |i: usize| {
        // short words have to stand on their own: "ear" isn't in "gear", but "LarmA" is an arm
        let before = &name.as_bytes()[..i];
        match before { [] => true, [.., c] if !c.is_ascii_alphabetic() => true, [c] => b"lr".contains(c), [.., b, c] => b"lr".contains(c) && !b.is_ascii_alphabetic() }
    };
    WORDS.iter().find_map(|(word, kind)| name.find(word).filter(|i| word.len() > 3 || edge(*i) || matches!(kind, Kind::Arm | Kind::Leg | Kind::Foot)).map(|i| (*kind, i)))
}

/// Whether a bone is on the left, by its name.
fn left(name: &str, word: usize) -> Option<bool> {
    if name.contains("left") { return Some(true); }
    if name.contains("right") { return Some(false); }
    let side = |c: u8| match c { b'l' => Some(true), b'r' => Some(false), _ => None };
    let b = name.as_bytes();
    let alone = |i: usize| (i == 0 || !b[i - 1].is_ascii_alphabetic()) && (i + 1 == b.len() || i + 1 == word || !b[i + 1].is_ascii_alphabetic());
    (0..b.len()).rev().find_map(|i| side(b[i]).filter(|_| alone(i)))
}

/// The part for each bone. Bones that say nothing go with the one above them. Nothing at all if the names don't help.
pub fn parts(bones: &[Bone]) -> Vec<Option<usize>> {
    let names: Vec<String> = bones.iter().map(|b| b.name.to_lowercase()).collect();
    let kinds: Vec<_> = names.iter().map(|n| kind(n)).collect();
    if !kinds.iter().flatten().any(|k| matches!(k.0, Kind::Arm | Kind::Leg | Kind::Forearm | Kind::Shin | Kind::Hand | Kind::Foot)) { return vec![None; bones.len()]; }
    let mut out: Vec<Option<usize>> = vec![None; bones.len()];
    let mut done = vec![false; bones.len()];
    for start in 0..bones.len() {
        // from the top down, so that a second arm bone knows about the first
        let mut line = vec![start];
        while let Some(above) = bones[line[line.len() - 1]].above.filter(|a| *a < bones.len() && !line.contains(a)) { line.push(above); }
        for i in line.into_iter().rev() {
            if std::mem::replace(&mut done[i], true) { continue; }
            let above = bones[i].above.and_then(|a| out.get(a).copied().flatten()).unwrap_or(HIPS);
            let Some((kind, word)) = kinds[i] else { out[i] = Some(above); continue };
            let side = if left(&names[i], word).unwrap_or(bones[i].at.x >= 0.) { 0 } else { 3 };
            out[i] = Some(match kind {
                Kind::Hips => HIPS,
                Kind::Chest | Kind::Shoulder => CHEST,
                Kind::Head => HEAD,
                Kind::Arm => if above == 3 + side || above == 4 + side { 4 + side } else { 3 + side },
                Kind::Forearm => 4 + side,
                Kind::Hand => 5 + side,
                Kind::Leg => if above == 9 + side || above == 10 + side { 10 + side } else { 9 + side },
                Kind::Shin => 10 + side,
                Kind::Foot => 11 + side,
            });
        }
    }
    out
}

/// Where each part starts: its bone closest to the top.
pub fn joints(bones: &[Bone], parts: &[Option<usize>]) -> [Option<Vec3>; COUNT] {
    std::array::from_fn(|p| {
        if p == HIPS { return None; } // that's between the legs
        (0..bones.len()).filter(|i| parts[*i] == Some(p) && bones[*i].above.is_none_or(|a| parts.get(a).copied().flatten() != Some(p))).map(|i| bones[i].at).next()
    })
}
