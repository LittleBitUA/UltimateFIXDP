//! DPQuest Studio: a quest editor for UltimateFIXDP. Blocks on a canvas, their properties at the right, the running game
//! beside it (where York stands, what the quest does). Opens and saves `.dpquest`; "Run in the game" sends the quest to the
//! mod and starts it.
#![cfg_attr(all(windows, not(debug_assertions)), windows_subsystem = "windows")]

mod game;
mod model;

use eframe::egui::{self, pos2, vec2, Color32, CornerRadius, FontId, Pos2, Rect, RichText, Sense, Stroke, Vec2};
use game::{Answer, GameState, Request};
use model::{Kind, Place, Quest, Step, MAX_STEPS};
use std::path::PathBuf;
use std::sync::mpsc::{Receiver, Sender};
use std::time::{Duration, Instant};

// The colours of the mod's panel (src/ui/theme.h).
const BG: Color32 = Color32::from_rgb(0x0B, 0x0B, 0x0C);
const PANEL: Color32 = Color32::from_rgb(0x11, 0x11, 0x13);
const RAISED: Color32 = Color32::from_rgb(0x15, 0x15, 0x17);
const SELECTED: Color32 = Color32::from_rgb(0x1F, 0x1F, 0x23);
const HOVER: Color32 = Color32::from_rgb(0x26, 0x26, 0x2A);
const LINE: Color32 = Color32::from_rgb(0x2A, 0x2A, 0x2E);
const TEXT: Color32 = Color32::from_rgb(0xED, 0xED, 0xEE);
const MUTED: Color32 = Color32::from_rgb(0xA1, 0xA1, 0xA8);
const FAINT: Color32 = Color32::from_rgb(0x8A, 0x8A, 0x92);
const ACCENT: Color32 = Color32::from_rgb(0xC4, 0x19, 0x2B);
const ACCENT_TEXT: Color32 = Color32::from_rgb(0xF0, 0x60, 0x6C);
const GREEN: Color32 = Color32::from_rgb(0x3F, 0xB5, 0x6B);
const CORAL: Color32 = Color32::from_rgb(0xFF, 0x8A, 0x80);
const AMBER: Color32 = Color32::from_rgb(0xE5, 0xA8, 0x3A);

const NODE: Vec2 = vec2(210.0, 92.0);
const STUDIO_SLOT: u32 = 9; // the mod's quest slot this program runs its quest in

struct Studio {
    quest: Quest,
    saved: Quest,
    path: Option<PathBuf>,
    selected: Option<usize>,
    pan: Vec2,
    linking: Option<(usize, bool)>, // a link being pulled out of a block: (step, the "yes" port)
    english: bool,
    log: Vec<String>,
    game: Option<GameState>,
    #[allow(dead_code)]
    port: u16,
    to_game: Sender<Request>,
    from_game: Receiver<Answer>,
    asked_at: Instant,
    waiting: bool,
    screenshot: Option<PathBuf>,
    frames: u32,
    search: String,
    tab: usize, // the tab under the canvas: 0 log, 1 problems, 2 texts
}

fn fonts(ctx: &egui::Context) {
    // The system's fonts first (every script the system covers), egui's own after them.
    let candidates = [
        "C:\\Windows\\Fonts\\segoeui.ttf",
        "C:\\Windows\\Fonts\\YuGothR.ttc",
        "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\malgun.ttf",
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
    ];
    let mut defs = egui::FontDefinitions::default();
    let mut names = Vec::new();
    for path in candidates {
        if let Ok(bytes) = std::fs::read(path) {
            let name = format!("system{}", names.len());
            defs.font_data.insert(name.clone(), std::sync::Arc::new(egui::FontData::from_owned(bytes)));
            names.push(name);
        }
    }
    for family in [egui::FontFamily::Proportional, egui::FontFamily::Monospace] {
        let list = defs.families.entry(family).or_default();
        for (i, name) in names.iter().enumerate() {
            list.insert(i, name.clone());
        }
    }
    ctx.set_fonts(defs);
}

fn style(ctx: &egui::Context) {
    let mut v = egui::Visuals::dark();
    v.panel_fill = PANEL;
    v.window_fill = RAISED;
    v.extreme_bg_color = BG;
    v.override_text_color = Some(TEXT);
    v.selection.bg_fill = ACCENT;
    v.selection.stroke = Stroke::new(1.0_f32, Color32::WHITE);
    v.widgets.noninteractive.bg_stroke = Stroke::new(1.0_f32, LINE);
    v.widgets.inactive.bg_fill = LINE;  // the box of a checkbox must show on the panel
    v.widgets.inactive.weak_bg_fill = RAISED;
    v.widgets.noninteractive.bg_fill = PANEL;
    v.widgets.noninteractive.fg_stroke = Stroke::new(1.0_f32, TEXT);
    v.widgets.inactive.fg_stroke = Stroke::new(1.0_f32, TEXT);
    v.widgets.hovered.fg_stroke = Stroke::new(1.0_f32, Color32::WHITE);
    v.widgets.active.fg_stroke = Stroke::new(1.0_f32, Color32::WHITE);
    v.widgets.open.bg_fill = SELECTED;
    v.widgets.open.weak_bg_fill = SELECTED;
    v.faint_bg_color = RAISED;
    v.code_bg_color = BG;
    v.text_cursor.stroke = Stroke::new(2.0_f32, ACCENT_TEXT);
    v.widgets.inactive.bg_stroke = Stroke::NONE;
    v.widgets.hovered.bg_stroke = Stroke::new(1.0_f32, LINE);
    v.widgets.active.bg_stroke = Stroke::new(1.0_f32, ACCENT);
    v.widgets.hovered.bg_fill = HOVER;
    v.widgets.hovered.weak_bg_fill = HOVER;
    v.widgets.active.bg_fill = SELECTED;
    v.widgets.active.weak_bg_fill = SELECTED;
    for w in [&mut v.widgets.inactive, &mut v.widgets.hovered, &mut v.widgets.active, &mut v.widgets.noninteractive] {
        w.corner_radius = CornerRadius::same(6);
    }
    // always the dark look of the mod, whatever theme the system has (a light Windows theme gave white fields)
    ctx.set_theme(egui::Theme::Dark);
    ctx.set_visuals_of(egui::Theme::Dark, v.clone());
    ctx.set_visuals_of(egui::Theme::Light, v);
    ctx.style_mut(|s| {
        s.spacing.item_spacing = vec2(8.0, 6.0);
        s.spacing.button_padding = vec2(10.0, 5.0);
        s.spacing.interact_size.y = 24.0;
        for (style, size) in [(egui::TextStyle::Body, 13.0), (egui::TextStyle::Button, 13.0), (egui::TextStyle::Small, 11.5), (egui::TextStyle::Monospace, 12.5)] {
            s.text_styles.insert(style, FontId::proportional(size));
        }
    });
}

