//! The link to the running game: the small HTTP interface the mod serves on 127.0.0.1 (see src/modules/editor_server.cpp).
//! Requests run on a worker thread, so the window never waits for the game.

use std::io::{Read, Write};
use std::net::{SocketAddr, TcpStream};
use std::sync::mpsc::{channel, Receiver, Sender};
use std::time::Duration;

#[derive(Clone, Debug, Default, PartialEq)]
pub struct GameState {
    pub version: String,
    pub in_game: bool,
    pub free: bool,
    pub x: f32,
    pub y: f32,
    pub z: f32,
    pub yaw: f32,
    pub zone: i32,
    pub hour: i32,
    pub minute: i32,
    pub running: bool,
    pub step: i32,
    pub steps: i32,
    pub state: String,
}

/// The names the game knows: residents, items and cars by their numbers.
#[derive(Clone, Debug, Default)]
pub struct Lists {
    pub residents: Vec<(i32, String)>,
    pub items: Vec<(i32, String)>,
    pub cars: Vec<(i32, String)>,
}

pub const TILE: usize = 256; // a map tile as this program keeps it: 256 x 256 RGBA

pub enum Request {
    State,
    Lists,
    /// One of the 64 tiles of the game's own map of the town.
    MapTile(usize),
    /// Writes the quest into a slot and starts it from its first step.
    Run { slot: u32, ini: String },
    Stop { slot: u32 },
    Teleport { x: f32, y: f32, z: f32, yaw: f32 },
}

