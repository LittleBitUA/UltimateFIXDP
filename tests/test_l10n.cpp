// src/l10n.h on the host: reading a translation file, exact and template lookups, files that are broken or hostile, and the
// two shipped files lang/en.json and lang/uk.json.
#include "l10n.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

static int g_failed = 0;
#define CHECK(x)                                        \
    do {                                                \
        if (!(x)) {                                     \
            printf("FAIL line %d: %s\n", __LINE__, #x); \
            ++g_failed;                                 \
        }                                               \
    } while (0)

struct File {
    l10n::Table* table;
    wchar_t* pool;
    int line;
};

static File Load(const char* data, size_t size) {
    File f;
    f.table = (l10n::Table*)calloc(1, sizeof(l10n::Table));
    f.pool = (wchar_t*)calloc(size + 2, sizeof(wchar_t));
    f.line = l10n::Parse(*f.table, data, size, f.pool, size + 2);
    return f;
}
static File Load(const char* text) { return Load(text, strlen(text)); }

static bool Is(const File& f, const wchar_t* in, const wchar_t* expected) {
    wchar_t out[600];
    const bool known = l10n::Translate(*f.table, in, out, 600);
    if (!expected) return !known;
    if (known && wcscmp(out, expected) == 0) return true;
    printf("  \"%ls\" gave \"%ls\"\n", in, known ? out : L"(nothing)");
    return false;
}

static void Shipped(const char* path) {
    FILE* in = fopen(path, "rb");
    CHECK(in);
    if (!in) return;
    static char data[1u << 20];
    const size_t size = fread(data, 1, sizeof(data), in);
    fclose(in);
    CHECK(size < sizeof(data));
    File f = Load(data, size);
    CHECK(f.line == 0);
    CHECK(f.table->count > 900 && f.table->count < l10n::kMaxEntries);
    CHECK(f.table->name);
    printf("%s: %d lines, %d of them templates\n", path, f.table->count, f.table->templateCount);
}

int main() {
    File f = Load(
        "\xEF\xBB\xBF{\n"
        "  \"_name\": \"\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E\",\n"
        "  \"Borderless window\": \"\xE6\x9E\xA0\",\n"
        "  \"Off\": \"Aus\",\n"
        "  \"Default: %s  \\u00b7  \": \"Standard: %s  \\u00b7  \",\n"
        "  \"Default: %s\": \"Standard: %s\",\n"
        "  \"now: %s\": \"jetzt: %s\",\n"
        "  \"version %S\": \"Version %s\",\n"
        "  \"%d.%02d ms\": \"%d,%d ms\",\n"
        "  \"Waits for a restart (now: %s).\": \"Neustart (jetzt: %s).\",\n"
        "  \"Two\\nlines \\\"quoted\\\"\": \"Zwei\\nZeilen\",\n"
        "  \"Borderless window\": \"second one loses\"\n"
        "}\n");
    CHECK(f.line == 0);
    CHECK(f.table->name && f.table->name[0] == 0x65E5);
    CHECK(Is(f, L"Borderless window", L"\x67A0"));
    CHECK(Is(f, L"Borderless windows", nullptr));
    CHECK(Is(f, L"Two\nlines \"quoted\"", L"Zwei\nZeilen"));
    CHECK(Is(f, L"Default: 80", L"Standard: 80"));
    CHECK(Is(f, L"Default: Off", L"Standard: Aus"));  // a value that is a word of its own
    CHECK(Is(f, L"version 1.0.0", L"Version 1.0.0"));
    CHECK(Is(f, L"16.60 ms", L"16,60 ms"));
    CHECK(Is(f, L"Waits for a restart (now: 4K).", L"Neustart (jetzt: 4K)."));
    CHECK(Is(f, L"Default: Off  \x00B7  now: 80", L"Standard: Aus  \x00B7  jetzt: 80"));  // joined parts
    CHECK(Is(f, L"something else", nullptr));
    CHECK(Is(f, L"", nullptr));

    // a hostile file: its conversions are never given to printf
    File bad = Load("{\"Money: %d\": \"%s%s%s%s%n%999999d\", \"Name: %s\": \"%s %s %s\"}");
    CHECK(bad.line == 0);
    wchar_t out[64];
    CHECK(l10n::Translate(*bad.table, L"Money: 100", out, 64));
    CHECK(wcsncmp(out, L"100%n", 5) == 0 || out[0] == L'1');
    CHECK(Is(bad, L"Name: York", L"York  "));
    // a small buffer is not overrun
    wchar_t small[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    File big = Load("{\"Name: %s\": \"a very long translation of the name %s\"}");
    CHECK(l10n::Translate(*big.table, L"Name: York", small, 6));
    CHECK(wcslen(small) == 5 && small[6] == 0 && small[7] == 0);

    // broken files keep what was read and name the line
    CHECK(Load("{\n\"a b c\": \"x\",\nnonsense\n}").line == 3);
    CHECK(Load("{\n\"a b c\": \"x\",\nnonsense\n}").table->count == 1);
    CHECK(Load("not json").line == 1);
    CHECK(Load("{\"unterminated").line != 0);
    CHECK(Load("{}").line == 0);

    // a string longer than a translation may be
    static char huge[l10n::kMaxText * 2 + 64];
    strcpy(huge, "{\"k\": \"");
    const size_t at = strlen(huge);
    memset(huge + at, 'x', l10n::kMaxText + 10);
    strcpy(huge + at + l10n::kMaxText + 10, "\"}");
    CHECK(Load(huge).line != 0);

    CHECK(l10n::CanBreakBetween(0x65E5, 0x672C));
    CHECK(!l10n::CanBreakBetween(0x65E5, 0x3002));  // not before a full stop
    CHECK(!l10n::CanBreakBetween(L'a', L'b'));
    CHECK(l10n::TemplateLiterals(L"%d") == 0);
    CHECK(l10n::TemplateLiterals(L"20 % darker than the console") == 0);

    Shipped("lang/en.json");
    Shipped("lang/uk.json");

    if (g_failed) printf("l10n: %d checks FAILED\n", g_failed);
    else printf("l10n: all checks passed\n");
    return g_failed != 0;
}
