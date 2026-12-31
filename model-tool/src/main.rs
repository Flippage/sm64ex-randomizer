#![windows_subsystem = "windows"]
//! The window: open a model, paint its parts, place its joints, save it as a character.
use eframe::egui::{self, Color32, Key, PointerButton, RichText, Sense, Stroke};
use glam::{vec2, Vec2, Vec3};
use model_tool::{apart::Apart, model, pack, paint::{self, Canvas}, parts::{COUNT, PARTS}, skeleton::Skeleton, view::{self, Camera, Painter, SharedPainter}, REMOVED, UNPAINTED};
use std::{path::{Path, PathBuf}, sync::{Arc, Mutex}};

#[derive(Clone, Copy, PartialEq)]
enum Tool { Brush, Fill, Erase, Pieces, Joints, Move }

struct Work { canvas: Canvas, camera: Camera, path: PathBuf, turns: Vec<bool>, height: f32, joints: [Vec3; COUNT], saved: bool }

struct App {
    work: Option<Work>,
    painter: SharedPainter,
    tool: Tool,
    /// The part to paint with. One past the last means removing.
    part: usize,
    /// A triangle of the piece that was clicked.
    piece: Option<usize>,
    /// Extras shown beside the model, while the Pieces tool is used.
    apart: Option<Apart>,
    /// Which unpainted triangle was shown last.
    shown: usize,
    radius: f32,
    mirror: bool,
    lines: bool,
    missing: bool,
    strength: f32,
    bend: [f32; COUNT],
    walking: bool,
    /// The joint being dragged, or whether the mouse is painting.
    held: Option<usize>,
    painting: bool,
    /// The place where a piece is being dragged.
    grip: Option<Vec3>,
    last: Vec2,
    message: String,
    /// What to do once unsaved paint has been dealt with.
    asking: Option<Next>,
    leaving: bool,
    #[cfg(feature = "script")]
    script: script::Script,
}

#[derive(Clone)]
enum Next { Open(Option<PathBuf>), Leave }

impl App {
    fn new(cc: &eframe::CreationContext) -> Result<Self, String> {
        cc.egui_ctx.set_theme(egui::Theme::Dark);
        cc.egui_ctx.style_mut(|s| {
            for f in s.text_styles.values_mut() { f.size *= 1.12; }
            s.spacing.button_padding = egui::vec2(10., 5.);
            s.spacing.item_spacing = egui::vec2(8., 7.);
        });
        let gl = cc.gl.as_ref().ok_or("This PC's graphics can't show 3D models.")?;
        let mut app = Self {
            work: None, painter: Arc::new(Mutex::new(Painter::new(gl)?)), tool: Tool::Brush, part: 2, piece: None, apart: None, shown: 0, radius: 24., mirror: true,
            lines: true, missing: false, strength: 0.7, bend: [0.; COUNT], walking: false, held: None, painting: false, grip: None, last: Vec2::ZERO,
            message: String::new(), asking: None, leaving: false,
            #[cfg(feature = "script")]
            script: Default::default(),
        };
        if let Some(path) = std::env::args_os().nth(1) { app.open(Path::new(&path), gl); }
        Ok(app)
    }

    fn open(&mut self, path: &Path, gl: &eframe::glow::Context) {
        match self.load(path) {
            Ok(work) => {
                self.painter.lock().expect("one thread").set_pictures(gl, &work.canvas.model);
                self.message = match work.canvas.triangles() { 0..=6000 => String::new(), n => format!("This model has {n} triangles. That's a lot for this game, but it should work.") };
                self.work = Some(work);
                (self.bend, self.walking) = ([0.; COUNT], false);
                (self.piece, self.apart, self.shown) = (None, None, 0);
            }
            Err(e) => self.message = e,
        }
    }

    fn load(&self, path: &Path) -> Result<Work, String> {
        let saved = if path.extension().is_some_and(|e| e.eq_ignore_ascii_case("json")) {
            Some(std::fs::read_to_string(path).map_err(|e| format!("This file can't be opened: {e}"))?)
        } else { None };
        // saved paint knows the model by its name, and expects it next to itself
        let model_path = match &saved {
            Some(text) => path.with_file_name(Path::new(&paint::model_name(text)?).file_name().ok_or("This paint file is damaged.")?),
            None => path.to_path_buf(),
        };
        if saved.is_some() && !model_path.is_file() { return Err(format!("This paint needs its model next to it: {}", model_path.display())); }
        let mut canvas = Canvas::new(model::open(&model_path)?);
        let (turns, height) = match &saved { Some(text) => canvas.restore(text)?, None => (vec![], pack::HEIGHT) };
        let (camera, joints) = (Camera::around(&canvas.model), canvas.joints());
        Ok(Work { canvas, camera, path: model_path, turns, height, joints, saved: true })
    }

