// Which graphics preset to suggest on the home page, from the name of the video card and the width of the monitor.
// A suggestion only: nothing is changed until the player presses Apply. No Windows headers: tests/test_recommend.cpp.
#pragma once

namespace recommend {

inline bool Has(const char* text, const char* word) {  // ASCII, any case
    for (; *text; ++text) {
        int i = 0;
        while (word[i] && text[i] && ((text[i] >= 'A' && text[i] <= 'Z') ? text[i] + 32 : text[i]) == word[i]) ++i;
        if (!word[i]) return true;
    }
    return false;
}

// 0 light, 1 balanced, 2 quality; -1 = the card is not recognised, nothing to suggest.
inline int Preset(const char* card, int monitorWidth) {
    // the Steam Deck: a small screen, a modest chip
    if (Has(card, "vangogh") || Has(card, "custom gpu 0405") || Has(card, "custom gpu 0932")) return 1;
    // graphics built into the processor
    if (Has(card, "intel") && !Has(card, "arc")) return 0;
    if ((Has(card, "radeon graphics") || Has(card, "radeon(tm) graphics") || Has(card, "vega")) && !Has(card, " rx ")) return 0;
    if (Has(card, "geforce gt ") || Has(card, "geforce mx")) return 0;
    // recent cards: the game is from 2010, they carry twice the resolution at 1080p
    if (Has(card, "rtx") || Has(card, "rx 6") || Has(card, "rx 7") || Has(card, "rx 9") || Has(card, "intel(r) arc") || Has(card, "intel arc"))
        return monitorWidth <= 1920 ? 2 : 1;
    if (Has(card, "gtx") || Has(card, "rx 4") || Has(card, "rx 5") || Has(card, "radeon r9")) return 1;
    return -1;
}

}  // namespace recommend
