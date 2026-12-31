//! A model with its paint, and where they are kept.
use crate::{model, pack, paint::{self, Canvas}};
use std::{fs, io, path::{Path, PathBuf}};

pub struct Work {
    pub canvas: Canvas,
    /// The model's file.
    pub path: PathBuf,
    /// Quarter turns made since the model was opened.
    pub turns: Vec<bool>,
    pub height: f32,
    /// Whether the paint next to the model is this one, or an earlier state of it.
    pub painted: bool,
}

/// Where the paint of a model is kept.
pub fn paint_file(model: &Path) -> PathBuf { model.with_file_name(format!("{}.paint.json", model.file_name().unwrap_or_default().to_string_lossy())) }

/// Opens saved paint with its model, or a model with its saved paint if there's any that fits.
pub fn open(path: &Path) -> Result<Work, String> {
    if !path.extension().is_some_and(|e| e.eq_ignore_ascii_case("json")) {
        let saved = fs::read_to_string(paint_file(path)).ok();
        if let Some(work) = saved.and_then(|text| painted(path, &text).ok()) { return Ok(work); }
        return Ok(Work { canvas: Canvas::new(model::open(path)?), path: path.into(), turns: vec![], height: pack::HEIGHT, painted: false });
    }
    let text = fs::read_to_string(path).map_err(|e| format!("This file can't be opened: {e}"))?;
    // saved paint knows the model by its name, and expects it next to itself
    let model = path.with_file_name(Path::new(&paint::model_name(&text)?).file_name().ok_or("This paint file is damaged.")?);
    if !model.is_file() { return Err(format!("This paint needs its model next to it: {}", model.display())); }
    let mut work = painted(&model, &text)?;
    work.painted = paint_file(&model) == path;
    Ok(work)
}

fn painted(model: &Path, text: &str) -> Result<Work, String> {
    let mut canvas = Canvas::new(model::open(model)?);
    let (turns, height) = canvas.restore(text)?;
    Ok(Work { canvas, path: model.into(), turns, height, painted: true })
}

impl Work {
    /// Keeps the paint next to the model. Other paint that's there is put aside.
    pub fn save(&mut self) -> io::Result<PathBuf> {
        let to = paint_file(&self.path);
        let name = self.path.file_name().unwrap_or_default().to_string_lossy();
        // finished before it takes the old one's place, so that there's always a whole one
        let half = to.with_extension("tmp");
        let done = fs::write(&half, self.canvas.save_with(&name, &self.turns, self.height)).and_then(|_| {
            if !self.painted && to.exists() { fs::rename(&to, free(&to))?; }
            fs::rename(&half, &to)
        });
        if done.is_err() { let _ = fs::remove_file(&half); }
        done.map(|_| { self.painted = true; to })
    }
}

fn free(taken: &Path) -> PathBuf {
    (1..).map(|n| taken.with_extension(if n == 1 { "old.json".into() } else { format!("old{n}.json") })).find(|p| !p.exists()).expect("endless")
}
