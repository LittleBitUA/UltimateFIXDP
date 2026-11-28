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
    port: u16,
    to_game: Sender<Request>,
    from_game: Receiver<Answer>,
    asked_at: Instant,
    waiting: bool,
    screenshot: Option<PathBuf>,
    frames: u32,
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
    v.widgets.inactive.bg_fill = RAISED;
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
    v.widgets.inactive.bg_stroke = Stroke::new(1.0_f32, LINE);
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
        s.spacing.item_spacing = vec2(8.0, 7.0);
        s.spacing.button_padding = vec2(10.0, 5.0);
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

    fn top_bar(&mut self, ctx: &egui::Context) {
        egui::TopBottomPanel::top("top").frame(egui::Frame::new().fill(PANEL).inner_margin(egui::Margin::symmetric(12, 8))).show(ctx, |ui| {
            ui.horizontal(|ui| {
                ui.label(RichText::new("DPQuest Studio").size(17.0).strong());
                ui.add_space(8.0);
                if ui.button(self.t("Новий", "New")).clicked() {
                    self.quest = Quest::default();
                    self.saved = self.quest.clone();
                    self.path = None;
                    self.selected = Some(0);
                }
                if ui.button(self.t("Відкрити", "Open")).clicked() {
                    if let Some(path) = rfd::FileDialog::new().add_filter("DPQuest", &["dpquest"]).add_filter("missionN.ini", &["ini"]).pick_file() {
                        self.open(path);
                    }
                }
                if ui.button(self.t("Зберегти", "Save")).clicked() {
                    self.save(false);
                }
                if ui.button(self.t("Зберегти як", "Save as")).clicked() {
                    self.save(true);
                }
                let name = self.path.as_ref().and_then(|p| p.file_name()).map(|n| n.to_string_lossy().to_string()).unwrap_or_else(|| self.t("новий квест", "new quest").to_string());
                let changed = self.quest != self.saved;
                ui.label(RichText::new(format!("{name}{}", if changed { self.t(" · не збережено", " · not saved") } else { "" })).color(if changed { AMBER } else { FAINT }));

                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    let online = self.game.is_some();
                    if ui.add_enabled(online, egui::Button::new(RichText::new(self.t("Запустити в грі", "Run in the game")).color(Color32::WHITE)).fill(if online { ACCENT } else { RAISED })).clicked() {
                        self.run();
                    }
                    if ui.add_enabled(online, egui::Button::new(self.t("Зупинити", "Stop"))).clicked() {
                        let _ = self.to_game.send(Request::Stop { slot: STUDIO_SLOT });
                    }
                    let (dot, text) = match &self.game {
                        Some(g) if g.in_game => (GREEN, self.t("Гру підключено", "Game connected").to_string()),
                        Some(_) => (AMBER, self.t("Гра в меню", "Game in a menu").to_string()),
                        None => (FAINT, self.t("Гру не знайдено", "No game").to_string()),
                    };
                    ui.label(RichText::new(text).color(MUTED));
                    let (rect, _) = ui.allocate_exact_size(vec2(10.0, 10.0), Sense::hover());
                    ui.painter().circle_filled(rect.center(), 5.0, dot);
                    ui.add_space(10.0);
                    if ui.button(if self.english { "УКР" } else { "ENG" }).clicked() {
                        self.english = !self.english;
                    }
                });
            });
        });
    }

    fn left_panel(&mut self, ctx: &egui::Context) {
        egui::SidePanel::left("left").exact_width(250.0).frame(egui::Frame::new().fill(PANEL).inner_margin(14)).show(ctx, |ui| {
            egui::ScrollArea::vertical().show(ui, |ui| {
                ui.label(RichText::new(self.t("Додати крок", "Add a step")).color(ACCENT_TEXT).strong());
                for (kind, uk, en) in [
                    (Kind::Talk, "Розмова з вибором", "Talk with a choice"),
                    (Kind::Line, "Репліка", "A line"),
                    (Kind::Reach, "Дійти до місця", "Reach a place"),
                    (Kind::Wait, "Дочекатися години", "Wait for an hour"),
                ] {
                    if ui.add_sized([ui.available_width(), 30.0], egui::Button::new(self.t(uk, en))).clicked() {
                        self.add_step(kind);
                    }
                }
                ui.add_space(10.0);
                ui.label(RichText::new(self.t("Квест", "Quest")).color(ACCENT_TEXT).strong());
                for (uk, en, hint_uk, hint_en, field) in [
                    ("Назва", "Name", "", "", 0),
                    ("Автор", "Author", "", "", 1),
                    ("Банер на початку", "Start banner", "порожньо = без банера", "empty = none", 2),
                    ("Текст наприкінці", "Text at the end", "", "", 3),
                ] {
                    ui.label(RichText::new(self.t(uk, en)).color(MUTED).size(12.0));
                    let hint = self.t(hint_uk, hint_en).to_string();
                    let value = match field {
                        0 => &mut self.quest.name,
                        1 => &mut self.quest.author,
                        2 => &mut self.quest.banner,
                        _ => &mut self.quest.end_text,
                    };
                    ui.add(egui::TextEdit::singleline(value).hint_text(hint).desired_width(f32::INFINITY));
                }
                ui.add_space(10.0);
                ui.label(RichText::new(self.t("Перевірка", "Check")).color(ACCENT_TEXT).strong());
                let problems = self.quest.problems();
                if problems.is_empty() {
                    ui.label(RichText::new(self.t("Зауважень немає.", "Nothing to remark.")).color(GREEN));
                }
                for p in problems {
                    let text = match p.step {
                        Some(i) => format!("{} {}: {}", self.t("Крок", "Step"), i + 1, self.t(&p.uk, &p.en)),
                        None => self.t(&p.uk, &p.en).to_string(),
                    };
                    if ui.add(egui::Label::new(RichText::new(text).color(if p.error { CORAL } else { AMBER }).size(12.5)).sense(Sense::click())).clicked() {
                        self.selected = p.step.or(self.selected);
                    }
                }
            });
        });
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
        egui::SidePanel::right("right").exact_width(330.0).frame(egui::Frame::new().fill(PANEL).inner_margin(14)).show(ctx, |ui| {
            egui::ScrollArea::vertical().show(ui, |ui| {
                // the game beside the quest
                ui.label(RichText::new(self.t("Гра", "The game")).color(ACCENT_TEXT).strong());
                let here = self.game.as_ref().filter(|g| g.in_game).map(|g| Place { x: g.x, y: g.y, z: g.z, yaw: g.yaw });
                match &self.game {
                    Some(g) if g.in_game => {
                        ui.label(format!("{} {:.1}  {:.1}  {:.1}", self.t("Йорк:", "York:"), g.x, g.y, g.z));
                        ui.label(RichText::new(format!("{} {:02}:{:02}  ·  {} {}", self.t("час", "time"), g.hour, g.minute, self.t("зона", "zone"), g.zone)).color(MUTED));
                        let quest = if g.running { format!("{} {} / {}", self.t("квест: крок", "quest: step"), g.step, g.steps) } else { self.t("квест не запущено", "no quest running").to_string() };
                        ui.label(RichText::new(quest).color(if g.running { GREEN } else { MUTED }));
                    }
                    Some(_) => {
                        ui.label(RichText::new(self.t("Гра відкрита, але не в ігровому світі.", "The game is open, but not in its world.")).color(MUTED));
                    }
                    None => {
                        ui.label(RichText::new(self.t("Запустіть гру й відкрийте: F10 → Інструменти → Квести → «Відкрити DPQuest Studio».", "Start the game and open: F10 → Tools → Quests → \"Open DPQuest Studio\".")).color(MUTED));
                        let ports = if self.port != 0 { self.port.to_string() } else { format!("{}–{}", game::PORTS.start, game::PORTS.end - 1) };
                        ui.label(RichText::new(format!("127.0.0.1:{ports}")).color(FAINT).size(12.0));
                    }
                }
                ui.add_space(8.0);
                ui.separator();

                let Some(index) = self.selected.filter(|&i| i < self.quest.steps.len()) else {
                    ui.label(RichText::new(self.t("Виберіть крок на полотні.", "Pick a step on the canvas.")).color(MUTED));
                    return;
                };
                let count = self.quest.steps.len();
                let english = self.english;
                let t = |uk: &'static str, en: &'static str| if english { en } else { uk };
                let mut remove = false;
                let mut teleport_to = None;
                let step = &mut self.quest.steps[index];
                ui.horizontal(|ui| {
                    ui.label(RichText::new(format!("{} {}", t("Крок", "Step"), index + 1)).color(ACCENT_TEXT).strong());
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
        egui::TopBottomPanel::bottom("log").exact_height(110.0).frame(egui::Frame::new().fill(PANEL).inner_margin(egui::Margin::symmetric(14, 8))).show(ctx, |ui| {
            ui.label(RichText::new(self.t("Журнал", "Log")).color(ACCENT_TEXT).strong());
            egui::ScrollArea::vertical().stick_to_bottom(true).show(ui, |ui| {
                ui.set_width(ui.available_width());
                for line in &self.log {
                    ui.label(RichText::new(line).color(MUTED).size(12.5));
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
        egui::CentralPanel::default().frame(egui::Frame::new().fill(BG)).show(ctx, |ui| {
            let area = ui.available_rect_before_wrap();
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
                    let color = if s.kind != Kind::Talk { MUTED } else if yes { GREEN } else { CORAL };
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
                    Kind::Talk | Kind::Line => Color32::from_rgb(0x2C, 0x2C, 0x33),
                    Kind::Reach => Color32::from_rgb(0x5A, 0x16, 0x1F),
                    Kind::Wait => Color32::from_rgb(0x3A, 0x30, 0x18),
                };
                painter.rect_filled(head, CornerRadius { nw: 8, ne: 8, sw: 0, se: 0 }, head_color);
                painter.rect_stroke(rect, 8.0, Stroke::new(if selected || now { 2.0_f32 } else { 1.0_f32 }, if now { GREEN } else if selected { ACCENT } else { LINE }), egui::StrokeKind::Inside);
                let kind = match s.kind {
                    Kind::Talk => self.t("Розмова", "Talk"),
                    Kind::Line => self.t("Репліка", "Line"),
                    Kind::Reach => self.t("Дійти до місця", "Reach a place"),
                    Kind::Wait => self.t("Дочекатися години", "Wait for an hour"),
                };
                painter.text(head.left_center() + vec2(10.0, 0.0), egui::Align2::LEFT_CENTER, format!("{}. {kind}", i + 1), FontId::proportional(13.0), Color32::WHITE);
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
        self.log_panel(ctx);
        self.left_panel(ctx);
        self.right_panel(ctx);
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
