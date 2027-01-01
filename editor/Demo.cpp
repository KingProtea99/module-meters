// A runner with stamina, hunger and mana: spend them, eat, and slow down when empty.
#include "meters/sim/Meters.h"

#include "mealkit/editor/ModuleDemo.h"

namespace {

using mealkit::u32;
using namespace meters;

enum Which : u32 { kStamina, kHunger, kMana };
constexpr const char* kTitles[] = {"Stamina", "Hunger", "Mana"};
constexpr ImU32 kColors[] = {IM_COL32(110, 200, 110, 255), IM_COL32(226, 156, 70, 255), IM_COL32(90, 140, 240, 255)};

Book demoBook() {
    Book book;
    book.meters = 3;
    book.meter[kStamina] = {100000, 100000, 15000, 25000, mealkit::reflect::tickRate(), 400};
    book.meter[kHunger] = {100000, 60000, -6000, 25000, 0, 500};
    book.meter[kMana] = {100000, 100000, 8000, 0, 0, 1000};
    return book;
}

} // namespace

MEALKIT_MODULE_DEMO(meters_demo, "meters", "Spend stamina and mana, and eat before hunger runs out") {
    static mealkit::editor::ModuleDemo demo = mealkit::editor::ModuleDemo::atGameRate();
    static Book book;
    static Levels levels;
    static float x = 0.0f;

    const u32 steps = demo.begin(window, "Bars that drain, refill and slow you down when empty: stamina, hunger, mana and the like.");
    if (demo.restarted()) {
        book = demoBook();
        reset(levels, book);
        x = 0.0f;
    }
    const auto tell = [&](const Changes& c) {
        for (u32 i = 0; i < book.meters; ++i) {
            if (c.empty & (1u << i)) demo.event("%s is empty", kTitles[i]);
            else if (c.low & (1u << i)) demo.event("%s is low", kTitles[i]);
        }
    };
    for (u32 i = 0; i < steps; ++i) {
        demo.nextTick();
        tell(step(levels, book));
        x += static_cast<float>(speed(levels, book)) / 1000.0f * 140.0f / static_cast<float>(mealkit::reflect::tickRate());
    }

    demo.beginMain();
    demo.section("The runner");
    const auto c = demo.canvas("##track", 0.0f, ImGui::GetFontSize() * 6.0f);
    const float w = c.size.x, h = c.size.y;
    if (x > w) x -= w;
    c.draw->AddLine(c(0, h * 0.75f), c(w, h * 0.75f), demo.solid(), 2.0f);
    c.draw->AddCircleFilled(c(x, h * 0.75f - 14.0f), 13.0f, ImGui::GetColorU32(mkkit::accent()));
    demo.endCanvas(c);
    char words[64];
    std::snprintf(words, sizeof(words), "Running at %u%% speed", speed(levels, book) / 10);
    ImGui::TextUnformatted(words);
    demo.section("Meters");
    for (u32 i = 0; i < book.meters; ++i) {
        const u32 value = milli(levels, i);
        std::snprintf(words, sizeof(words), "%s  %u", kTitles[i], value / 1000);
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kColors[i]);
        ImGui::ProgressBar(static_cast<float>(value) / static_cast<float>(book.meter[i].max), ImVec2(-FLT_MIN, ImGui::GetFontSize() * 1.6f), words);
        ImGui::PopStyleColor();
    }
    demo.endMain();

    demo.beginSide();
    demo.section("Do something");
    Changes changes;
    if (demo.button("Dash (35 stamina)", -FLT_MIN)) {
        if (spend(levels, book, kStamina, 35000, changes)) x += 90.0f, demo.event("dashed");
        else demo.event("too tired to dash");
    }
    if (demo.button("Cast a spell (40 mana)", -FLT_MIN)) demo.event(spend(levels, book, kMana, 40000, changes) ? "spell cast" : "not enough mana");
    if (demo.button("Eat (+50 hunger)", -FLT_MIN) && add(levels, book, kHunger, 50000, changes)) demo.event("ate a meal");
    tell(changes);
    demo.endSide();

    demo.lookFor({{"Dash three times", "The third is refused, and stamina waits a second before it refills."},
                  {"Don't eat", "Hunger runs out and the runner slows down."}});
    demo.events();
    demo.code("meters::Changes changes = meters::step(slot.meters, book);         // every tick\n"
              "speed = speed * meters::speed(slot.meters, book) / 1000;");
}
