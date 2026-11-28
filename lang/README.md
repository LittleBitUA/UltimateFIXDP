# Translations of the mod's menu

The F10 menu, the notices and the panels of UltimateFIXDP are in Ukrainian and English. You can add your own language.
This is about the mod's interface only, not the game's text.

## Make one

1. Copy `en.json` and name it by your language code: `ja.json`, `de.json`, `fr.json`, `zh-CN.json` (12 characters at most).
2. Change `"_name"` to the name of your language, then the text on the **right** of each line. Leave the left side alone: it
   is how the mod finds the line.

   ```json
   "Borderless window": "ボーダーレスウィンドウ",
   ```

3. Keep `%s`, `%d` and the like: the mod puts a value there. Keep them in the same order. Keep `{A}`, `{B}`, `{LB}` too: they
   become button icons.
4. Delete the lines you have not translated, or leave them: a missing or unchanged line shows in English.
5. Save as UTF-8.

## Try it

Put the file into `UltimateFix\lang\` in the game folder. Open the menu (F10): a third language button appears at the bottom
left; click it. The file is read again every time the menu opens, so you can edit it while the game runs.
`UltimateFix\ufx.log` says how many lines were read and the number of a line it did not understand.

`uk.json` shows the Ukrainian text of each line, if it helps. The mod's own Ukrainian and English are built in: editing
`en.json` or `uk.json` does not change them.

## Share it

Open a pull request that adds your file to this folder. Once we have approved a translation, it ships with the mod.

## Limits

- Right-to-left scripts (Arabic, Hebrew) are not supported yet.
- The letters come from the fonts installed on the system. Japanese, Chinese and Korean have not been checked in the game,
  neither on Windows nor on Proton: please report what you see.
- A translation much longer than the English may be cut with "…".
