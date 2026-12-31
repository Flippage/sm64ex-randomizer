//! Works out which part each bone of a model's own skeleton belongs to, from its name.
use crate::parts::{CHEST, COUNT, HEAD, HIPS};
use glam::Vec3;

pub struct Bone { pub name: String, pub above: Option<usize>, pub at: Vec3 }

#[derive(Clone, Copy, PartialEq)]
enum Kind { Hips, Chest, Head, Shoulder, Arm, Forearm, Hand, Leg, Shin, Foot }

/// Longer words come first: a forearm is also an arm.
const WORDS: [(&str, Kind); 53] = [
    ("necktie", Kind::Chest),
    ("forearm", Kind::Forearm), ("lowerarm", Kind::Forearm), ("lower_arm", Kind::Forearm), ("elbow", Kind::Forearm),
    ("shoulder", Kind::Shoulder), ("clavicle", Kind::Shoulder), ("collar", Kind::Shoulder),
    ("hand", Kind::Hand), ("wrist", Kind::Hand), ("finger", Kind::Hand), ("thumb", Kind::Hand), ("index", Kind::Hand), ("pinky", Kind::Hand),
    ("foot", Kind::Foot), ("ankle", Kind::Foot), ("toe", Kind::Foot), ("shoe", Kind::Foot),
    ("shin", Kind::Shin), ("knee", Kind::Shin), ("calf", Kind::Shin), ("lowerleg", Kind::Shin), ("lower_leg", Kind::Shin),
    ("thigh", Kind::Leg), ("leg", Kind::Leg), ("arm", Kind::Arm),
    ("head", Kind::Head), ("neck", Kind::Head), ("hair", Kind::Head), ("eye", Kind::Head), ("jaw", Kind::Head), ("chin", Kind::Head), ("mouth", Kind::Head),
    ("nose", Kind::Head), ("face", Kind::Head), ("brow", Kind::Head), ("cheek", Kind::Head), ("tongue", Kind::Head), ("lip", Kind::Head), ("ear", Kind::Head), ("hat", Kind::Head),
    ("chest", Kind::Chest), ("spine", Kind::Chest), ("stomach", Kind::Chest), ("torso", Kind::Chest), ("bust", Kind::Chest), ("breast", Kind::Chest), ("belly", Kind::Chest),
    ("hips", Kind::Hips), ("pelvis", Kind::Hips), ("waist", Kind::Hips), ("hip", Kind::Hips), ("cog", Kind::Hips),
];

/// What a name says, and where the word for it starts and ends.
fn kind(name: &str) -> Option<(Kind, usize, usize)> {
    let edge = |i: usize| {
        // short words have to stand on their own: "ear" isn't in "gear", but "LarmA" is an arm
        let before = &name.as_bytes()[..i];
        match before { [] => true, [.., c] if !c.is_ascii_alphabetic() => true, [c] => b"lr".contains(c), [.., b, c] => b"lr".contains(c) && !b.is_ascii_alphabetic() }
    };
    WORDS.iter().find_map(|(word, kind)| name.find(word).filter(|i| word.len() > 3 || edge(*i) || matches!(kind, Kind::Arm | Kind::Leg | Kind::Foot)).map(|i| (*kind, i, i + word.len())))
}

/// Whether a bone is on the left, by its name.
fn left(name: &str, word: usize, end: usize) -> Option<bool> {
    if name.contains("left") { return Some(true); }
    if name.contains("right") { return Some(false); }
    let side = |c: u8| match c { b'l' => Some(true), b'r' => Some(false), _ => None };
    let b = name.as_bytes();
    if let Some(l) = b.get(end).and_then(|c| side(*c)).filter(|_| !b.get(end + 1).is_some_and(|c| c.is_ascii_alphabetic())) { return Some(l); } // ArmL1
    let alone = |i: usize| (i == 0 || !b[i - 1].is_ascii_alphabetic()) && (i + 1 == b.len() || i + 1 == word || !b[i + 1].is_ascii_alphabetic());
    (0..b.len()).rev().find_map(|i| side(b[i]).filter(|_| alone(i)))
}