impl Studio {
    fn new(cc: &eframe::CreationContext<'_>, port: u16, open: Option<PathBuf>, screenshot: Option<PathBuf>, english: bool) -> Studio {
        fonts(&cc.egui_ctx);
        style(&cc.egui_ctx);
        let ctx = cc.egui_ctx.clone();
        let (to_game, from_game) = game::start(port, move || ctx.request_repaint());
        let mut studio = Studio {
            quest: Quest::default(),
            saved: Quest::default(),
            path: None,
            selected: Some(0),
            pan: Vec2::ZERO,
            linking: None,
            english,
            log: Vec::new(),
            game: None,
            port,
            to_game,
            from_game,
            asked_at: Instant::now() - Duration::from_secs(10),
            waiting: false,
            screenshot,
            frames: 0,
            search: String::new(),
            tab: 0,
        };
        if let Some(path) = open {
            studio.open(path);
        }
        studio
    }

    fn t<'a>(&self, uk: &'a str, en: &'a str) -> &'a str {
        if self.english {
            en
        } else {
            uk
        }
    }

    fn note(&mut self, text: String) {
        self.log.push(text);
        if self.log.len() > 200 {
            self.log.remove(0);
        }
    }

    fn open(&mut self, path: PathBuf) {
        let ini = path.extension().is_some_and(|e| e.eq_ignore_ascii_case("ini"));
        let result = std::fs::read(&path).map_err(|e| e.to_string()).and_then(|bytes| {
            let text = String::from_utf8(bytes).map_err(|_| "not UTF-8 text".to_string())?;
            if ini {
                Ok(Quest::from_ini(&text))
            } else {
                Quest::from_json(&text)
            }
        });
        match result {
            Ok(quest) => {
                self.note(format!("{}: {}", self.t("Відкрито", "Opened"), path.display()));
                self.quest = quest;
                self.saved = self.quest.clone();
                self.path = (!ini).then_some(path); // an imported ini is saved under a new name
                self.selected = (!self.quest.steps.is_empty()).then_some(0);
                self.pan = Vec2::ZERO;
            }
            Err(e) => self.note(format!("{}: {} ({e})", self.t("Не відкрито", "Not opened"), path.display())),
        }
    }

    fn save(&mut self, ask: bool) {
        if ask || self.path.is_none() {
            let name = if self.quest.name.trim().is_empty() { "quest".to_string() } else { self.quest.name.trim().to_string() };
            let Some(path) = rfd::FileDialog::new().add_filter("DPQuest", &["dpquest"]).set_file_name(format!("{name}.dpquest")).save_file() else { return };
            self.path = Some(path);
        }
        let path = self.path.clone().unwrap();
        match std::fs::write(&path, self.quest.to_json()) {
            Ok(()) => {
                self.saved = self.quest.clone();
                self.note(format!("{}: {}", self.t("Збережено", "Saved"), path.display()));
            }
            Err(e) => self.note(format!("{}: {e}", self.t("Не збережено", "Not saved"))),
        }
    }

    fn add_step(&mut self, kind: Kind) {
        if self.quest.steps.len() >= MAX_STEPS {
            let text = self.t("У квесті може бути щонайбільше 16 кроків.", "A quest holds 16 steps at most.").to_string();
            self.note(text);
            return;
        }
        let mut step = Step::new(kind);
        let n = self.quest.steps.len();
        step.node = match self.selected.and_then(|i| self.quest.steps.get(i)) {
            Some(s) => [s.node[0] + NODE.x + 60.0, s.node[1]],
            None => [60.0 + (n % 4) as f32 * 270.0, 80.0 + (n / 4) as f32 * 150.0],
        };
        self.quest.steps.push(step);
        self.selected = Some(n);
    }

    fn remove_step(&mut self, index: usize) {
        self.quest.steps.remove(index);
        let removed = index as i32 + 1;
        for s in &mut self.quest.steps {
            for next in [&mut s.next_yes, &mut s.next_no] {
                if *next == removed {
                    *next = 0;
                } else if *next > removed {
                    *next -= 1;
                }
            }
        }
        self.selected = None;
    }

    fn run(&mut self) {
        let problems = self.quest.problems();
        if let Some(p) = problems.iter().find(|p| p.error) {
            self.selected = p.step.or(self.selected);
            let text = format!("{}: {}", self.t("Не запущено", "Not run"), self.t(&p.uk, &p.en));
            self.note(text);
            return;
        }
        let _ = self.to_game.send(Request::Run { slot: STUDIO_SLOT, ini: self.quest.to_ini() });
    }

    fn poll_game(&mut self, ctx: &egui::Context) {
        while let Ok(answer) = self.from_game.try_recv() {
            match answer {
                Answer::State(state) => {
                    if self.game.is_none() {
                        self.note(format!("{} (UltimateFIXDP {})", self.t("Гру підключено", "The game is connected"), state.version));
                    }
                    self.game = Some(state);
                    self.waiting = false;
                }
                Answer::Offline => {
                    if self.game.take().is_some() {
                        let text = self.t("Гру відключено.", "The game is gone.").to_string();
                        self.note(text);
                    }
                    self.waiting = false;
                }
                Answer::Done(what) => {
                    let text = match what {
                        "run" => self.t("Квест надіслано в гру й запущено з першого кроку.", "The quest was sent to the game and started from its first step."),
                        "stop" => self.t("Квест зупинено.", "The quest was stopped."),
                        _ => self.t("Йорка перенесено.", "York was moved."),
                    }
                    .to_string();
                    self.note(text);
                }
                Answer::Failed(e) => self.note(format!("{}: {e}", self.t("Гра не відповіла", "The game did not answer"))),
            }
        }
        if !self.waiting && self.asked_at.elapsed() > Duration::from_millis(1000) {
            self.asked_at = Instant::now();
            self.waiting = self.to_game.send(Request::State).is_ok();
        }
        ctx.request_repaint_after(Duration::from_millis(500));
    }

    fn heading(ui: &mut egui::Ui, text: &str) {
        ui.add_space(6.0);
        ui.label(RichText::new(text).color(ACCENT_TEXT).strong().size(12.5));
    }

