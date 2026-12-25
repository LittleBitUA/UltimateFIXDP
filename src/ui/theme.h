// The colours of everything the mod draws: the F10 menu and its pages, the start card, the notice box and the performance
// panels. The menu lies over the living game, so its ground is a darkening and not a box: near black, white text, the chosen
// row in solid white with black text, and one red for what is on and for the one main button of a page.
#pragma once
#include "../base.h"

namespace ufx {
namespace ui {
namespace theme {

// Surfaces, darkest first.
constexpr u32 kBg = 0xFF08080A;        // the ground: the darkening over the game, the cards
constexpr u32 kPanel = 0xFF08080A;     // small panels over the game (the FPS panel, the camera's keys)
constexpr u32 kRaised = 0xFF151518;    // the notice, the question, the start card
constexpr u32 kTile = 0xFF222227;      // a tile without a picture
constexpr u32 kSelected = kTile;
constexpr u32 kButton = 0xFF2A2A2F;    // a quiet button
constexpr u32 kHover = kButton;
constexpr u32 kInput = 0xFF111114;     // a text field
constexpr u32 kCap = 0xFF3A3A3F;       // a key in the hints
constexpr u32 kLight = 0xFFF4F4F2;     // the chosen row, a focused button, the light button
constexpr u32 kWell = 0x12FFFFFF;      // a row or a card that is not chosen
// Lines.
constexpr u32 kHair = 0x2AFFFFFF;      // hairlines over the game
constexpr u32 kLine = 0xFF2A2A2F;
constexpr u32 kLine2 = 0xFF3A3A3F;     // borders of the notice and the start card
constexpr u32 kInputLine = 0xFF6A6A70;
constexpr u32 kTrack = 0x42FFFFFF;     // a slider's track; on the chosen row kTrackLight
constexpr u32 kTrackLight = 0xFFBDBDBF;
constexpr u32 kOff = 0xFF56565C;       // a switch that is off; on the chosen row kOffLight
constexpr u32 kOffLight = 0xFF7C7C82;
// Text.
constexpr u32 kWhite = 0xFFFFFFFF;
constexpr u32 kText = 0xFFF4F4F2;
constexpr u32 kMuted = 0xFFC2C2C6;     // descriptions, second lines
constexpr u32 kFaint = 0xFF9C9CA2;     // the tabs that are not open, side notes
constexpr u32 kValueOff = 0xFFB4B4B8;  // the word beside a switch that is off
constexpr u32 kHintText = 0xFFDADADC;  // what a key does, the line on a tile
constexpr u32 kFactName = 0xFFA9A9AE;  // the small names over the facts of a card
constexpr u32 kInk = 0xFF0B0B0C;       // text on white and amber
constexpr u32 kInkMuted = 0xFF4A4A50;  // a second line on white
// The one accent.
constexpr u32 kAccent = 0xFFC8203A;    // a switch that is on, the main button
constexpr u32 kAccentHi = 0xFFDA2F4A;  // the same, focused
constexpr u32 kAccentText = 0xFFE5405A;  // the line under the open section, the dot of a changed setting, red text (5.0:1)
// Status, kept for what they say and nothing else.
constexpr u32 kWarn = 0xFFF2B84B;      // amber: what waits for a restart, the mark of a warning notice
constexpr u32 kError = 0xFFFF8A80;     // coral: only failures (also the mark of a notice that reports one)

// The same colour with another alpha byte (0..255).
constexpr u32 Alpha(u32 argb, u32 alpha) { return (argb & 0x00FFFFFFu) | (alpha << 24); }

}  // namespace theme
}  // namespace ui
}  // namespace ufx
