# DPQuest Studio

A quest editor for UltimateFIXDP: blocks on a canvas, the links between them, a step's properties, and the running game
beside it. It saves `.dpquest` files (JSON, data only) and sends a quest to the game to run it.

Build, from this folder (the release zip carries the result as `UltimateFix\studio\DPQuestStudio.exe`):

```sh
CARGO_ENCODED_RUSTFLAGS="--remap-path-prefix=$HOME=/build$(printf '\037')--remap-path-prefix=$PWD=/studio" \
  cargo build --release --target x86_64-pc-windows-gnu
```

The two flags keep the folder names of the build machine out of the program: the compiler embeds the path of every source
file in its error locations, the libraries' under the home folder included. (The encoded form is used because a path may
hold a space.) `cargo test` checks the file formats.

The game side is the small HTTP interface of `src/modules/editor_server.cpp` on 127.0.0.1, ports 47800 to 47809; the
program looks for it by itself. A quest from the studio runs in the mod's quest slot 9.
