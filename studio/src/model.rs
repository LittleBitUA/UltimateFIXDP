//! A quest and its two forms on disk: `.dpquest` (JSON, what this program opens and saves) and the `missionN.ini` text the
//! mod's quest runner reads. A quest is data only: steps, texts, numbers.

use serde::{Deserialize, Serialize};

pub const MAX_STEPS: usize = 16;

/// What a step is. The numbers are the runner's `Kind`.
#[derive(Clone, Copy, PartialEq, Eq, Debug, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Kind {
    Talk,
    Line,
    Reach,
    Wait,
}

impl Kind {
    pub fn number(self) -> i32 {
        match self {
            Kind::Talk => 0,
            Kind::Line => 1,
            Kind::Reach => 2,
            Kind::Wait => 3,
        }
    }
    pub fn from_number(n: i32) -> Kind {
        match n {
            1 => Kind::Line,
            2 => Kind::Reach,
            3 => Kind::Wait,
            _ => Kind::Talk,
        }
    }
    pub fn has_character(self) -> bool {
        matches!(self, Kind::Talk | Kind::Line)
    }
}

/// A place in the game's world, in world units, and a heading in radians.
#[derive(Clone, Copy, PartialEq, Debug, Default, Serialize, Deserialize)]
pub struct Place {
    pub x: f32,
    pub y: f32,
    pub z: f32,
    #[serde(default)]
    pub yaw: f32,
}

fn six() -> i32 {
    6
}
fn one() -> i32 {
    1
}
fn fifteen() -> i32 {
    15
}
fn minus_one() -> i32 {
    -1
}

#[derive(Clone, PartialEq, Debug, Serialize, Deserialize)]
pub struct Step {
    pub kind: Kind,
    #[serde(default)]
    pub title: String,
    // the character of a talk or a line
    #[serde(default = "six")]
    pub resident: i32,
    /// None: the character appears in front of York.
    #[serde(default)]
    pub character_at: Option<Place>,
    #[serde(default = "one")]
    pub motion_set: i32,
    #[serde(default)]
    pub motion: i32,
    #[serde(default)]
    pub line: String,
    #[serde(default)]
    pub question: String,
    #[serde(default)]
    pub yes: String,
    #[serde(default)]
    pub no: String,
    #[serde(default)]
    pub after_yes: String,
    #[serde(default)]
    pub after_no: String,
    // reach a place
    #[serde(default)]
    pub target: Place,
    #[serde(default = "fifteen")]
    pub radius: i32,
    #[serde(default = "minus_one")]
    pub zone: i32,
    // wait for an hour
    #[serde(default)]
    pub hour: i32,
    // when the step begins
    #[serde(default)]
    pub teleport: Option<Place>,
    #[serde(default = "minus_one")]
    pub set_hour: i32,
    #[serde(default)]
    pub weather: i32,
    #[serde(default)]
    pub car: i32,
    #[serde(default)]
    pub car_place: i32,
    #[serde(default)]
    pub car_at: Place,
    // when it is done
    #[serde(default)]
    pub give_item: i32,
    #[serde(default = "one")]
    pub give_count: i32,
    #[serde(default)]
    pub money: i32,
    /// 0 = the following step, -1 = the quest ends, N = step N (1-based).
    #[serde(default)]
    pub next_yes: i32,
    #[serde(default)]
    pub next_no: i32,
    /// Where the block stands on the canvas of this program; the game does not read it.
    #[serde(default)]
    pub node: [f32; 2],
}

impl Step {
    pub fn new(kind: Kind) -> Step {
        Step {
            kind,
            title: String::new(),
            resident: 6,
            character_at: None,
            motion_set: 1,
            motion: 0,
            line: String::new(),
            question: String::new(),
            yes: String::new(),
            no: String::new(),
            after_yes: String::new(),
            after_no: String::new(),
            target: Place::default(),
            radius: 15,
            zone: -1,
            hour: 12,
            teleport: None,
            set_hour: -1,
            weather: 0,
            car: 0,
            car_place: 0,
            car_at: Place::default(),
            give_item: 0,
            give_count: 1,
            money: 0,
            next_yes: 0,
            next_no: 0,
            node: [0.0, 0.0],
        }
    }
}

