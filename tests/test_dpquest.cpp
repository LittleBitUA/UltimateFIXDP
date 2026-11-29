// The reader of .dpquest files (src/dpquest.h): a file of DPQuest Studio, broken and hostile files. Part of `make test`.
#include "dpquest.h"

#include <cstdio>
#include <cstring>
#include <string>

using namespace ufx;

static int g_failed = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAILED line %d: %s\n", __LINE__, #c); ++g_failed; } } while (0)

static bool Parse(const std::string& text, Mission& m) {
    std::memset(&m, 0, sizeof m);
    for (MissionStep& s : m.steps) s.resident = 6, s.radius = 15, s.zone = -1, s.setHour = -1, s.giveCount = 1;
    return DpquestParse(text.data(), text.size(), m);
}
static bool Same(const wchar_t* a, const wchar_t* b) { return std::wcscmp(a, b) == 0; }

int main() {
    static Mission m;
    const std::string good =
        "\xEF\xBB\xBF{\"format\":\"dpquest\",\"version\":1,\"name\":\"\xD0\x9F\xD0\xB8\xD1\x80\xD1\x96\xD0\xB3\",\"author\":\"A\",\"banner\":\"B\",\"end_text\":\"line one\\nline two\","
        "\"future\":{\"deep\":[1,2,{\"x\":null}],\"t\":true},"
        "\"steps\":[{\"kind\":\"talk\",\"title\":\"T\\u0456\",\"resident\":12,\"character_at\":{\"x\":1203.4,\"y\":12.0,\"z\":-884.25,\"yaw\":3.1},"
        "\"question\":\"Q?\",\"yes\":\"Y\",\"no\":\"N\",\"next_yes\":0,\"next_no\":-1,\"give_item\":86,\"give_count\":2,\"money\":500,\"node\":[10,20]},"
        "{\"kind\":\"reach\",\"target\":{\"x\":-10.5,\"y\":1,\"z\":2e2,\"yaw\":0},\"radius\":20,\"zone\":-1,\"character_at\":null,"
        "\"teleport\":{\"x\":1,\"y\":2,\"z\":3,\"yaw\":0.5},\"set_hour\":19,\"weather\":3,\"car\":4,\"car_place\":2,\"car_at\":{\"x\":7,\"y\":8,\"z\":9,\"yaw\":1}},"
        "{\"kind\":\"wait\",\"hour\":21},{\"kind\":\"line\",\"line\":\"bye\",\"motion_set\":2,\"motion\":17}]}";
    CHECK(Parse(good, m));
    CHECK(m.stepCount == 4);
    CHECK(Same(m.name, L"\x41F\x438\x440\x456\x433"));
    CHECK(Same(m.endText, L"line one line two"));  // one line always
    CHECK(m.steps[0].kind == 0 && m.steps[0].resident == 12 && m.steps[0].placed == 1);
    CHECK(m.steps[0].x == 1203400 && m.steps[0].y == 12000 && m.steps[0].z == -884250 && m.steps[0].yaw == 3100);
    CHECK(Same(m.steps[0].title, L"T\x456") && Same(m.steps[0].question, L"Q?") && Same(m.steps[0].yes, L"Y"));
    CHECK(m.steps[0].nextNo == -1 && m.steps[0].giveItem == 86 && m.steps[0].giveCount == 2 && m.steps[0].money == 500);
    CHECK(m.steps[1].kind == 2 && m.steps[1].x == -10500 && m.steps[1].y == 1000 && m.steps[1].z == 200000 && m.steps[1].placed == 0);
    CHECK(m.steps[1].radius == 20 && m.steps[1].teleport == 1 && m.steps[1].tx == 1000 && m.steps[1].tyaw == 500);
    CHECK(m.steps[1].setHour == 19 && m.steps[1].weather == 3 && m.steps[1].car == 4 && m.steps[1].carPlace == 2 && m.steps[1].carZ == 9000);
    CHECK(m.steps[2].kind == 3 && m.steps[2].hour == 21);
    CHECK(m.steps[3].kind == 1 && m.steps[3].motionSet == 2 && m.steps[3].motion == 17 && Same(m.steps[3].line, L"bye"));

    // not a quest, another version, broken
    CHECK(!Parse("", m));
    CHECK(!Parse("{}", m));
    CHECK(!Parse("{\"format\":\"dpquest\",\"version\":2,\"steps\":[]}", m));
    CHECK(!Parse("{\"format\":\"other\",\"version\":1}", m));
    CHECK(!Parse("{\"format\":\"dpquest\",\"version\":1,\"steps\":[{\"kind\":\"talk\"", m));
    CHECK(!Parse("{\"format\":\"dpquest\",\"version\":1,\"name\":\"unclosed", m));
    CHECK(!Parse("[1,2,3]", m));
    CHECK(Parse("{\"format\":\"dpquest\",\"version\":1}", m) && m.stepCount == 0);

    // every cut of a good file is refused or read, never a crash (run under the sanitizers when there are any)
    for (size_t n = 0; n < good.size(); ++n) Parse(good.substr(0, n), m);

    // more steps than the runner holds: the rest is dropped
    std::string many = "{\"format\":\"dpquest\",\"version\":1,\"steps\":[";
    for (int i = 0; i < 40; ++i) many += std::string(i ? "," : "") + "{\"kind\":\"wait\",\"hour\":" + std::to_string(i % 24) + "}";
    many += "]}";
    CHECK(Parse(many, m) && m.stepCount == kMissionSteps && m.steps[15].hour == 15);

    // texts longer than their fields are cut, with the ending zero in place
    const std::string longText = "{\"format\":\"dpquest\",\"version\":1,\"name\":\"" + std::string(5000, 'x') + "\",\"steps\":[{\"yes\":\"" + std::string(900, 'y') + "\"}]}";
    CHECK(Parse(longText, m) && std::wcslen(m.name) == 63 && std::wcslen(m.steps[0].yes) == 39);

    // nesting without an end, huge numbers
    CHECK(!Parse("{\"format\":\"dpquest\",\"version\":1,\"a\":" + std::string(5000, '[') + "}", m));
    CHECK(Parse("{\"format\":\"dpquest\",\"version\":1,\"steps\":[{\"radius\":1e400,\"hour\":-99999999999999999999,\"money\":1e-400}]}", m));

    if (g_failed) return 1;
    std::printf("test_dpquest: ok\n");
    return 0;
}
