# Making a mod for UltimateFIXDP

A mod is a folder in `UltimateFix\mods\`. It holds **game data only**: pictures, the game's own formats, texts. Programs,
libraries, scripts and archives are never used, and an update that contains any of them is not installed at all.

## What can be inside

| What | Where |
| --- | --- |
| `mod.ini` | name, author, version, description, repository |
| `cover.png` (or `.jpg`) | the picture on the mods page, 16:9 or square |
| `textures\<hash>.dds` / `.png` | texture replacements |
| `text\mes_all.json`, `text\*.txt` | translation of the game's text |
| `textfix\*.txt` | corrections of the game's own text. Two lines each: `0x1234 ? the original line` and `0x1234 = the corrected line`; used only while the game still has exactly the original line, so a translation is never overwritten. Does not make the mod the source of a translation |
| `quests\*.dpquest` | quests made in DPQuest Studio (data only: texts and numbers). They appear in F10 → Tools → quest editor as slots 10 and up |
| game files by name | `.xpc .xmd .xam .xca .xnv .dsb .mes .nod .pkg .xwb .xsb .xgs .wav .ogg .wmv` |
| `description.txt`, `readme.txt`, `*.md`, `*.json` | texts |

Pictures may also be `.bmp`. Nothing else is accepted.

## A description in two languages

`Description=` is shown to everyone. `Description_uk=` and `Description_en=` are shown in the Ukrainian and English menu
(a community translation of the menu shows the English one). `\n` starts a new line.

## Updates from GitHub

Add your repository to `mod.ini`:

```ini
Name=My texture pack
Author=Me
Version=1.3
GitHub=owner/repository
```

Then publish a **release** with a tag (`1.4` or `v1.4`) and attach one `.zip` with the mod's files. The zip may have the
files at its top or inside a single folder. When the tag is newer than the installed version, the mods page says so, and the
player decides whether to download it.

The whole archive is checked before anything is installed: every name, every path, the first bytes and the checksum of every
file. One file that does not belong refuses the whole archive. The previous version is moved to `UltimateFix\mods_backup\`.

Limits: 256 MB for the archive, 128 MB for one file.

The repository a mod was installed from is remembered, so a new release cannot point the updates somewhere else.