    /// A flat row of a list, as the palette of the mockup: dark, no frame, a red bar when chosen.
    fn list_row(ui: &mut egui::Ui, text: &str, chosen: bool) -> egui::Response {
        let (rect, response) = ui.allocate_exact_size(vec2(ui.available_width(), 26.0), Sense::click());
        let fill = if chosen { SELECTED } else if response.hovered() { HOVER } else { RAISED };
        ui.painter().rect_filled(rect, 4.0, fill);
        if chosen {
            ui.painter().rect_filled(Rect::from_min_size(rect.min, vec2(3.0, rect.height())), 0.0, ACCENT);
        }
        ui.painter().text(rect.left_center() + vec2(12.0, 0.0), egui::Align2::LEFT_CENTER, text, FontId::proportional(13.0), if chosen { Color32::WHITE } else { TEXT });
        response
    }

    fn top_bar(&mut self, ctx: &egui::Context) {
        egui::TopBottomPanel::top("top").frame(egui::Frame::new().fill(PANEL).inner_margin(egui::Margin::symmetric(14, 9))).show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.label(RichText::new("DPQuest Studio").size(14.0).strong());
                ui.add_space(6.0);
                ui.scope(|ui| {
                    ui.visuals_mut().widgets.inactive.weak_bg_fill = Color32::TRANSPARENT;
                    ui.visuals_mut().widgets.inactive.fg_stroke = Stroke::new(1.0_f32, MUTED);
                    ui.menu_button(self.t("Файл", "File"), |ui| {
                        if ui.button(self.t("Новий", "New")).clicked() {
                            self.quest = Quest::default();
                            self.saved = self.quest.clone();
                            self.path = None;
                            self.selected = Some(0);
                            ui.close_menu();
                        }
                        if ui.button(self.t("Відкрити…", "Open…")).clicked() {
                            ui.close_menu();
                            if let Some(path) = rfd::FileDialog::new().add_filter("DPQuest", &["dpquest"]).add_filter("missionN.ini", &["ini"]).pick_file() {
                                self.open(path);
                            }
                        }
                        if ui.button(self.t("Зберегти  Ctrl+S", "Save  Ctrl+S")).clicked() {
                            ui.close_menu();
                            self.save(false);
                        }
                        if ui.button(self.t("Зберегти як…", "Save as…")).clicked() {
                            ui.close_menu();
                            self.save(true);
                        }
                    });
                    ui.menu_button(self.t("Правка", "Edit"), |ui| {
                        let chosen = self.selected.filter(|&i| i < self.quest.steps.len());
                        if ui.add_enabled(chosen.is_some(), egui::Button::new(self.t("Видалити крок", "Delete the step"))).clicked() {
                            self.remove_step(chosen.unwrap());
                            ui.close_menu();
                        }
                        if ui.add_enabled(chosen.is_some(), egui::Button::new(self.t("Дублювати крок", "Duplicate the step"))).clicked() {
                            if self.quest.steps.len() < MAX_STEPS {
                                let mut copy = self.quest.steps[chosen.unwrap()].clone();
                                copy.node[1] += NODE.y + 30.0;
                                self.quest.steps.push(copy);
                                self.selected = Some(self.quest.steps.len() - 1);
                            }
                            ui.close_menu();
                        }
                    });
                    ui.menu_button(self.t("Квест", "Quest"), |ui| {
                        if ui.button(self.t("Властивості квесту", "Quest properties")).clicked() {
                            self.selected = None;
                            ui.close_menu();
                        }
                        if ui.add_enabled(self.game.is_some(), egui::Button::new(self.t("Зупинити в грі", "Stop in the game"))).clicked() {
                            let _ = self.to_game.send(Request::Stop { slot: STUDIO_SLOT });
                            ui.close_menu();
                        }
                    });
                    ui.menu_button(self.t("Довідка", "Help"), |ui| {
                        if ui.button(if self.english { "Українська" } else { "English" }).clicked() {
                            self.english = !self.english;
                            ui.close_menu();
                        }
                        ui.label(RichText::new(self.t("Квест зі студії запускається в слоті 9 гри.", "A quest from the studio runs in slot 9 of the game.")).color(MUTED).size(12.0));
                    });
                });
                let name = self.path.as_ref().and_then(|p| p.file_name()).map(|n| n.to_string_lossy().to_string()).unwrap_or_else(|| self.t("новий квест", "new quest").to_string());
                let changed = self.quest != self.saved;
                ui.label(RichText::new(format!("{name}{}", if changed { self.t(" · не збережено", " · not saved") } else { "" })).color(FAINT).size(12.5));

                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    let online = self.game.is_some();
                    let run = egui::Button::new(RichText::new(self.t("Запустити в грі", "Run in the game")).color(Color32::WHITE).strong()).fill(if online { ACCENT } else { SELECTED }).min_size(vec2(126.0, 28.0));
                    if ui.add_enabled(online, run).clicked() {
                        self.run();
                    }
                    if ui.add(egui::Button::new(self.t("Перевірити", "Check")).stroke(Stroke::new(1.0_f32, LINE)).fill(PANEL).min_size(vec2(92.0, 28.0))).clicked() {
                        self.tab = 1;
                        let problems = self.quest.problems();
                        let text = if problems.is_empty() { self.t("Перевірка: зауважень немає.", "Check: nothing to remark.").to_string() } else { format!("{}: {}", self.t("Перевірка: зауважень", "Check: remarks"), problems.len()) };
                        self.note(text);
                    }
                    ui.add_space(6.0);
                    let (dot, text) = match &self.game {
                        Some(g) if g.in_game => (GREEN, self.t("Гру підключено", "Game connected").to_string()),
                        Some(_) => (AMBER, self.t("Гра в меню", "Game in a menu").to_string()),
                        None => (FAINT, self.t("Гру не знайдено", "No game").to_string()),
                    };
                    ui.label(RichText::new(text).color(TEXT).size(12.5));
                    let (rect, _) = ui.allocate_exact_size(vec2(9.0, 9.0), Sense::hover());
                    ui.painter().circle_filled(rect.center(), 4.5, dot);
                });
            });
        });
    }

    fn left_panel(&mut self, ctx: &egui::Context) {
        egui::SidePanel::left("left").exact_width(196.0).resizable(false).frame(egui::Frame::new().fill(PANEL).inner_margin(12)).show(ctx, |ui| {
            egui::ScrollArea::vertical().show(ui, |ui| {
                ui.spacing_mut().item_spacing.y = 4.0;
                let hint = self.t("Пошук блоків", "Search blocks").to_string();
                ui.add(egui::TextEdit::singleline(&mut self.search).hint_text(hint).desired_width(f32::INFINITY).margin(vec2(10.0, 6.0)));
                let needle = self.search.to_lowercase();
                let blocks = [
                    (0, Kind::Talk, "Розмова з вибором", "Talk with a choice"),
                    (0, Kind::Line, "Репліка й анімація", "A line and a motion"),
                    (1, Kind::Reach, "Гравець у зоні", "The player in a zone"),
                    (1, Kind::Wait, "Настала година", "The hour has come"),
                ];
                for (group, uk, en) in [(0, "Дії", "Actions"), (1, "Умови", "Conditions")] {
                    let shown: Vec<_> = blocks.iter().filter(|b| b.0 == group && (needle.is_empty() || b.2.to_lowercase().contains(&needle) || b.3.to_lowercase().contains(&needle))).collect();
                    if shown.is_empty() {
                        continue;
                    }
                    Self::heading(ui, self.t(uk, en));
                    for b in shown {
                        if Self::list_row(ui, self.t(b.2, b.3), false).clicked() {
                            self.add_step(b.1);
                        }
                    }
                }
                Self::heading(ui, self.t("Об'єкти квесту", "Quest objects"));
                if Self::list_row(ui, self.t("Квест · властивості", "Quest · properties"), self.selected.is_none()).clicked() {
                    self.selected = None;
                }
                for i in 0..self.quest.steps.len() {
                    let s = &self.quest.steps[i];
                    let what = match s.kind {
                        Kind::Talk => self.t("розмова", "talk"),
                        Kind::Line => self.t("репліка", "line"),
                        Kind::Reach => self.t("зона", "zone"),
                        Kind::Wait => self.t("година", "hour"),
                    };
                    let name = if s.title.trim().is_empty() { format!("{}. {what}", i + 1) } else { format!("{}. {}", i + 1, s.title.trim()) };
                    if Self::list_row(ui, &name, self.selected == Some(i)).clicked() {
                        self.selected = Some(i);
                    }
                }
            });
        });
    }

    /// One line of the properties: the name at the left, the field at the right.
    fn prop(ui: &mut egui::Ui, label: &str, add: impl FnOnce(&mut egui::Ui)) {
        ui.horizontal(|ui| {
            let (rect, _) = ui.allocate_exact_size(vec2(118.0, 24.0), Sense::hover());
            ui.painter().text(rect.left_center(), egui::Align2::LEFT_CENTER, label, FontId::proportional(12.5), MUTED);
            add(ui);
        });
    }

    /// The game seen from above: York in the middle, the places of the quest around him.
    fn radar(&self, ui: &mut egui::Ui) {
        let (rect, _) = ui.allocate_exact_size(vec2(ui.available_width(), 168.0), Sense::hover());
        let painter = ui.painter_at(rect);
        painter.rect_filled(rect, 6.0, BG);
        let Some(g) = self.game.as_ref().filter(|g| g.in_game) else {
            let text = if self.game.is_some() { self.t("Гра не в ігровому світі", "The game is not in its world") } else { self.t("Гру не підключено", "No game connected") };
            painter.text(rect.center(), egui::Align2::CENTER_CENTER, text, FontId::proportional(12.5), FAINT);
            return;
        };
        let mut points: Vec<(f32, f32, usize, Color32, f32)> = Vec::new(); // x, z, step, colour, radius in units
        for (i, s) in self.quest.steps.iter().enumerate() {
            if let Some(p) = s.character_at.filter(|_| s.kind.has_character()) {
                points.push((p.x, p.z, i, ACCENT_TEXT, 0.0));
            }
            if s.kind == Kind::Reach && s.target != Place::default() {
                points.push((s.target.x, s.target.z, i, AMBER, s.radius as f32 * 4.0));
            }
            if let Some(p) = s.teleport {
                points.push((p.x, p.z, i, MUTED, 0.0));
            }
        }
        let far = points.iter().map(|p| (p.0 - g.x).abs().max((p.1 - g.z).abs())).fold(60.0_f32, f32::max).min(3000.0);
        let scale = (rect.height() * 0.42) / far;
        let centre = rect.center();
        for ring in [0.5_f32, 1.0] {
            painter.circle_stroke(centre, far * scale * ring, Stroke::new(1.0_f32, Color32::from_rgb(0x1A, 0x1A, 0x1D)));
        }
        for (x, z, step, colour, radius) in points {
            let at = centre + vec2((x - g.x) * scale, -(z - g.z) * scale);
            if !rect.contains(at) {
                continue;
            }
            if radius > 0.0 {
                painter.circle_stroke(at, (radius * scale).max(4.0), Stroke::new(1.0_f32, colour));
            }
            painter.circle_filled(at, 4.0, colour);
            painter.text(at + vec2(7.0, 0.0), egui::Align2::LEFT_CENTER, (step + 1).to_string(), FontId::proportional(11.0), if self.selected == Some(step) { Color32::WHITE } else { MUTED });
        }
        let (sin, cos) = g.yaw.sin_cos();
        let ahead = vec2(sin, -cos);
        let side = vec2(-ahead.y, ahead.x);
        painter.add(egui::Shape::convex_polygon(vec![centre + ahead * 9.0, centre - ahead * 5.0 + side * 5.0, centre - ahead * 5.0 - side * 5.0], Color32::WHITE, Stroke::NONE));
        painter.text(rect.left_top() + vec2(8.0, 6.0), egui::Align2::LEFT_TOP, format!("{:.0}  {:.0}  {:.0}", g.x, g.y, g.z), FontId::proportional(11.5), MUTED);
        painter.text(rect.right_top() + vec2(-8.0, 6.0), egui::Align2::RIGHT_TOP, format!("{:02}:{:02}", g.hour, g.minute), FontId::proportional(11.5), MUTED);
        let quest = if g.running { format!("{} {} / {}", self.t("крок", "step"), g.step, g.steps) } else { self.t("квест не запущено", "no quest running").to_string() };
        painter.text(rect.left_bottom() + vec2(8.0, -6.0), egui::Align2::LEFT_BOTTOM, quest, FontId::proportional(11.5), if g.running { GREEN } else { FAINT });
    }

    fn place_row(ui: &mut egui::Ui, place: &mut Place, with_yaw: bool) {
        ui.horizontal(|ui| {
            for (label, value) in [("X", &mut place.x), ("Y", &mut place.y), ("Z", &mut place.z)] {
                ui.label(RichText::new(label).color(FAINT));
                ui.add(egui::DragValue::new(value).speed(0.5).max_decimals(1));
            }
        });
        if with_yaw {
            ui.horizontal(|ui| {
                ui.label(RichText::new("°").color(FAINT));
                let mut degrees = place.yaw.to_degrees();
                if ui.add(egui::DragValue::new(&mut degrees).speed(1.0).max_decimals(0)).changed() {
                    place.yaw = degrees.to_radians();
                }
            });
        }
    }

    fn next_combo(ui: &mut egui::Ui, id: &str, next: &mut i32, count: usize, english: bool) {
        let name = |n: i32| match n {
            0 => if english { "the following step".to_string() } else { "наступний крок".to_string() },
            -1 => if english { "the quest ends".to_string() } else { "квест завершується".to_string() },
            n => format!("{} {n}", if english { "step" } else { "крок" }),
        };
        egui::ComboBox::from_id_salt(id).selected_text(name(*next)).width(190.0).show_ui(ui, |ui| {
            ui.selectable_value(next, 0, name(0));
            ui.selectable_value(next, -1, name(-1));
            for n in 1..=count as i32 {
                ui.selectable_value(next, n, name(n));
            }
        });
    }

    fn right_panel(&mut self, ctx: &egui::Context) {
        egui::SidePanel::right("right").exact_width(318.0).resizable(false).frame(egui::Frame::new().fill(PANEL).inner_margin(12)).show(ctx, |ui| {
            egui::ScrollArea::vertical().show(ui, |ui| {
                ui.label(RichText::new(self.t("Гра · вид зверху", "The game · from above")).strong().size(12.5));
                self.radar(ui);
                let here = self.game.as_ref().filter(|g| g.in_game).map(|g| Place { x: g.x, y: g.y, z: g.z, yaw: g.yaw });
                if self.game.is_none() {
                    ui.label(RichText::new(self.t("Запустіть гру й відкрийте: F10 → Інструменти → Квести → «Відкрити DPQuest Studio».", "Start the game and open: F10 → Tools → Quests → \"Open DPQuest Studio\".")).color(FAINT).size(12.0));
                } else {
                    ui.label(RichText::new(self.t("Біла стрілка — Йорк. Точки — місця кроків квесту.", "The white arrow is York. The dots are the places of the quest's steps.")).color(FAINT).size(12.0));
                }

                let Some(index) = self.selected.filter(|&i| i < self.quest.steps.len()) else {
                    Self::heading(ui, self.t("Властивості · Квест", "Properties · Quest"));
                    for (uk, en, field) in [("Назва", "Name", 0), ("Автор", "Author", 1), ("Банер на початку", "Start banner", 2), ("Текст наприкінці", "Text at the end", 3)] {
                        let label = self.t(uk, en).to_string();
                        let value = match field {
                            0 => &mut self.quest.name,
                            1 => &mut self.quest.author,
                            2 => &mut self.quest.banner,
                            _ => &mut self.quest.end_text,
                        };
                        Self::prop(ui, &label, |ui| {
                            ui.add(egui::TextEdit::singleline(value).desired_width(f32::INFINITY));
                        });
                    }
                    Self::heading(ui, self.t("Опублікувати", "Publish"));
                    ui.label(RichText::new(self.t("Квест зберігається в один файл .dpquest: дані без програмного коду. «Запустити в грі» надсилає його в гру одразу.", "A quest is saved as one .dpquest file: data without program code. \"Run in the game\" sends it to the game at once.")).color(MUTED).size(12.0));
                    return;
                };
                let count = self.quest.steps.len();
                let english = self.english;
                let t = |uk: &'static str, en: &'static str| if english { en } else { uk };
                let mut remove = false;
                let mut teleport_to = None;
                let step = &mut self.quest.steps[index];
                ui.horizontal(|ui| {
                    ui.label(RichText::new(format!("{} · {} {}", t("Властивості", "Properties"), t("крок", "step"), index + 1)).color(ACCENT_TEXT).strong().size(12.5));
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        remove = ui.button(t("Видалити", "Delete")).clicked();
                    });
                });
                egui::ComboBox::from_id_salt("kind")
                    .selected_text(match step.kind {
                        Kind::Talk => t("Розмова з вибором", "Talk with a choice"),
                        Kind::Line => t("Репліка", "A line"),
                        Kind::Reach => t("Дійти до місця", "Reach a place"),
                        Kind::Wait => t("Дочекатися години", "Wait for an hour"),
                    })
                    .width(220.0)
                    .show_ui(ui, |ui| {
                        ui.selectable_value(&mut step.kind, Kind::Talk, t("Розмова з вибором", "Talk with a choice"));
                        ui.selectable_value(&mut step.kind, Kind::Line, t("Репліка", "A line"));
                        ui.selectable_value(&mut step.kind, Kind::Reach, t("Дійти до місця", "Reach a place"));
                        ui.selectable_value(&mut step.kind, Kind::Wait, t("Дочекатися години", "Wait for an hour"));
                    });
                let field = |ui: &mut egui::Ui, label: &str, value: &mut String, rows: usize| {
                    ui.label(RichText::new(label).color(MUTED).size(12.0));
                    if rows > 1 {
                        ui.add(egui::TextEdit::multiline(value).desired_rows(rows).desired_width(f32::INFINITY));
                    } else {
                        ui.add(egui::TextEdit::singleline(value).desired_width(f32::INFINITY));
                    }
                };
                field(ui, t("Ціль, яку бачить гравець", "The objective the player sees"), &mut step.title, 1);

                if step.kind.has_character() {
                    ui.add_space(6.0);
                    ui.label(RichText::new(t("Персонаж", "Character")).color(ACCENT_TEXT).strong());
                    ui.horizontal(|ui| {
                        ui.label(RichText::new(t("житель №", "resident no.")).color(MUTED));
                        ui.add(egui::DragValue::new(&mut step.resident).range(1..=49));
                        ui.label(RichText::new(t("анімація", "motion")).color(MUTED));
                        ui.add(egui::DragValue::new(&mut step.motion_set).range(0..=20));
                        ui.add(egui::DragValue::new(&mut step.motion).range(0..=200));
                    });
                    let mut placed = step.character_at.is_some();
                    if ui.checkbox(&mut placed, t("Стоїть у заданому місці", "Stands at a set place")).changed() {
                        step.character_at = placed.then(|| here.unwrap_or_default());
                    }
                    if let Some(place) = &mut step.character_at {
                        Self::place_row(ui, place, true);
                        ui.horizontal(|ui| {
                            if ui.add_enabled(here.is_some(), egui::Button::new(t("Тут, де стоїть Йорк", "Here, where York stands"))).clicked() {
                                *place = here.unwrap();
                            }
                            if ui.add_enabled(here.is_some(), egui::Button::new(t("Йорка сюди", "York to it"))).clicked() {
                                teleport_to = Some(*place);
                            }
                        });
                    } else {
                        ui.label(RichText::new(t("Інакше з'являється перед Йорком.", "Otherwise appears in front of York.")).color(FAINT).size(12.0));
                    }
                    field(ui, t("Репліка", "Line"), &mut step.line, 2);
                }
                if step.kind == Kind::Talk {
                    field(ui, t("Запитання", "Question"), &mut step.question, 2);
                    field(ui, t("Відповідь «так» (порожньо = Так)", "The \"yes\" answer (empty = Yes)"), &mut step.yes, 1);
                    field(ui, t("Відповідь «ні» (порожньо = Ні)", "The \"no\" answer (empty = No)"), &mut step.no, 1);
                    field(ui, t("Після «так»", "After \"yes\""), &mut step.after_yes, 2);
                    field(ui, t("Після «ні»", "After \"no\""), &mut step.after_no, 2);
                }
                if step.kind == Kind::Reach {
                    ui.add_space(6.0);
                    ui.label(RichText::new(t("Місце", "Place")).color(ACCENT_TEXT).strong());
                    Self::place_row(ui, &mut step.target, false);
                    ui.horizontal(|ui| {
                        ui.label(RichText::new(t("радіус, м", "radius, m")).color(MUTED));
                        ui.add(egui::DragValue::new(&mut step.radius).range(1..=500));
                        ui.label(RichText::new(t("зона (-1 будь-яка)", "zone (-1 any)")).color(MUTED));
                        ui.add(egui::DragValue::new(&mut step.zone).range(-1..=200));
                    });
                    ui.horizontal(|ui| {
                        if ui.add_enabled(here.is_some(), egui::Button::new(t("Тут, де стоїть Йорк", "Here, where York stands"))).clicked() {
                            step.target = Place { yaw: 0.0, ..here.unwrap() };
                        }
                        if ui.add_enabled(here.is_some(), egui::Button::new(t("Йорка сюди", "York to it"))).clicked() {
                            teleport_to = Some(step.target);
                        }
                    });
                }
                if step.kind == Kind::Wait {
                    ui.horizontal(|ui| {
                        ui.label(RichText::new(t("година", "hour")).color(MUTED));
                        ui.add(egui::DragValue::new(&mut step.hour).range(0..=23));
                    });
                }

                ui.add_space(6.0);
                ui.label(RichText::new(t("Коли крок починається", "When the step begins")).color(ACCENT_TEXT).strong());
                let mut teleport = step.teleport.is_some();
                if ui.checkbox(&mut teleport, t("Перенести Йорка", "Move York")).changed() {
                    step.teleport = teleport.then(|| here.unwrap_or_default());
                }
                if let Some(place) = &mut step.teleport {
                    Self::place_row(ui, place, true);
                    if ui.add_enabled(here.is_some(), egui::Button::new(t("Тут, де стоїть Йорк", "Here, where York stands"))).clicked() {
                        *place = here.unwrap();
                    }
                }
                ui.horizontal(|ui| {
                    ui.label(RichText::new(t("година (-1 не міняти)", "hour (-1 leave)")).color(MUTED));
                    ui.add(egui::DragValue::new(&mut step.set_hour).range(-1..=23));
                });
                ui.horizontal(|ui| {
                    ui.label(RichText::new(t("погода", "weather")).color(MUTED));
                    let names = [t("не міняти", "leave"), t("ясно", "clear"), t("хмарно", "cloudy"), t("дощ", "rain")];
                    egui::ComboBox::from_id_salt("weather").selected_text(names[step.weather.clamp(0, 3) as usize]).show_ui(ui, |ui| {
                        for (i, name) in names.iter().enumerate() {
                            ui.selectable_value(&mut step.weather, i as i32, *name);
                        }
                    });
                });
                ui.horizontal(|ui| {
                    ui.label(RichText::new(t("машина (0 немає)", "car (0 none)")).color(MUTED));
                    ui.add(egui::DragValue::new(&mut step.car).range(0..=16));
                    let names = [t("позаду Йорка", "behind York"), t("далеко попереду", "well ahead"), t("у місці", "at a place")];
                    egui::ComboBox::from_id_salt("carplace").selected_text(names[step.car_place.clamp(0, 2) as usize]).show_ui(ui, |ui| {
                        for (i, name) in names.iter().enumerate() {
                            ui.selectable_value(&mut step.car_place, i as i32, *name);
                        }
                    });
                });
                if step.car > 0 && step.car_place == 2 {
                    Self::place_row(ui, &mut step.car_at, true);
                    if ui.add_enabled(here.is_some(), egui::Button::new(t("Тут, де стоїть Йорк", "Here, where York stands"))).clicked() {
                        step.car_at = here.unwrap();
                    }
                }

                ui.add_space(6.0);
                ui.label(RichText::new(t("Коли крок виконано", "When the step is done")).color(ACCENT_TEXT).strong());
                ui.horizontal(|ui| {
                    ui.label(RichText::new(t("предмет №", "item no.")).color(MUTED));
                    ui.add(egui::DragValue::new(&mut step.give_item).range(0..=365));
                    ui.label(RichText::new("×").color(MUTED));
                    ui.add(egui::DragValue::new(&mut step.give_count).range(1..=99));
                    ui.label(RichText::new(t("гроші", "money")).color(MUTED));
                    ui.add(egui::DragValue::new(&mut step.money).range(0..=99999));
                });
                ui.horizontal(|ui| {
                    ui.label(RichText::new(if step.kind == Kind::Talk { t("після «так»:", "after \"yes\":") } else { t("далі:", "then:") }).color(MUTED));
                    Self::next_combo(ui, "nextyes", &mut step.next_yes, count, english);
                });
                if step.kind == Kind::Talk {
                    ui.horizontal(|ui| {
                        ui.label(RichText::new(t("після «ні»:", "after \"no\":")).color(MUTED));
                        Self::next_combo(ui, "nextno", &mut step.next_no, count, english);
                    });
                }
                if let Some(p) = teleport_to {
                    let _ = self.to_game.send(Request::Teleport { x: p.x, y: p.y, z: p.z, yaw: p.yaw });
                }
                if remove {
                    self.remove_step(index);
                }
            });
        });
    }

    fn log_panel(&mut self, ctx: &egui::Context) {
        egui::TopBottomPanel::bottom("log").exact_height(128.0).frame(egui::Frame::new().fill(PANEL).inner_margin(egui::Margin::symmetric(14, 8))).show(ctx, |ui| {
            let problems = self.quest.problems();
            ui.horizontal(|ui| {
                let names = [self.t("Журнал гри", "Game log").to_string(), format!("{} ({})", self.t("Помилки", "Problems"), problems.len()), self.t("Тексти", "Texts").to_string()];
                for (i, name) in names.iter().enumerate() {
                    let chosen = self.tab == i;
                    let response = ui.add(egui::Label::new(RichText::new(name).strong().size(12.5).color(if chosen { Color32::WHITE } else { FAINT })).sense(Sense::click()));
                    if chosen {
                        let r = response.rect;
                        ui.painter().rect_filled(Rect::from_min_max(pos2(r.left(), r.bottom() + 2.0), pos2(r.right(), r.bottom() + 4.0)), 0.0, ACCENT);
                    }
                    if response.clicked() {
                        self.tab = i;
                    }
                    ui.add_space(10.0);
                }
            });
            ui.add_space(4.0);
            egui::ScrollArea::vertical().stick_to_bottom(self.tab == 0).show(ui, |ui| {
                ui.set_width(ui.available_width());
                match self.tab {
                    0 => {
                        for line in &self.log {
                            ui.label(RichText::new(line).color(MUTED).size(12.5));
                        }
                    }
                    1 => {
                        if problems.is_empty() {
                            ui.label(RichText::new(self.t("Зауважень немає.", "Nothing to remark.")).color(GREEN).size(12.5));
                        }
                        for p in problems {
                            let text = match p.step {
                                Some(i) => format!("{} {}: {}", self.t("Крок", "Step"), i + 1, self.t(&p.uk, &p.en)),
                                None => self.t(&p.uk, &p.en).to_string(),
                            };
                            if ui.add(egui::Label::new(RichText::new(text).color(if p.error { CORAL } else { AMBER }).size(12.5)).sense(Sense::click())).clicked() {
                                self.selected = p.step;
                            }
                        }
                    }
                    _ => {
                        for (i, s) in self.quest.steps.iter().enumerate() {
                            for text in [&s.title, &s.line, &s.question, &s.yes, &s.no, &s.after_yes, &s.after_no] {
                                if !text.trim().is_empty() {
                                    ui.label(RichText::new(format!("{}. {}", i + 1, text.trim())).color(MUTED).size(12.5));
                                }
                            }
                        }
                    }
                }
            });
        });
    }

    fn port_position(rect: Rect, kind: Kind, yes: bool) -> Pos2 {
        if kind == Kind::Talk {
            pos2(rect.right(), rect.top() + if yes { 46.0 } else { 70.0 })
        } else {
            pos2(rect.right(), rect.center().y + 8.0)
        }
    }

    fn canvas(&mut self, ctx: &egui::Context) {
        egui::CentralPanel::default().frame(egui::Frame::new().fill(PANEL).inner_margin(egui::Margin { left: 0, right: 0, top: 4, bottom: 0 })).show(ctx, |ui| {
            let area = ui.available_rect_before_wrap();
            ui.painter().rect_filled(area, 6.0, Color32::from_rgb(0x0E, 0x0E, 0x10));
            ui.painter().rect_stroke(area, 6.0, Stroke::new(1.0_f32, LINE), egui::StrokeKind::Inside);
            let background = ui.allocate_rect(area, Sense::click_and_drag());
            if background.dragged() {
                self.pan += background.drag_delta();
            }
            if background.clicked() {
                self.selected = None;
            }
            let painter = ui.painter_at(area);
            // a quiet grid that moves with the canvas
            let step = 40.0;
            let mut x = area.left() + self.pan.x.rem_euclid(step);
            while x < area.right() {
                painter.line_segment([pos2(x, area.top()), pos2(x, area.bottom())], Stroke::new(1.0_f32, Color32::from_rgb(0x12, 0x12, 0x14)));
                x += step;
            }
            let mut y = area.top() + self.pan.y.rem_euclid(step);
            while y < area.bottom() {
                painter.line_segment([pos2(area.left(), y), pos2(area.right(), y)], Stroke::new(1.0_f32, Color32::from_rgb(0x12, 0x12, 0x14)));
                y += step;
            }
            let origin = area.min.to_vec2() + self.pan;
            let rects: Vec<Rect> = self.quest.steps.iter().map(|s| Rect::from_min_size(pos2(s.node[0], s.node[1]) + origin, NODE)).collect();
            let running = self.game.as_ref().filter(|g| g.running).map(|g| g.step as usize);

            // links under the blocks
            let curve = |from: Pos2, to: Pos2, color: Color32| {
                let bend = ((to.x - from.x).abs() * 0.5).max(40.0);
                egui::epaint::CubicBezierShape::from_points_stroke([from, from + vec2(bend, 0.0), to - vec2(bend, 0.0), to], false, Color32::TRANSPARENT, Stroke::new(2.0_f32, color))
            };
            for (i, s) in self.quest.steps.iter().enumerate() {
                for yes in [true, false] {
                    if !yes && s.kind != Kind::Talk {
                        continue;
                    }
                    let from = Self::port_position(rects[i], s.kind, yes);
                    let color = if s.kind != Kind::Talk { TEXT } else if yes { GREEN } else { CORAL };
                    match self.quest.target_of(i, yes) {
                        Some(to) => {
                            painter.add(curve(from, pos2(rects[to].left(), rects[to].top() + 22.0), color));
                        }
                        None => {
                            painter.line_segment([from, from + vec2(26.0, 0.0)], Stroke::new(2.0_f32, color));
                            painter.text(from + vec2(32.0, 0.0), egui::Align2::LEFT_CENTER, self.t("кінець", "end"), FontId::proportional(11.0), FAINT);
                        }
                    }
                }
            }

            let mut drop_on = None;
            for i in 0..self.quest.steps.len() {
                let rect = rects[i];
                let response = ui.interact(rect, ui.id().with(("node", i)), Sense::click_and_drag());
                if response.dragged() {
                    let d = response.drag_delta();
                    self.quest.steps[i].node[0] += d.x;
                    self.quest.steps[i].node[1] += d.y;
                }
                if response.clicked() || response.drag_started() {
                    self.selected = Some(i);
                }
                if response.contains_pointer() {
                    drop_on = Some(i);
                }
                let s = self.quest.steps[i].clone();
                let selected = self.selected == Some(i);
                let now = running == Some(i + 1);
                painter.rect_filled(rect, 8.0, RAISED);
                let head = Rect::from_min_size(rect.min, vec2(NODE.x, 26.0));
                let head_color = match s.kind {
                    Kind::Talk | Kind::Line => HOVER,                               // actions: grey, as in the mockup
                    Kind::Reach | Kind::Wait => Color32::from_rgb(0x7A, 0x15, 0x20), // conditions: dark red
                };
                painter.rect_filled(head, CornerRadius { nw: 8, ne: 8, sw: 0, se: 0 }, head_color);
                painter.rect_stroke(rect, 8.0, Stroke::new(if selected || now { 2.0_f32 } else { 1.0_f32 }, if now { GREEN } else if selected { ACCENT } else { LINE }), egui::StrokeKind::Inside);
                let kind = match s.kind {
                    Kind::Talk => self.t("Розмова", "Talk"),
                    Kind::Line => self.t("Репліка", "Line"),
                    Kind::Reach => self.t("Гравець у зоні", "The player in a zone"),
                    Kind::Wait => self.t("Настала година", "The hour has come"),
                };
                painter.text(head.left_center() + vec2(10.0, 0.0), egui::Align2::LEFT_CENTER, format!("{}. {kind}", i + 1), FontId::proportional(12.5), Color32::WHITE);
                let summary = match s.kind {
                    Kind::Talk => if s.question.is_empty() { s.line.clone() } else { s.question.clone() },
                    Kind::Line => s.line.clone(),
                    Kind::Reach => format!("{:.0}  {:.0}  {:.0}  ·  {} {}", s.target.x, s.target.y, s.target.z, s.radius, self.t("м", "m")),
                    Kind::Wait => format!("{:02}:00", s.hour),
                };
                let room = if s.kind == Kind::Talk { NODE.x - 52.0 } else { NODE.x - 22.0 };
                let galley = painter.layout(summary, FontId::proportional(12.5), MUTED, room);
                let clip = Rect::from_min_size(rect.min + vec2(10.0, 32.0), vec2(room, NODE.y - 38.0));
                painter.with_clip_rect(clip).galley(clip.min, galley, MUTED);
                painter.circle_filled(pos2(rect.left(), rect.top() + 22.0), 4.0, MUTED);

                // the ports a link is pulled from
                for yes in [true, false] {
                    if !yes && s.kind != Kind::Talk {
                        continue;
                    }
                    let at = Self::port_position(rect, s.kind, yes);
                    let color = if s.kind != Kind::Talk { MUTED } else if yes { GREEN } else { CORAL };
                    if s.kind == Kind::Talk {
                        painter.text(at - vec2(10.0, 0.0), egui::Align2::RIGHT_CENTER, if yes { self.t("так", "yes") } else { self.t("ні", "no") }, FontId::proportional(11.0), color);
                    }
                    let port = ui.interact(Rect::from_center_size(at, vec2(18.0, 18.0)), ui.id().with(("port", i, yes)), Sense::drag());
                    painter.circle_filled(at, if port.hovered() || port.dragged() { 7.0 } else { 5.0 }, color);
                    if port.drag_started() {
                        self.linking = Some((i, yes));
                    }
                    if port.dragged() {
                        if let Some(pointer) = ctx.pointer_interact_pos() {
                            painter.add(curve(at, pointer, Color32::WHITE));
                        }
                    }
                    if port.drag_stopped() {
                        if let (Some((from, from_yes)), Some(pointer)) = (self.linking.take(), ctx.pointer_interact_pos()) {
                            if let Some(to) = rects.iter().position(|r| r.contains(pointer)) {
                                let next = if to == from + 1 { 0 } else { to as i32 + 1 };
                                let step = &mut self.quest.steps[from];
                                *(if from_yes { &mut step.next_yes } else { &mut step.next_no }) = next;
                            }
                        }
                    }
                }
            }
            let _ = drop_on;
            if self.quest.steps.is_empty() {
                painter.text(area.center(), egui::Align2::CENTER_CENTER, self.t("Додайте перший крок зліва.", "Add the first step at the left."), FontId::proportional(16.0), FAINT);
            }
            painter.text(
                area.left_bottom() + vec2(12.0, -10.0),
                egui::Align2::LEFT_BOTTOM,
                self.t("Тягніть блоки. Від кружечка справа тягніть зв'язок до іншого блока. Тло тягнеться.", "Drag the blocks. Pull a link from the dot at the right to another block. The background pans."),
                FontId::proportional(12.0),
                FAINT,
            );
        });
    }
}