#[derive(Clone, PartialEq, Debug, Serialize, Deserialize)]
pub struct Quest {
    /// Always "dpquest".
    pub format: String,
    pub version: u32,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub author: String,
    #[serde(default)]
    pub banner: String,
    #[serde(default)]
    pub end_text: String,
    pub steps: Vec<Step>,
}

impl Default for Quest {
    fn default() -> Quest {
        let mut talk = Step::new(Kind::Talk);
        talk.node = [60.0, 80.0];
        Quest { format: "dpquest".into(), version: 1, name: String::new(), author: String::new(), banner: String::new(), end_text: String::new(), steps: vec![talk] }
    }
}

/// A fault that keeps a quest from running, or a remark. `step` is 0-based.
#[derive(Clone, PartialEq, Debug)]
pub struct Problem {
    pub step: Option<usize>,
    pub error: bool,
    pub uk: String,
    pub en: String,
}

fn thousandths(v: f32) -> i32 {
    (v * 1000.0).round() as i32
}
fn one_line(s: &str) -> String {
    s.replace(['\r', '\n'], " ").trim().to_string()
}

impl Quest {
    pub fn from_json(text: &str) -> Result<Quest, String> {
        let text = text.trim_start_matches('\u{feff}');
        let quest: Quest = serde_json::from_str(text).map_err(|e| e.to_string())?;
        if quest.format != "dpquest" {
            return Err("not a dpquest file".into());
        }
        if quest.version != 1 {
            return Err(format!("made by a newer version of the format ({})", quest.version));
        }
        if quest.steps.len() > MAX_STEPS {
            return Err(format!("more than {MAX_STEPS} steps"));
        }
        Ok(quest)
    }

    pub fn to_json(&self) -> String {
        serde_json::to_string_pretty(self).unwrap_or_default() + "\n"
    }

    /// Where step `index` (0-based) leads: the 0-based step, or None when the quest ends there.
    pub fn target_of(&self, index: usize, yes: bool) -> Option<usize> {
        let step = &self.steps[index];
        let next = if yes { step.next_yes } else { step.next_no };
        match next {
            0 => (index + 1 < self.steps.len()).then_some(index + 1),
            n if n > 0 && (n as usize) <= self.steps.len() => Some(n as usize - 1),
            _ => None,
        }
    }

    pub fn problems(&self) -> Vec<Problem> {
        let mut out = Vec::new();
        let mut add = |step: Option<usize>, error: bool, uk: &str, en: &str| out.push(Problem { step, error, uk: uk.into(), en: en.into() });
        if self.steps.is_empty() {
            add(None, true, "У квесті немає жодного кроку.", "The quest has no steps.");
        }
        if self.name.trim().is_empty() {
            add(None, false, "Квест без назви.", "The quest has no name.");
        }
        for (i, s) in self.steps.iter().enumerate() {
            let at = Some(i);
            match s.kind {
                Kind::Talk => {
                    if s.question.trim().is_empty() {
                        add(at, true, "Розмова без запитання.", "A talk without a question.");
                    }
                    if !(1..=49).contains(&s.resident) {
                        add(at, true, "Персонаж: номер від 1 до 49.", "Character: a number from 1 to 49.");
                    }
                }
                Kind::Line => {
                    if s.line.trim().is_empty() {
                        add(at, true, "Репліка без тексту.", "A line without text.");
                    }
                    if !(1..=49).contains(&s.resident) {
                        add(at, true, "Персонаж: номер від 1 до 49.", "Character: a number from 1 to 49.");
                    }
                }
                Kind::Reach => {
                    if s.target == Place::default() {
                        add(at, true, "Місце не задано: візьміть його з гри.", "No place set: take it from the game.");
                    }
                    if s.radius < 1 {
                        add(at, true, "Радіус має бути більший за нуль.", "The radius must be above zero.");
                    }
                }
                Kind::Wait => {
                    if !(0..=23).contains(&s.hour) {
                        add(at, true, "Година від 0 до 23.", "An hour from 0 to 23.");
                    }
                }
            }
            for (text, cap) in [(&s.title, 95), (&s.line, 199), (&s.question, 199), (&s.yes, 39), (&s.no, 39), (&s.after_yes, 199), (&s.after_no, 199)] {
                if text.chars().count() > cap {
                    add(at, true, &format!("Текст довший за {cap} знаків: гра його обріже."), &format!("A text longer than {cap} characters: the game cuts it."));
                }
            }
            for next in [s.next_yes, s.next_no] {
                if next > self.steps.len() as i32 || next < -1 {
                    add(at, true, "Перехід веде на крок, якого немає.", "A link leads to a step that does not exist.");
                }
            }
        }
        // steps nothing leads to
        let mut reached = vec![false; self.steps.len()];
        let mut stack = if self.steps.is_empty() { vec![] } else { vec![0usize] };
        while let Some(i) = stack.pop() {
            if std::mem::replace(&mut reached[i], true) {
                continue;
            }
            stack.extend(self.target_of(i, true));
            if self.steps[i].kind == Kind::Talk {
                stack.extend(self.target_of(i, false));
            }
        }
        for (i, r) in reached.iter().enumerate() {
            if !r {
                out.push(Problem { step: Some(i), error: false, uk: "До цього кроку нічого не веде.".into(), en: "Nothing leads to this step.".into() });
            }
        }
        out
    }

