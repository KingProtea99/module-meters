// Meters module tests: draining, spending and the refill delay, events, loading and its problems, the registered system, the bars.
#include "meters/sim/MeterSystem.h"
#include "meters/view/MetersView.h"

#include "mealkit/core/Composition.h"
#include "mealkit/core/Hash.h"
#include "mealkit/platform/Paths.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <type_traits>

static int g_failed = 0;
#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            std::printf("%s(%d): FAIL %s\n", __FILE__, __LINE__, #x);                                                  \
            ++g_failed;                                                                                                \
        }                                                                                                              \
    } while (0)

using namespace meters;
using mealkit::f32;
namespace sys = mealkit::systems;

static_assert(std::is_trivially_copyable_v<Levels> && !mealkit::reflect::hasStringField<Levels>());

struct NoStrings {
    bool has(const std::string&) const { return false; }
    std::string get(const std::string&) const { return {}; }
};

static bool mentions(const std::vector<std::string>& errors, const char* text) {
    for (const std::string& e : errors)
        if (e.find(text) != std::string::npos) return true;
    return false;
}

static void rules(const std::string& moduleFolder) {
    std::ifstream in(moduleFolder + "/docs/examples/hero.meter", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    Files files;
    sys::FileNames names;
    std::vector<std::string> errors;
    CHECK(read(files, {{"meter/hero.meter", text.str()}}, names, errors) && errors.empty() && files.book.meters == 3);
    const u32 rate = mealkit::reflect::tickRate();
    CHECK(files.book.meter[0].delay == rate && files.book.meter[1].change == -500 && files.book.meter[2].start == 0);

    Levels l;
    reset(l, files.book);
    Changes c;
    CHECK(spend(l, files.book, 0, 80000, c) && c.low == 1 && !c.empty && !spend(l, files.book, 0, 30000, c) && milli(l, 0) == 20000);
    // Nothing comes back during the delay, then 15 points a second
    for (u32 i = 0; i < rate; ++i) step(l, files.book);
    CHECK(milli(l, 0) == 20000);
    for (u32 i = 0; i < rate; ++i) step(l, files.book);
    CHECK(milli(l, 0) == 35000 && milli(l, 1) == 99000 && milli(l, 2) == 4000);
    // A drain of half a point a second is exact; hunger runs low, then empty, once each, and slows
    reset(l, files.book);
    u32 low = 0, empty = 0, full = 0;
    for (u32 i = 0; i < rate * 210; ++i) {
        const Changes s = step(l, files.book);
        low += (s.low >> 1) & 1;
        empty += (s.empty >> 1) & 1;
        full += (s.full >> 2) & 1;
    }
    CHECK(low == 1 && empty == 1 && full == 1 && milli(l, 1) == 0 && speed(l, files.book) == 600);
    c = {};
    CHECK(add(l, files.book, 1, 5000, c) && speed(l, files.book) == 1000 && add(l, files.book, 1, 1000000, c) && c.full == 2 &&
          !add(l, files.book, 1, 1, c) && !add(l, files.book, 9, 1, c) && !spend(l, files.book, 9, 1, c));

    BarsVm vm;
    reset(l, files.book);
    fill(vm, l, files, NoStrings{});
    CHECK(vm.barsCount == 3 && vm.bars[0].amount == "100 / 100" && vm.bars[0].ratio == 1.0f && !vm.bars[0].low && vm.bars[2].low);
    CHECK(shown(1) == 1 && shown(0) == 0);
}

static void loading() {
    Files files;
    sys::FileNames names;
    std::vector<std::string> errors;
    const char* bad = "@format meter 1\nmeter a\n  max 0\n  change x\n  slow 2\nmeter b\n  max 5\n  start 9\n  low 1.2345\n";
    CHECK(!read(files, {{"meter/bad.meter", bad}}, names, errors) && files.book.meters == 0);
    CHECK(mentions(errors, "can't read 'max 0'") && mentions(errors, "can't read 'change x'") && mentions(errors, "can't read 'slow 2'"));
    CHECK(mentions(errors, "starts above its max") && mentions(errors, "can't read 'low 1.2345'"));
}

static void composed() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "mealkit_meters_tests";
    fs::remove_all(dir);
    fs::create_directories(dir / "assets/meter");
    std::ofstream(dir / "assets/meter/a.meter", std::ios::binary) << "@format meter 1\nmeter breath\n  max 10\n  slow 0.5\n";
    const std::string before = mealkit::projectRoot();
    mealkit::setProjectRoot(dir.string());

    sys::Composition composition;
    std::vector<std::string> errors;
    CHECK(sys::parseComposition("@format compose 1\nkind Pawn\n  use meters\norder\n  meters\n", "game.compose", composition, errors));
    sys::Runner runner;
    sys::ComponentStore parts;
    CHECK(runner.setup(composition, {"Pawn"}, parts, errors));
    for (const std::string& e : errors) std::printf("%s\n", e.c_str());
    struct Id {
        u32 slot, generation;
    };
    runner.place(parts, "Pawn", 0, 1);
    const auto act = [&](const char* action, f32 amount) { return runner.act(parts, "Pawn", Id{0, 1}, "meters", action, amount, 1, "breath"); };
    const Meters* m = metersOf(parts);
    runner.clearEvents();
    CHECK(m && parts.value("Pawn", 0, "speed", 1.0f) == 1.0f && act("spend", 10.0f) && !act("spend", 0.5f) && !act("spend", -1.0f));
    CHECK(runner.events().size() == 2 && std::strcmp(runner.events()[0].event.name, "breath") == 0);
    CHECK(std::fabs(parts.value("Pawn", 0, "speed", 1.0f) - 0.5f) < 0.001f && act("add", 2.5f) && milli(m->levels, 0) == 2500 && m->speed == 1000);

    mealkit::setProjectRoot(before);
    fs::remove_all(dir);
}

int main() {
    rules(METERS_MODULE_DIR);
    loading();
    composed();
    if (g_failed) {
        std::printf("%d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("meters tests passed\n");
    return 0;
}