    fn save_paint(&mut self) {
        let Some(w) = &mut self.work else { return };
        let name = w.path.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let to = w.path.with_file_name(format!("{name}.paint.json"));
        self.message = match std::fs::write(&to, w.canvas.save_with(&name, &w.turns, w.height)) {
            Ok(()) => { w.saved = true; format!("Paint saved: {}", to.display()) }
            Err(e) => format!("The paint can't be saved: {e}"),
        };
    }

    fn save_character(&mut self) {
        let Some(w) = &self.work else { return };
        match pack::write(&w.canvas, w.height) {
            Err(e) => {
                self.missing = w.canvas.unpainted() > 0;
                self.message = if self.missing { format!("{e} Click \"Show me\" to see where, or \"Paint the rest\".") } else { e };
            }
            Ok(bytes) => {
                let name = w.path.file_stem().unwrap_or_default().to_string_lossy().into_owned();
                #[cfg(feature = "script")]
                let to = Some(w.path.with_file_name(format!("{name}_geo.bin")));
                #[cfg(not(feature = "script"))]
                let to = rfd::FileDialog::new().set_directory(w.path.parent().unwrap_or(Path::new("."))).add_filter("Character", &["bin"])
                    .set_file_name(format!("{name}_geo.bin")).save_file();
                if let Some(to) = to {
                    self.message = match std::fs::write(&to, bytes) { Ok(()) => format!("Character saved: {}", to.display()), Err(e) => format!("The character can't be saved: {e}") };
                }
            }
        }
    }

    fn go(&mut self, next: Next, ctx: &egui::Context, gl: &eframe::glow::Context) {
        match next {
            Next::Leave => { self.leaving = true; ctx.send_viewport_cmd(egui::ViewportCommand::Close); }
            Next::Open(path) => {
                let path = path.or_else(|| rfd::FileDialog::new().add_filter("Models and saved paint", &["glb", "obj", "dae", "json"]).pick_file());
                if let Some(p) = path { self.open(&p, gl); }
            }
        }
    }

    /// Asks about unsaved paint first.
    fn want(&mut self, next: Next, ctx: &egui::Context, gl: &eframe::glow::Context) {
        if self.work.as_ref().is_some_and(|w| !w.saved) { self.asking = Some(next); } else { self.go(next, ctx, gl); }
    }

    fn top(&mut self, ui: &mut egui::Ui, gl: &eframe::glow::Context) {
        ui.horizontal(|ui| {
            if ui.button("Open model").clicked() { self.want(Next::Open(None), &ui.ctx().clone(), gl); }
            let some = self.work.is_some();
            if ui.add_enabled(some, egui::Button::new("Save paint")).on_hover_text("Keeps your work next to the model, so you can carry on later. Ctrl+S").clicked() { self.save_paint(); }
            if ui.add_enabled(some, egui::Button::new(RichText::new("Save character").strong())).on_hover_text("Makes the file the game loads").clicked() { self.save_character(); }
            ui.separator();
            if ui.add_enabled(some, egui::Button::new("Undo")).on_hover_text("Ctrl+Z").clicked() { self.change(|c| c.undo()); }
            if ui.add_enabled(some, egui::Button::new("Redo")).on_hover_text("Ctrl+Y").clicked() { self.change(|c| c.redo()); }
        });
    }

    fn change(&mut self, what: impl FnOnce(&mut Canvas)) {
        if let Some(w) = &mut self.work { what(&mut w.canvas); w.joints = w.canvas.joints(); w.saved = false; }
    }