    /// The text of `missionN.ini`, as the mod's runner reads it.
    pub fn to_ini(&self) -> String {
        let mut t = String::from("\u{feff}; Made by DPQuest Studio. Edit the .dpquest file, not this one.\r\n[Mission]\r\n");
        let put = |t: &mut String, key: &str, value: String| {
            t.push_str(key);
            t.push('=');
            t.push_str(&value);
            t.push_str("\r\n");
        };
        put(&mut t, "Name", one_line(&self.name));
        put(&mut t, "Author", one_line(&self.author));
        put(&mut t, "Banner", one_line(&self.banner));
        put(&mut t, "EndText", one_line(&self.end_text));
        put(&mut t, "Steps", self.steps.len().min(MAX_STEPS).to_string());
        for (i, s) in self.steps.iter().take(MAX_STEPS).enumerate() {
            t.push_str(&format!("\r\n[Step{}]\r\n", i + 1));
            put(&mut t, "Kind", s.kind.number().to_string());
            put(&mut t, "Title", one_line(&s.title));
            if s.kind.has_character() {
                put(&mut t, "Resident", s.resident.to_string());
                put(&mut t, "Placed", (s.character_at.is_some() as i32).to_string());
                if let Some(p) = s.character_at {
                    for (key, v) in [("X", p.x), ("Y", p.y), ("Z", p.z), ("Yaw", p.yaw)] {
                        put(&mut t, key, thousandths(v).to_string());
                    }
                }
                put(&mut t, "MotionSet", s.motion_set.to_string());
                put(&mut t, "Motion", s.motion.to_string());
                put(&mut t, "Line", one_line(&s.line));
            }
            if s.kind == Kind::Talk {
                for (key, v) in [("Question", &s.question), ("Yes", &s.yes), ("No", &s.no), ("AfterYes", &s.after_yes), ("AfterNo", &s.after_no)] {
                    put(&mut t, key, one_line(v));
                }
            }
            if s.kind == Kind::Reach {
                for (key, v) in [("X", s.target.x), ("Y", s.target.y), ("Z", s.target.z)] {
                    put(&mut t, key, thousandths(v).to_string());
                }
                put(&mut t, "Radius", s.radius.to_string());
                put(&mut t, "Zone", s.zone.to_string());
            }
            if s.kind == Kind::Wait {
                put(&mut t, "Hour", s.hour.to_string());
            }
            put(&mut t, "Teleport", (s.teleport.is_some() as i32).to_string());
            if let Some(p) = s.teleport {
                for (key, v) in [("TX", p.x), ("TY", p.y), ("TZ", p.z), ("TYaw", p.yaw)] {
                    put(&mut t, key, thousandths(v).to_string());
                }
            }
            put(&mut t, "SetHour", s.set_hour.to_string());
            put(&mut t, "Weather", s.weather.to_string());
            put(&mut t, "Car", s.car.to_string());
            put(&mut t, "CarPlace", s.car_place.to_string());
            if s.car_place == 2 {
                for (key, v) in [("CarX", s.car_at.x), ("CarY", s.car_at.y), ("CarZ", s.car_at.z), ("CarYaw", s.car_at.yaw)] {
                    put(&mut t, key, thousandths(v).to_string());
                }
            }
            put(&mut t, "GiveItem", s.give_item.to_string());
            put(&mut t, "GiveCount", s.give_count.to_string());
            put(&mut t, "Money", s.money.to_string());
            put(&mut t, "NextYes", s.next_yes.to_string());
            put(&mut t, "NextNo", s.next_no.to_string());
        }
        t
    }

