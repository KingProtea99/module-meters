#pragma once

#include "meters/sim/MeterSystem.h"

#include <string>

// View model for the bars (assets/ui/meter_bars.ui). Fill it every frame with fill().
namespace meters {

MEALKIT_STRUCT(BarVm) {
    MEALKIT_FIELD(std::string, title, {}, "Meter");
    MEALKIT_FIELD(std::string, amount, {}, "\"40 / 100\"");
    MEALKIT_FIELD(mealkit::f32, ratio, 0.0f, "0..1");
    MEALKIT_FIELD(bool, low, false, "At or below its low mark, or empty");
};

MEALKIT_VIEWMODEL(BarsVm) {
    MEALKIT_FIELD(bool, open, false, "The bars are shown");
    MEALKIT_LIST(BarVm, bars, kMaxMeters, "Meters");
};

// The strings file line of a key when there is one, otherwise the text itself. `strings` has has(key) and get(key).
template <class Strings>
inline std::string textOf(const Strings& strings, const std::string& key) {
    if (strings.has(key)) return std::string(strings.get(key));
    return key;
}

// Whole points, rounded up, so a bar reads 0 only when it is empty
inline u32 shown(u32 milli) { return (milli + 999) / 1000; }

template <class Strings>
inline void fill(BarsVm& vm, const Levels& levels, const Files& files, const Strings& strings) {
    vm.barsCount = 0;
    for (u32 i = 0; i < files.book.meters; ++i) {
        const Meter& m = files.book.meter[i];
        const u32 value = milli(levels, i);
        BarVm& bar = vm.bars[vm.barsCount++];
        bar.title = textOf(strings, files.titles[i]);
        bar.amount = std::to_string(shown(value)) + " / " + std::to_string(shown(m.max));
        bar.ratio = static_cast<mealkit::f32>(value) / static_cast<mealkit::f32>(m.max);
        bar.low = !value || value <= m.low;
    }
}

} // namespace meters