    fn side(&mut self, ui: &mut egui::Ui) {
        ui.add_space(6.);
        ui.visuals_mut().override_text_color = Some(Color32::from_gray(225));
        ui.horizontal(|ui| {
            ui.spacing_mut().button_padding.x = 7.;
            ui.spacing_mut().item_spacing.x = 3.;
            for (tool, name, tip) in [
                (Tool::Brush, "Brush", "Paints what you can see under the circle"),
                (Tool::Fill, "Fill", "Paints a whole piece, up to where the paint changes"),
                (Tool::Erase, "Erase", "Takes paint off"),
                (Tool::Pieces, "Pieces", "Click a loose piece to move or remove it"),
                (Tool::Joints, "Joints", "Drag the dots to where the model should bend"),
                (Tool::Move, "Try it", "See how it moves"),
            ] { if ui.selectable_label(self.tool == tool, name).on_hover_text(tip).clicked() { self.tool = tool; } }
        });
        // painting and joints need everything in its place
        if self.tool != Tool::Pieces && self.apart.is_some() { self.spread(false); }
        if matches!(self.tool, Tool::Brush | Tool::Erase) { ui.add(egui::Slider::new(&mut self.radius, 2. ..=120.).text("Size").fixed_decimals(0)); }
        if self.tool == Tool::Pieces { self.pieces(ui); }
        if !matches!(self.tool, Tool::Move | Tool::Pieces) { ui.checkbox(&mut self.mirror, "Do both sides at once"); }
        if self.tool == Tool::Move {
            ui.checkbox(&mut self.walking, "Walk");
            if !self.walking && self.part < COUNT { ui.add(egui::Slider::new(&mut self.bend[self.part], -1.6..=1.6).text("Bend").fixed_decimals(1)); }
            if ui.button("Stand straight").clicked() { (self.bend, self.walking) = ([0.; COUNT], false); }
        }
        ui.separator();
        let mut counts = [0usize; COUNT];
        if let Some(w) = &self.work { for p in w.canvas.paint.iter().filter(|p| (**p as usize) < COUNT) { counts[*p as usize] += 1; } }
        for (p, part) in PARTS.iter().enumerate() {
            let [r, g, b] = part.color;
            ui.spacing_mut().item_spacing.y = 1.;
            ui.horizontal(|ui| {
                ui.spacing_mut().button_padding.y = 2.;
                ui.spacing_mut().interact_size.y = 18.;
                let (spot, _) = ui.allocate_exact_size(egui::vec2(18., 18.), Sense::hover());
                ui.painter().rect_filled(spot, 4., Color32::from_rgb(r, g, b));
                let name = if counts[p] == 0 { RichText::new(part.name).color(Color32::from_gray(150)) } else { RichText::new(part.name) };
                if ui.selectable_label(self.part == p, name).clicked() { self.part = p; }
            });
        }
        ui.horizontal(|ui| {
            ui.spacing_mut().button_padding.y = 2.;
            ui.spacing_mut().interact_size.y = 18.;
            let (spot, _) = ui.allocate_exact_size(egui::vec2(18., 18.), Sense::hover());
            ui.painter().line_segment([spot.left_top(), spot.right_bottom()], Stroke::new(2_f32, Color32::from_rgb(220, 70, 70)));
            ui.painter().line_segment([spot.right_top(), spot.left_bottom()], Stroke::new(2_f32, Color32::from_rgb(220, 70, 70)));
            if ui.selectable_label(self.part == COUNT, "Remove").on_hover_text("Brush or fill with this to take away exactly what you paint").clicked() { self.part = COUNT; }
        });
        ui.spacing_mut().item_spacing.y = 7.;
        let missing = self.work.as_ref().map_or(vec![], |w| w.canvas.missing());
        match missing.len() {
            _ if self.work.is_none() => {}
            0 => { ui.label("Everything is painted."); }
            left => {
                ui.label(if left == 1 { "1 triangle left to paint".into() } else { format!("{left} triangles left to paint") });
                ui.horizontal(|ui| {
                    if ui.button("Show me").on_hover_text("Goes to the next one, and circles them all, even inside the model").clicked() { self.show_next(&missing); }
                    let some = left <= 2000 && left < self.work.as_ref().map_or(0, |w| w.canvas.triangles());
                    if ui.add_enabled(some, egui::Button::new("Paint the rest")).on_hover_text("Each one gets the paint of what it lies next to").clicked() {
                        self.change(|c| { c.begin(); c.finish(); c.end(); });
                        self.message = "Painted the rest like what's next to it. Undo takes that back.".into();
                    }
                });
            }
        }
        let gone = self.work.as_ref().is_some_and(|w| w.canvas.paint.contains(&REMOVED));
        if let Some(w) = &mut self.work { if gone { ui.checkbox(&mut w.canvas.model.show_gone, "Show what's removed"); } else { w.canvas.model.show_gone = false; } }
        ui.checkbox(&mut self.missing, "Show what's not painted");
        if let Some(w) = &mut self.work {
            if ui.checkbox(&mut w.canvas.stretchy, "Stretchy joints").on_hover_text("The skin bends over the joints. Without this every part is stiff, which suits robots and toys.").changed() { w.saved = false; }
            if w.canvas.stretchy && ui.checkbox(&mut w.canvas.skirt, "Skirt swings with the legs").on_hover_text("For long skirts and robes. Paint them as hips, and the legs stay hidden under them.").changed() { w.saved = false; }
            if !w.canvas.stretchy && ui.checkbox(&mut w.canvas.fill_gaps, "Fill gaps at the joints").on_hover_text("Rounds the ends inside the joints of the saved character. Try it doesn't show this.").changed() { w.saved = false; }
        }
        ui.checkbox(&mut self.lines, "Show triangles");
        ui.add(egui::Slider::new(&mut self.strength, 0. ..=1.).text("Paint").show_value(false));
        ui.separator();
        let mut turn = None;
        if let Some(w) = &mut self.work {
            ui.horizontal(|ui| {
                if ui.button("Turn").on_hover_text("A quarter turn. The character should face you when the view is reset.").clicked() { turn = Some(false); }
                if ui.button("Tip").on_hover_text("For a model that's lying down").clicked() { turn = Some(true); }
                if ui.button("Reset view").clicked() { 
                    w.camera = match &self.apart { Some(a) => Camera::around_apart(a, &w.canvas.model, w.camera.size), None => Camera { size: w.camera.size, yaw: 0., ..Camera::around(&w.canvas.model) } };
                }
            });
            let mut percent = w.height / pack::HEIGHT * 100.;
            if ui.add(egui::Slider::new(&mut percent, 50. ..=200.).text("Height").suffix("%").fixed_decimals(0)).on_hover_text("100% is as tall as Mario").changed() {
                w.height = percent / 100. * pack::HEIGHT;
                w.saved = false;
            }
        }
        if let Some(tip) = turn {
            self.change(|c| c.turn(tip));
            self.apart = None;
            if let Some(w) = &mut self.work { w.turns.push(tip); w.camera = Camera { size: w.camera.size, ..Camera::around(&w.canvas.model) }; }
        }
    }