impl eframe::App for Studio {
    fn update(&mut self, ctx: &egui::Context, _frame: &mut eframe::Frame) {
        self.poll_game(ctx);
        if ctx.input(|i| i.modifiers.command && i.key_pressed(egui::Key::S)) {
            self.save(false);
        }
        self.top_bar(ctx);
        self.left_panel(ctx);
        self.right_panel(ctx);
        self.log_panel(ctx);
        self.canvas(ctx);

        // --screenshot: a picture of the window after a few frames, then the program ends (for checking the look)
        if let Some(path) = self.screenshot.clone() {
            self.frames += 1;
            if self.frames == 8 {
                ctx.send_viewport_cmd(egui::ViewportCommand::Screenshot(Default::default()));
            }
            let image = ctx.input(|i| {
                i.events.iter().find_map(|e| match e {
                    egui::Event::Screenshot { image, .. } => Some(image.clone()),
                    _ => None,
                })
            });
            if let Some(image) = image {
                let _ = image::save_buffer(&path, image.as_raw(), image.width() as u32, image.height() as u32, image::ColorType::Rgba8);
                ctx.send_viewport_cmd(egui::ViewportCommand::Close);
            }
            ctx.request_repaint();
        }
    }
}

fn main() -> eframe::Result {
    let mut port = 0u16;
    let mut open = None;
    let mut screenshot = None;
    let mut english = false;
    let mut args = std::env::args().skip(1);
    while let Some(arg) = args.next() {
        match arg.as_str() {
            "--port" => port = args.next().and_then(|v| v.parse().ok()).unwrap_or(0),
            "--screenshot" => screenshot = args.next().map(PathBuf::from),
            "--en" => english = true,
            _ => open = Some(PathBuf::from(arg)),
        }
    }
    let options = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_title("DPQuest Studio").with_inner_size([1240.0, 760.0]).with_min_inner_size([980.0, 600.0]),
        ..Default::default()
    };
    eframe::run_native("DPQuest Studio", options, Box::new(move |cc| Ok(Box::new(Studio::new(cc, port, open, screenshot, english)))))
}