pub enum Answer {
    State(GameState),
    Lists(Lists),
    Tile(usize, Vec<u8>),
    Offline,
    Done(&'static str),
    Failed(String),
}

fn http(port: u16, method: &str, path: &str, body: &[u8]) -> Result<Vec<u8>, String> {
    let address = SocketAddr::from(([127, 0, 0, 1], port));
    let mut stream = TcpStream::connect_timeout(&address, Duration::from_millis(400)).map_err(|e| e.to_string())?;
    stream.set_read_timeout(Some(Duration::from_secs(3))).ok();
    stream.set_write_timeout(Some(Duration::from_secs(3))).ok();
    let head = format!("{method} {path} HTTP/1.1\r\nHost: 127.0.0.1:{port}\r\nContent-Length: {}\r\nConnection: close\r\n\r\n", body.len());
    stream.write_all(head.as_bytes()).map_err(|e| e.to_string())?;
    stream.write_all(body).map_err(|e| e.to_string())?;
    let mut answer = Vec::new();
    stream.take(4 << 20).read_to_end(&mut answer).map_err(|e| e.to_string())?;
    let split = answer.windows(4).position(|w| w == b"\r\n\r\n").ok_or("a broken answer")?;
    let status = String::from_utf8_lossy(&answer[..split.min(40)]).to_string();
    if !status.contains(" 200") {
        return Err(status.lines().next().unwrap_or("").to_string());
    }
    Ok(answer[split + 4..].to_vec())
}

fn parse_state(body: &[u8]) -> Option<GameState> {
    let v: serde_json::Value = serde_json::from_slice(body).ok()?;
    let int = |key: &str| v.get(key).and_then(|x| x.as_i64()).unwrap_or(0);
    let place = |key: &str| int(key) as f32 / 1000.0;
    Some(GameState {
        version: v.get("version")?.as_str()?.to_string(),
        in_game: int("inGame") != 0,
        free: int("free") != 0,
        x: place("x"),
        y: place("y"),
        z: place("z"),
        yaw: place("yaw"),
        zone: int("zone") as i32,
        hour: int("hour") as i32,
        minute: int("minute") as i32,
        running: int("running") != 0,
        step: int("step") as i32,
        steps: int("steps") as i32,
        state: v.get("state").and_then(|x| x.as_str()).unwrap_or("").to_string(),
    })
}

/// Starts the worker. `wake` is called after every answer, to repaint the window.
fn parse_lists(body: &[u8]) -> Option<Lists> {
    let v: serde_json::Value = serde_json::from_slice(body).ok()?;
    let list = |key: &str| -> Vec<(i32, String)> {
        v.get(key)
            .and_then(|a| a.as_array())
            .map(|a| a.iter().filter_map(|e| Some((e.get("id")?.as_i64()? as i32, e.get("name")?.as_str()?.to_string()))).collect())
            .unwrap_or_default()
    };
    Some(Lists { residents: list("residents"), items: list("items"), cars: list("cars") })
}

/// A DDS file with DXT1 data, reduced to TILE x TILE RGBA (one pixel of every block that falls on the grid).
pub fn decode_tile(b: &[u8]) -> Option<Vec<u8>> {
    let u32_at = |o: usize| u32::from_le_bytes([b[o], b[o + 1], b[o + 2], b[o + 3]]);
    if b.len() < 128 || u32_at(0) != 0x2053_4444 || u32_at(84) != 0x3154_5844 {
        return None;
    }
    let (h, w) = (u32_at(12) as usize, u32_at(16) as usize);
    if w < TILE || h < TILE || w > 4096 || h > 4096 || w % 4 != 0 || h % 4 != 0 || b.len() < 128 + (w / 4) * (h / 4) * 8 {
        return None;
    }
    let mut out = vec![255u8; TILE * TILE * 4];
    for oy in 0..TILE {
        for ox in 0..TILE {
            let (px, py) = (ox * w / TILE, oy * h / TILE);
            let o = 128 + ((py / 4) * (w / 4) + px / 4) * 8;
            let c0 = u16::from_le_bytes([b[o], b[o + 1]]);
            let c1 = u16::from_le_bytes([b[o + 2], b[o + 3]]);
            let rgb = |c: u16| [((c >> 11) as u32 * 255 / 31) as u8, ((c >> 5 & 63) as u32 * 255 / 63) as u8, ((c & 31) as u32 * 255 / 31) as u8];
            let (a, z) = (rgb(c0), rgb(c1));
            let index = (b[o + 4 + py % 4] >> ((px % 4) * 2)) & 3;
            let mix = |x: u8, y: u8, wx: u32, wy: u32| ((x as u32 * wx + y as u32 * wy) / (wx + wy)) as u8;
            let colour = match (index, c0 > c1) {
                (0, _) => a,
                (1, _) => z,
                (2, true) => [mix(a[0], z[0], 2, 1), mix(a[1], z[1], 2, 1), mix(a[2], z[2], 2, 1)],
                (2, false) => [mix(a[0], z[0], 1, 1), mix(a[1], z[1], 1, 1), mix(a[2], z[2], 1, 1)],
                (_, true) => [mix(a[0], z[0], 1, 2), mix(a[1], z[1], 1, 2), mix(a[2], z[2], 1, 2)],
                (_, false) => [0, 0, 0],
            };
            let at = (oy * TILE + ox) * 4;
            out[at..at + 3].copy_from_slice(&colour);
        }
    }
    Some(out)
}

/// The ports the mod's editor interface listens on (the first free one of them).
pub const PORTS: std::ops::Range<u16> = 47800..47810;

pub fn start(fixed: u16, wake: impl Fn() + Send + 'static) -> (Sender<Request>, Receiver<Answer>) {
    let (to_worker, requests) = channel::<Request>();
    let (answers, from_worker) = channel::<Answer>();
    std::thread::spawn(move || {
        let mut port = if fixed != 0 { fixed } else { PORTS.start };
        for request in requests {
            let answer = match request {
                Request::State => {
                    let mut state = http(port, "GET", "/api/state", b"").ok().and_then(|body| parse_state(&body));
                    if state.is_none() && fixed == 0 {
                        // the game may have been started again and taken another of its ports
                        for candidate in PORTS {
                            if let Some(found) = http(candidate, "GET", "/api/state", b"").ok().and_then(|body| parse_state(&body)) {
                                port = candidate;
                                state = Some(found);
                                break;
                            }
                        }
                    }
                    state.map(Answer::State).unwrap_or(Answer::Offline)
                }
                Request::Lists => match http(port, "GET", "/api/lists", b"").ok().and_then(|body| parse_lists(&body)) {
                    Some(lists) => Answer::Lists(lists),
                    None => Answer::Failed("lists".into()),
                },
                Request::MapTile(n) => match http(port, "GET", &format!("/api/maptile?n={n}"), b"").ok().and_then(|body| decode_tile(&body)) {
                    Some(pixels) => Answer::Tile(n, pixels),
                    None => Answer::Failed(format!("map tile {n}")),
                },
                Request::Run { slot, ini } => http(port, "POST", &format!("/api/mission?slot={slot}"), ini.as_bytes())
                    .and_then(|_| http(port, "POST", &format!("/api/cmd?do=restart&slot={slot}"), b""))
                    .map(|_| Answer::Done("run"))
                    .unwrap_or_else(Answer::Failed),
                Request::Stop { slot } => {
                    http(port, "POST", &format!("/api/cmd?do=stop&slot={slot}"), b"").map(|_| Answer::Done("stop")).unwrap_or_else(Answer::Failed)
                }
                Request::Teleport { x, y, z, yaw } => {
                    let t = |v: f32| (v * 1000.0).round() as i32;
                    http(port, "POST", &format!("/api/cmd?do=tele&x={}&y={}&z={}&yaw={}", t(x), t(y), t(z), t(yaw)), b"")
                        .map(|_| Answer::Done("teleport"))
                        .unwrap_or_else(Answer::Failed)
                }
            };
            if answers.send(answer).is_err() {
                break;
            }
            wake();
        }
    });
    (to_worker, from_worker)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn decodes_a_tile() {
        // a 256 x 256 DXT1 picture of one colour: c0 = pure red, every index 0
        let mut dds = vec![0u8; 128 + 64 * 64 * 8];
        dds[0..4].copy_from_slice(b"DDS ");
        dds[12..16].copy_from_slice(&256u32.to_le_bytes());
        dds[16..20].copy_from_slice(&256u32.to_le_bytes());
        dds[84..88].copy_from_slice(b"DXT1");
        for block in dds[128..].chunks_mut(8) {
            block[0..2].copy_from_slice(&0xF800u16.to_le_bytes());
        }
        let out = decode_tile(&dds).unwrap();
        assert_eq!(out.len(), TILE * TILE * 4);
        assert_eq!(&out[0..4], &[255, 0, 0, 255]);
        assert!(decode_tile(&dds[..200]).is_none());
        assert!(decode_tile(b"nothing").is_none());
    }

    #[test]
    fn reads_the_lists() {
        let l = parse_lists(br#"{"residents":[{"id":6,"name":"Emily"}],"items":[{"id":1,"name":"Wrench","max":1}],"cars":[{"id":2,"name":"Car"}]}"#).unwrap();
        assert_eq!(l.residents, vec![(6, "Emily".to_string())]);
        assert_eq!(l.items[0].1, "Wrench");
        assert_eq!(l.cars[0].0, 2);
    }

    #[test]
    fn reads_the_state() {
        let body = br#"{"version":"1.0.0","inGame":1,"free":1,"x":1203400,"y":12000,"z":-884200,"yaw":3100,"zone":0,"hour":14,"minute":5,"slot":9,"running":1,"step":2,"steps":3,"lang":0,"state":"step 2 of 3"}"#;
        let s = parse_state(body).unwrap();
        assert!(s.in_game && s.running);
        assert_eq!((s.x, s.z, s.hour, s.step), (1203.4, -884.2, 14, 2));
        assert_eq!(s.state, "step 2 of 3");
        assert!(parse_state(b"not json").is_none());
    }
}