    fn pieces(&mut self, ui: &mut egui::Ui) {
        if self.work.is_none() { return; }
        let mut on = self.apart.is_some();
        if ui.checkbox(&mut on, "Spread apart").on_hover_text("Shows loose things beside the model, so you can pick what to keep. They stay in their place in the character.").changed() { self.spread(on); }
        if let (Some(a), Some(w)) = (&self.apart, &self.work) {
            let left = a.count(&w.canvas.model);
            let some = a.extras(&w.canvas.model);
            if left == 0 { ui.label("Nothing is left beside the model."); }
            else if ui.button(if left == 1 { "Remove the extra".into() } else { format!("Remove all {left} extras") }).on_hover_text("Everything beside the model. Undo brings it back.").clicked() {
                self.piece = None;
                self.change(|c| { c.begin(); c.stroke(&some, REMOVED, false); c.end(); });
            }
            if left > 0 { ui.label(RichText::new("Is a head, hand or eye beside it? Put that on first.").color(Color32::from_rgb(240, 190, 90))); }
            let Some(t) = self.piece else { ui.label("Click a thing to keep or remove it."); return };
            let home = self.apart.as_ref().is_some_and(|a| a.is_home(t));
            if self.apart.as_ref().is_some_and(|a| a.can_swap(t)) && ui.button(if home { "Take it off" } else { "Put it on" }).on_hover_text("Puts it on the model, or beside it. A hand takes the place of the hand that's there.").clicked() {
                if let Some(a) = &mut self.apart { a.swap(t); }
            }
        }
        let (Some(w), Some(t)) = (&self.work, self.piece) else { ui.label("Click a piece. Drag to move it."); return };
        if self.apart.is_some() {
            let gone = w.canvas.model.gone[t];
            if ui.button(if gone { "Put it back" } else { "Remove it" }).on_hover_text("Delete").clicked() { self.remove_or_put_back(); }
            return;
        }
        let removed = w.canvas.is_removed(t);
        if ui.button(if removed { "Put this piece back" } else { "Remove this piece" }).on_hover_text("Delete").clicked() { self.remove_or_put_back(); }
    }