/// The part for each bone. Bones that say nothing go with the one above them. Nothing at all if the names don't help.
pub fn parts(bones: &[Bone]) -> Vec<Option<usize>> {
    let names: Vec<String> = bones.iter().map(|b| b.name.to_lowercase()).collect();
    let mut kinds: Vec<_> = names.iter().map(|n| kind(n)).collect();
    if !kinds.iter().flatten().any(|k| matches!(k.0, Kind::Arm | Kind::Leg | Kind::Forearm | Kind::Shin | Kind::Hand | Kind::Foot)) { return vec![None; bones.len()]; }
    let up = |i: usize| std::iter::successors(bones[i].above, |a| bones.get(*a).and_then(|b| b.above)).filter(|a| *a < bones.len()).take(bones.len());
    let leads = |to: &[Kind], from: &[Option<(Kind, usize, usize)>]| {
        let mut out = vec![false; bones.len()];
        for i in (0..bones.len()).filter(|i| from[*i].is_some_and(|k| to.contains(&k.0))) { up(i).for_each(|a| out[a] = true); }
        out
    };
    // some games call the leg a foot, and the foot a shoe
    let shoes = names.iter().any(|n| n.contains("shoe"));
    for (k, n) in kinds.iter_mut().zip(&names) { if let Some(k) = k { if shoes && k.0 == Kind::Foot && n.contains("foot") && !n.contains("shoe") { k.0 = Kind::Leg; } } }
    // a "body" that carries the arms but not the legs is the chest, if nothing else is
    let (arms, legs) = (leads(&[Kind::Arm], &kinds), leads(&[Kind::Leg, Kind::Shin], &kinds));
    if !kinds.iter().flatten().any(|k| k.0 == Kind::Chest) {
        for i in 0..bones.len() { if let (None, Some(at), true, false) = (kinds[i], names[i].find("body"), arms[i], legs[i]) { kinds[i] = Some((Kind::Chest, at, at + 4)); } }
    }
    let below = |i: usize, kind: Kind, kinds: &[Option<(Kind, usize, usize)>]| (0..bones.len()).filter(|b| bones[*b].above == Some(i) && kinds[*b].is_some_and(|k| k.0 == kind)).count();
    // Smash Bros. calls the upper arm a shoulder and the forearm an arm
    let hands = leads(&[Kind::Hand], &kinds);
    if !(0..bones.len()).any(|i| hands[i] && kinds[i].is_some_and(|k| k.0 == Kind::Forearm)) {
        let upper: Vec<usize> = (0..bones.len()).filter(|i| {
            let shoulder = |i: usize| kinds[i].is_some_and(|k| k.0 == Kind::Shoulder);
            let forearms = (0..bones.len()).filter(|b| hands[*b] && bones[*b].above == Some(*i) && kinds[*b].is_some_and(|k| k.0 == Kind::Arm)).count();
            shoulder(*i) && bones[*i].above.is_some_and(|a| a < bones.len() && shoulder(a)) && forearms == 1
        }).collect();
        for i in upper { if let Some(k) = &mut kinds[i] { k.0 = Kind::Arm; } }
    }
    // a bone that both legs hang from isn't one of them
    let both: Vec<usize> = (0..bones.len()).filter(|i| kinds[*i].is_some_and(|k| k.0 == Kind::Leg) && below(*i, Kind::Leg, &kinds) > 1).collect();
    for i in both { if let Some(k) = &mut kinds[i] { k.0 = Kind::Hips; } }
    let ends = leads(&[Kind::Hand, Kind::Foot], &kinds);
    let mut out: Vec<Option<usize>> = vec![None; bones.len()];
    let mut done = vec![false; bones.len()];
    let (low, high) = bones.iter().fold((Vec3::MAX, Vec3::MIN), |(a, b), i| (a.min(i.at), b.max(i.at)));
    let whole = low.distance(high);
    for start in 0..bones.len() {
        // from the top down, so that a second arm bone knows about the first
        let mut line = vec![start];
        while let Some(above) = bones[line[line.len() - 1]].above.filter(|a| *a < bones.len() && !line.contains(a)) { line.push(above); }
        for i in line.into_iter().rev() {
            if std::mem::replace(&mut done[i], true) { continue; }
            let above = bones[i].above.and_then(|a| out.get(a).copied().flatten()).unwrap_or(HIPS);
            let Some((kind, word, end)) = kinds[i] else { out[i] = Some(above); continue };
            let side = if left(&names[i], word, end).unwrap_or(bones[i].at.x >= 0.) { 0 } else { 3 };
            // the second bone of an arm or leg is the lower half, unless it only doubles or twists the first
            let lower = |first: usize| above == first + 1 || above == first && {
                let top = up(i).take_while(|a| out[*a] == Some(first)).last().unwrap_or(i);
                bones[i].at.distance(bones[top].at) > whole * 0.01 && (ends[i] || !ends[top])
            };
            out[i] = Some(match kind {
                Kind::Hips => HIPS,
                Kind::Chest | Kind::Shoulder => CHEST,
                Kind::Head => HEAD,
                Kind::Arm => if lower(3 + side) { 4 + side } else { 3 + side },
                Kind::Forearm => 4 + side,
                Kind::Hand => 5 + side,
                Kind::Leg => if lower(9 + side) { 10 + side } else { 9 + side },
                Kind::Shin => 10 + side,
                Kind::Foot => 11 + side,
            });
        }
    }
    out
}

/// Where each part starts: its bone closest to the top. If there are more of them, the one that moves the most.
/// `load` is how much of the body follows each bone.
pub fn joints(bones: &[Bone], parts: &[Option<usize>], load: &[f32]) -> [Option<Vec3>; COUNT] {
    let mut carries: Vec<f32> = (0..bones.len()).map(|i| load.get(i).copied().unwrap_or(0.)).collect();
    for (i, b) in bones.iter().enumerate() {
        let up = std::iter::successors(b.above, |a| bones.get(*a).and_then(|b| b.above)).filter(|a| *a < bones.len()).take(bones.len());
        up.for_each(|a| carries[a] += load.get(i).copied().unwrap_or(0.));
    }
    std::array::from_fn(|p| {
        if p == HIPS { return None; } // that's between the legs
        (0..bones.len()).filter(|i| parts[*i] == Some(p) && bones[*i].above.is_none_or(|a| parts.get(a).copied().flatten() != Some(p))).reduce(|a, b| if carries[b] > carries[a] { b } else { a }).map(|i| bones[i].at)
    })
}