    /// Reads a `missionN.ini` (UTF-8), for quests made with the older editor.
    pub fn from_ini(text: &str) -> Quest {
        let mut quest = Quest { steps: Vec::new(), ..Quest::default() };
        let mut count = 0usize;
        let mut section = String::new();
        let mut raw: Vec<std::collections::HashMap<String, String>> = Vec::new();
        for line in text.trim_start_matches('\u{feff}').lines() {
            let line = line.trim();
            if line.starts_with('[') && line.ends_with(']') {
                section = line[1..line.len() - 1].to_ascii_lowercase();
                continue;
            }
            if line.is_empty() || line.starts_with(';') {
                continue;
            }
            let Some((key, value)) = line.split_once('=') else { continue };
            let (key, value) = (key.trim().to_ascii_lowercase(), value.trim().to_string());
            if section == "mission" {
                match key.as_str() {
                    "name" => quest.name = value,
                    "author" => quest.author = value,
                    "banner" => quest.banner = value,
                    "endtext" => quest.end_text = value,
                    "steps" => count = value.parse().unwrap_or(0),
                    _ => {}
                }
            } else if let Some(n) = section.strip_prefix("step").and_then(|n| n.parse::<usize>().ok()) {
                if (1..=MAX_STEPS).contains(&n) {
                    if raw.len() < n {
                        raw.resize(n, Default::default());
                    }
                    raw[n - 1].insert(key, value);
                }
            }
        }
        raw.truncate(count.clamp(0, MAX_STEPS).max(if count == 0 { raw.len() } else { 0 }));
        for (i, map) in raw.iter().enumerate() {
            let int = |key: &str, default: i32| map.get(key).and_then(|v| v.parse::<i32>().ok()).unwrap_or(default);
            let text = |key: &str| map.get(key).cloned().unwrap_or_default();
            let place = |x: &str, y: &str, z: &str, yaw: &str| Place {
                x: int(x, 0) as f32 / 1000.0,
                y: int(y, 0) as f32 / 1000.0,
                z: int(z, 0) as f32 / 1000.0,
                yaw: int(yaw, 0) as f32 / 1000.0,
            };
            let kind = Kind::from_number(int("kind", 0));
            let mut s = Step::new(kind);
            s.title = text("title");
            s.resident = int("resident", 6);
            if kind.has_character() && int("placed", 0) != 0 {
                s.character_at = Some(place("x", "y", "z", "yaw"));
            }
            if kind == Kind::Reach {
                s.target = place("x", "y", "z", "");
            }
            s.motion_set = int("motionset", 1);
            s.motion = int("motion", 0);
            s.line = text("line");
            s.question = text("question");
            s.yes = text("yes");
            s.no = text("no");
            s.after_yes = text("afteryes");
            s.after_no = text("afterno");
            s.radius = int("radius", 15);
            s.zone = int("zone", -1);
            s.hour = int("hour", 0);
            if int("teleport", 0) != 0 {
                s.teleport = Some(place("tx", "ty", "tz", "tyaw"));
            }
            s.set_hour = int("sethour", -1);
            s.weather = int("weather", 0);
            s.car = int("car", 0);
            s.car_place = int("carplace", 0);
            s.car_at = place("carx", "cary", "carz", "caryaw");
            s.give_item = int("giveitem", 0);
            s.give_count = int("givecount", 1);
            s.money = int("money", 0);
            s.next_yes = int("nextyes", 0);
            s.next_no = int("nextno", 0);
            s.node = [60.0 + (i % 4) as f32 * 250.0, 80.0 + (i / 4) as f32 * 190.0];
            quest.steps.push(s);
        }
        quest
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample() -> Quest {
        let mut q = Quest::default();
        q.name = "Вишневий пиріг".into();
        q.steps[0].question = "Допоможете?".into();
        q.steps[0].character_at = Some(Place { x: 1203.4, y: 12.0, z: -884.2, yaw: 3.1 });
        q.steps[0].next_no = -1;
        let mut reach = Step::new(Kind::Reach);
        reach.target = Place { x: 10.0, y: 0.0, z: 20.5, yaw: 0.0 };
        q.steps.push(reach);
        q
    }

    #[test]
    fn json_round_trip() {
        let q = sample();
        assert_eq!(Quest::from_json(&q.to_json()).unwrap(), q);
    }

    #[test]
    fn ini_round_trip() {
        let q = sample();
        let back = Quest::from_ini(&q.to_ini());
        assert_eq!(back.name, q.name);
        assert_eq!(back.steps.len(), 2);
        assert_eq!(back.steps[0].character_at.unwrap().x, 1203.4);
        assert_eq!(back.steps[0].next_no, -1);
        assert_eq!(back.steps[1].kind, Kind::Reach);
        assert_eq!(back.steps[1].target.z, 20.5);
    }

    #[test]
    fn ini_has_what_the_runner_reads() {
        let ini = sample().to_ini();
        assert!(ini.starts_with('\u{feff}'));
        assert!(ini.contains("[Mission]\r\nName=Вишневий пиріг\r\n"));
        assert!(ini.contains("Steps=2\r\n"));
        assert!(ini.contains("[Step1]\r\nKind=0\r\n"));
        assert!(ini.contains("Placed=1\r\nX=1203400\r\nY=12000\r\nZ=-884200\r\n"));
        assert!(ini.contains("[Step2]\r\nKind=2\r\n"));
    }

    #[test]
    fn a_text_cannot_add_keys() {
        let mut q = sample();
        q.steps[0].question = "a\r\nMoney=99999\n[Step9]".into();
        let ini = q.to_ini();
        assert!(!ini.contains("\nMoney=99999"));
        assert!(!ini.contains("\n[Step9]"));
    }

    #[test]
    fn refuses_foreign_and_newer_files() {
        assert!(Quest::from_json("{}").is_err());
        assert!(Quest::from_json(r#"{"format":"other","version":1,"steps":[]}"#).is_err());
        assert!(Quest::from_json(r#"{"format":"dpquest","version":2,"steps":[]}"#).is_err());
        assert!(Quest::from_json(r#"{"format":"dpquest","version":1,"steps":[]}"#).is_ok());
    }

    #[test]
    fn finds_problems() {
        let mut q = Quest::default();
        assert!(q.problems().iter().any(|p| p.error)); // a talk without a question
        q.steps[0].question = "?".into();
        q.steps[0].next_yes = 7;
        assert!(q.problems().iter().any(|p| p.error && p.en.contains("link")));
        q.steps[0].next_yes = -1;
        q.steps[0].next_no = -1;
        q.steps.push(Step::new(Kind::Wait));
        assert!(q.problems().iter().any(|p| !p.error && p.step == Some(1)));
    }

    #[test]
    fn links() {
        let q = sample();
        assert_eq!(q.target_of(0, true), Some(1));
        assert_eq!(q.target_of(0, false), None);
        assert_eq!(q.target_of(1, true), None);
    }
}