    fn spread(&mut self, on: bool) {
        let Some(w) = &mut self.work else { return };
        self.piece = None;
        self.apart = on.then(|| Apart::new(&w.canvas.model, |t| w.canvas.piece_of(t)));
        w.camera = match &self.apart {
            Some(a) => Camera::around_apart(a, &w.canvas.model, w.camera.size),
            None => Camera { size: w.camera.size, ..Camera::around(&w.canvas.model) },
        };
    }

    fn remove_or_put_back(&mut self) {
        let Some(t) = self.piece else { return };
        if let (Some(a), Some(w)) = (&self.apart, &self.work) {
            let (whole, to) = (a.whole(t), if w.canvas.model.gone[t] { UNPAINTED } else { REMOVED });
            self.change(|c| { c.begin(); c.stroke(&whole, to, false); c.end(); });
            if self.work.as_ref().is_some_and(|w| !w.canvas.model.there(t)) { self.piece = None; }
            return;
        }
        self.change(|c| { c.begin(); if c.is_removed(t) { c.put_back_piece(t) } else { c.remove_piece(t) } c.end(); });
        if self.work.as_ref().is_some_and(|w| !w.canvas.model.there(t)) { self.piece = None; }
    }

    /// Looks straight at the next unpainted triangle.
    fn show_next(&mut self, missing: &[usize]) {
        let Some(w) = &mut self.work else { return };
        let t = missing.iter().copied().find(|t| *t > self.shown).unwrap_or(missing[0]);
        self.shown = t;
        self.missing = true;
        let m = &w.canvas.model;
        let [a, b, c] = m.corners(t);
        let way = (b - a).cross(c - a).normalize_or(Vec3::Z);
        w.camera = Camera { yaw: way.x.atan2(way.z), pitch: way.y.clamp(-1., 1.).asin().clamp(-1.4, 1.4), far: m.size() * 0.7, target: m.middle(t), size: w.camera.size };
    }

    fn keys(&mut self, ctx: &egui::Context) {
        let (undo, redo, save) = ctx.input_mut(|i| (
            i.consume_key(egui::Modifiers::CTRL, Key::Z), i.consume_key(egui::Modifiers::CTRL, Key::Y), i.consume_key(egui::Modifiers::CTRL, Key::S)));
        if undo { self.change(|c| c.undo()); }
        if redo { self.change(|c| c.redo()); }
        if save { self.save_paint(); }
        if self.tool == Tool::Pieces && ctx.input(|i| i.key_pressed(Key::Delete)) { self.remove_or_put_back(); }
    }

    fn model(&mut self, ui: &mut egui::Ui) {
        let (area, got) = ui.allocate_exact_size(ui.available_size(), Sense::click_and_drag());
        ui.painter().rect_filled(area, 0., Color32::from_rgb(38, 41, 48));
        let Some(w) = &mut self.work else {
            let text = "Open a .glb, .obj or .dae model, or drop one here.\nLeft and right are the character's own.";
            ui.painter().text(area.center(), egui::Align2::CENTER_CENTER, text, egui::FontId::proportional(20.), Color32::from_gray(190));
            return;
        };
        w.camera.size = vec2(area.width(), area.height());
        let here = |p: egui::Pos2| vec2(p.x - area.left(), p.y - area.top());
        let there = |p: Vec2| egui::pos2(p.x + area.left(), p.y + area.top());
        let mouse = got.interact_pointer_pos().or(got.hover_pos()).map(here);
        let by = { let d = got.drag_delta(); vec2(d.x, d.y) };
        let eye = w.camera.eye();
        let mut changed = false;
        let brush = if self.part == COUNT { REMOVED } else { self.part as u8 };

        if let Some(at) = mouse {
            // the press itself, not the first movement after it
            let pressed = got.contains_pointer() && ui.input(|i| i.pointer.primary_pressed());
            if pressed {
                w.canvas.begin();
                self.last = at;
                match self.tool {
                    Tool::Joints => self.held = (0..COUNT).filter_map(|p| w.camera.show(w.joints[p]).map(|s| (p, s.0.distance(at))))
                        .filter(|s| s.1 < 14.).min_by(|a, b| a.1.total_cmp(&b.1)).map(|s| s.0),
                    Tool::Fill => if let Some((t, _)) = w.canvas.model.hit(eye, w.camera.ray(at)) {
                        w.canvas.fill(t, brush, self.mirror);
                        (changed, self.painting) = (true, true);
                    },
                    Tool::Brush | Tool::Erase => self.painting = !view::under_brush(&w.canvas.model, &w.camera, at, self.radius).is_empty(),
                    Tool::Pieces if self.apart.is_some() => {
                        self.piece = self.apart.as_ref().and_then(|a| a.hit(&w.canvas.model, eye, w.camera.ray(at))).map(|h| h.0);
                        self.grip = None;
                    }
                    Tool::Pieces => {
                        self.piece = w.canvas.model.hit(eye, w.camera.ray(at)).map(|h| h.0);
                        self.grip = w.canvas.model.hit(eye, w.camera.ray(at)).map(|h| eye + w.camera.ray(at) * h.1);
                        self.painting = self.piece.is_some();
                    }
                    Tool::Move => {}
                }
                if let Some(p) = self.held { self.part = p; }
            }
            let down = ui.input(|i| i.pointer.primary_down());
            if down && self.painting && matches!(self.tool, Tool::Brush | Tool::Erase) && (pressed || at != self.last) {
                let part = if self.tool == Tool::Erase { UNPAINTED } else { brush };
                let steps = (self.last.distance(at) / (self.radius * 0.5).max(1.)).ceil().clamp(1., 40.) as i32;
                for i in 1..=steps {
                    let on = view::under_brush(&w.canvas.model, &w.camera, self.last.lerp(at, i as f32 / steps as f32), self.radius);
                    w.canvas.stroke(&on, part, self.mirror);
                }
                changed = true;
            }
            if let (true, Tool::Pieces, Some(t), Some(grip)) = (down && self.painting && at != self.last, self.tool, self.piece, self.grip) {
                let to = w.camera.drag(grip, at);
                w.canvas.move_piece(t, to - grip);
                self.grip = Some(to);
                changed = true;
            }
            if let (true, Some(p)) = (down && at != self.last, self.held) {
                w.canvas.move_joint(p, w.camera.drag(w.joints[p], at), self.mirror);
                changed = true;
            }
            // dragging beside the model turns it as well
            if got.dragged_by(PointerButton::Secondary) || got.dragged_by(PointerButton::Primary) && !self.painting && self.held.is_none() { w.camera.rotate(by); }
            if got.dragged_by(PointerButton::Middle) { w.camera.slide(by); }
            if down { self.last = at; }
        }
        if !ui.input(|i| i.pointer.primary_down()) { w.canvas.end(); (self.held, self.painting) = (None, false); }
        if got.hovered() {
            let roll = ui.input(|i| i.smooth_scroll_delta.y);
            if roll != 0. { w.camera.zoom((-roll * 0.002).exp(), w.canvas.model.size()); }
        }
        if changed { w.joints = w.canvas.joints(); w.saved = false; }

        let pose = (self.tool == Tool::Move).then(|| {
            if self.walking { ui.ctx().request_repaint(); self.bend = walk(ui.input(|i| i.time) as f32); }
            Skeleton::new(w.joints).pose(&self.bend)
        });
        let options = view::Options { paint: if pose.is_some() { 0. } else { self.strength }, missing: self.missing, lines: self.lines && pose.is_none(),
            piece: self.piece.filter(|_| self.tool == Tool::Pieces), apart: self.apart.as_ref() };
        let (scene, painter) = (view::scene(&w.canvas, &w.camera, pose.as_ref(), &options), self.painter.clone());
        ui.painter().add(egui::PaintCallback {
            rect: area,
            callback: Arc::new(eframe::egui_glow::CallbackFn::new(move |_, g| painter.lock().expect("one thread").draw(g.gl(), &scene))),
        });

        let over = ui.painter_at(area);
        if self.tool == Tool::Joints {
            let spots = w.joints.map(|j| w.camera.show(j).map(|s| there(s.0)));
            for (p, part) in PARTS.iter().enumerate() {
                if let (Some(a), Some(b)) = (spots[p], part.parent.and_then(|q| spots[q])) { over.line_segment([a, b], Stroke::new(2_f32, Color32::from_white_alpha(140))); }
            }
            for (p, part) in PARTS.iter().enumerate() {
                let (Some(at), [r, g, b]) = (spots[p], part.color) else { continue };
                over.circle(at, if self.part == p { 9. } else { 6.5 }, Color32::from_rgb(r, g, b), Stroke::new(2_f32, Color32::BLACK));
                if mouse.is_some_and(|m| there(m).distance(at) < 14.) { over.text(at + egui::vec2(14., 0.), egui::Align2::LEFT_CENTER, part.name, egui::FontId::proportional(16.), Color32::WHITE); }
            }
        }
        if self.missing && self.tool != Tool::Move {
            // circles go on top, so they show even when the triangle is inside
            for t in w.canvas.missing().into_iter().take(300) {
                if let Some((at, _)) = w.camera.show(w.canvas.model.middle(t)) { over.circle_stroke(there(at), if t == self.shown { 16. } else { 9. }, Stroke::new(2_f32, Color32::from_rgb(255, 60, 220))); }
            }
        }
        if let (Tool::Brush | Tool::Erase, Some(at), true) = (self.tool, mouse, got.hovered()) { over.circle_stroke(there(at), self.radius, Stroke::new(1.5_f32, Color32::WHITE)); }
    }

    fn ask(&mut self, ctx: &egui::Context, gl: &eframe::glow::Context) {
        let Some(next) = self.asking.clone() else { return };
        let mut answer = None;
        egui::Modal::new("unsaved".into()).show(ctx, |ui| {
            ui.heading("Save your paint first?");
            ui.add_space(6.);
            ui.horizontal(|ui| {
                if ui.button("Save").clicked() { answer = Some(Some(true)); }
                if ui.button("Don't save").clicked() { answer = Some(Some(false)); }
                if ui.button("Cancel").clicked() { answer = Some(None); }
            });
        });
        let Some(answer) = answer else { return };
        self.asking = None;
        if answer == Some(true) { self.save_paint(); }
        let kept = self.work.as_ref().is_none_or(|w| w.saved);
        if answer == Some(false) || answer == Some(true) && kept { self.go(next, ctx, gl); }
    }
}

/// A plain walk of our own, to see whether the joints sit right.
fn walk(time: f32) -> [f32; COUNT] {
    let mut b = [0.; COUNT];
    let step = (time * 5.).sin();
    (b[9], b[12]) = (step * 0.6, -step * 0.6);
    let lift = (time * 5.).cos();
    (b[10], b[13]) = ((-lift).max(0.) * 0.9, lift.max(0.) * 0.9);
    (b[3], b[6]) = (-step * 0.4, step * 0.4);
    (b[4], b[7]) = (-0.7, -0.7);
    b
}

impl eframe::App for App {
    fn update(&mut self, ctx: &egui::Context, frame: &mut eframe::Frame) {
        let Some(gl) = frame.gl().cloned() else { return };
        if self.asking.is_none() { self.keys(ctx); }
        if ctx.input(|i| i.viewport().close_requested()) && !self.leaving && self.work.as_ref().is_some_and(|w| !w.saved) {
            ctx.send_viewport_cmd(egui::ViewportCommand::CancelClose);
            self.asking = Some(Next::Leave);
        }
        let dropped = ctx.input(|i| i.raw.dropped_files.first().and_then(|f| f.path.clone()));
        if let Some(path) = dropped { self.want(Next::Open(Some(path)), ctx, &gl); }
        egui::TopBottomPanel::top("top").show(ctx, |ui| { ui.add_space(4.); self.top(ui, &gl); ui.add_space(4.); });
        egui::TopBottomPanel::bottom("bottom").show(ctx, |ui| {
            ui.add_space(3.);
            let help = "Right-drag to turn, scroll to zoom, middle-drag to move";
            ui.label(if self.message.is_empty() { help } else { &self.message });
            ui.add_space(3.);
        });
        egui::SidePanel::left("side").resizable(false).exact_width(325.).show(ctx, |ui| egui::ScrollArea::vertical().show(ui, |ui| self.side(ui)));
        egui::CentralPanel::default().frame(egui::Frame::NONE).show(ctx, |ui| self.model(ui));
        self.ask(ctx, &gl);
    }

    #[cfg(feature = "script")]
    fn raw_input_hook(&mut self, ctx: &egui::Context, input: &mut egui::RawInput) { self.script.step(ctx, input); }
}

/// For tests only: `move x y`, `down|up left|right|middle`, `scroll n`, `wait frames`, `shot file`, `quit`, one on each line.
#[cfg(feature = "script")]
mod script {
    use super::*;

    pub struct Script { lines: std::vec::IntoIter<String>, at: egui::Pos2, wait: u32, shot: Option<String> }

    impl Default for Script {
        fn default() -> Self {
            let text = std::env::var("MODEL_TOOL_SCRIPT").ok().and_then(|p| std::fs::read_to_string(p).ok()).unwrap_or_default();
            Self { lines: text.lines().map(String::from).collect::<Vec<_>>().into_iter(), at: Default::default(), wait: 5, shot: None }
        }
    }

    impl Script {
        pub fn step(&mut self, ctx: &egui::Context, input: &mut egui::RawInput) {
            ctx.request_repaint();
            input.events.retain(|e| matches!(e, egui::Event::Screenshot { .. }));
            for e in &input.events {
                if let (egui::Event::Screenshot { image, .. }, Some(to)) = (e, self.shot.take()) {
                    image::save_buffer(to, image.as_raw(), image.width() as u32, image.height() as u32, image::ColorType::Rgba8).expect("saved");
                }
            }
            if self.shot.is_some() { return; }
            if self.wait > 0 { self.wait -= 1; return; }
            let Some(line) = self.lines.next() else { return };
            let (what, rest) = line.split_once(' ').unwrap_or((&line, ""));
            let numbers: Vec<f32> = rest.split(' ').filter_map(|n| n.parse().ok()).collect();
            match what {
                "move" => { self.at = egui::pos2(numbers[0], numbers[1]); input.events.push(egui::Event::PointerMoved(self.at)); }
                "down" | "up" => input.events.push(egui::Event::PointerButton {
                    pos: self.at, pressed: what == "down", modifiers: Default::default(),
                    button: match rest { "right" => PointerButton::Secondary, "middle" => PointerButton::Middle, _ => PointerButton::Primary },
                }),
                "scroll" => input.events.push(egui::Event::MouseWheel { unit: egui::MouseWheelUnit::Point, delta: egui::vec2(0., numbers[0]), modifiers: Default::default() }),
                "key" => for pressed in [true, false] { input.events.push(egui::Event::Key { key: Key::from_name(rest).expect("a key"), physical_key: None, pressed, repeat: false, modifiers: Default::default() }); },
                "wait" => self.wait = numbers[0] as u32,
                "shot" => { self.shot = Some(rest.into()); ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot(Default::default())); }
                "quit" => std::process::exit(0),
                _ => {}
            }
        }
    }
}

fn main() -> eframe::Result {
    // model-tool --pack <saved paint> <character file>, without a window
    let args: Vec<_> = std::env::args_os().skip(1).collect();
    if args.len() == 3 && args[0] == "--pack" { std::process::exit(pack_only(Path::new(&args[1]), Path::new(&args[2]))); }
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_inner_size([1280., 800.]).with_min_inner_size([800., 560.]),
        depth_buffer: 24,
        ..Default::default()
    };
    eframe::run_native("Character Painter", options, Box::new(|cc| Ok(Box::new(App::new(cc)?))))
}

fn pack_only(from: &Path, to: &Path) -> i32 {
    let work = || -> Result<(), String> {
        let text = std::fs::read_to_string(from).map_err(|e| e.to_string())?;
        let model = from.with_file_name(Path::new(&paint::model_name(&text)?).file_name().ok_or("no model")?);
        let mut c = Canvas::new(model::open(&model)?);
        let (_, height) = c.restore(&text)?;
        std::fs::write(to, pack::write(&c, height)?).map_err(|e| e.to_string())
    };
    match work() { Ok(()) => 0, Err(e) => { eprintln!("{e}"); 1 } }
}
