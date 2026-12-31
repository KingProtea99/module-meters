#pragma once

#include "mealkit/core/Reflect.h"

// Meters (docs/index.md): bars such as stamina, hunger or mana that drain or refill by themselves and are spent by actions.
// The meters are the Book (from the .meter files, not state). The state (Levels) is integers only, so it hashes, snapshots and
// rolls back like any other field. A value is kept in thousandths of a point times the tick rate, so a rate per second stays
// exact at any tick rate.
namespace meters {

using mealkit::i32;
using mealkit::u32;
using mealkit::u64;
using mealkit::u8;

inline constexpr u32 kMaxMeters = 8;
inline constexpr u32 kMaxPoints = 1000000u;
inline constexpr u32 kNone = 0xFFFFFFFFu;

// Points are given in thousandths ("milli"): 1500 is 1.5
struct Meter {
    u32 max = 100000;
    u32 start = 100000;
    i32 change = 0;    // per second; below 0 it drains
    u32 low = 0;       // at or below this it counts as low (0: never)
    u32 delay = 0;     // ticks after a spend before it refills
    u32 slow = 1000;   // movement speed while empty, in thousandths
};

struct Book {
    Meter meter[kMaxMeters];
    u32 meters = 0;
};

MEALKIT_STRUCT(Levels) {
    MEALKIT_ARRAY(u64, kMaxMeters, value, "Values (thousandths x tick rate)");
    MEALKIT_ARRAY(u32, kMaxMeters, wait, "Ticks until it refills");
};

// What happened, one bit per meter
struct Changes {
    u32 low = 0;
    u32 empty = 0;
    u32 full = 0;
};

inline u64 units(u32 milli) { return static_cast<u64>(milli) * mealkit::reflect::tickRate(); }

// Points in thousandths
inline u32 milli(const Levels& l, u32 meter) {
    return meter < kMaxMeters ? static_cast<u32>(l.value[meter] / mealkit::reflect::tickRate()) : 0u;
}

inline void reset(Levels& l, const Book& book) {
    l = {};
    for (u32 i = 0; i < book.meters; ++i) l.value[i] = units(book.meter[i].start);
}

// Sets a value (kept between 0 and max) and notes what it crossed
inline void put(Levels& l, const Book& book, u32 i, u64 value, Changes& changes) {
    const Meter& m = book.meter[i];
    const u64 max = units(m.max), was = l.value[i];
    if (value > max) value = max;
    l.value[i] = value;
    if (m.low && was > units(m.low) && value <= units(m.low)) changes.low |= 1u << i;
    if (was && !value) changes.empty |= 1u << i;
    if (was < max && value == max) changes.full |= 1u << i;
}

inline bool add(Levels& l, const Book& book, u32 i, u32 amount, Changes& changes) {
    if (i >= book.meters || !amount) return false;
    const u64 was = l.value[i];
    put(l, book, i, was + units(amount), changes);
    return l.value[i] != was;
}

// Takes the whole amount or nothing, and holds the refill back for the meter's delay
inline bool spend(Levels& l, const Book& book, u32 i, u32 amount, Changes& changes) {
    if (i >= book.meters || !amount || l.value[i] < units(amount)) return false;
    put(l, book, i, l.value[i] - units(amount), changes);
    l.wait[i] = book.meter[i].delay;
    return true;
}

// Once per tick
inline Changes step(Levels& l, const Book& book) {
    Changes changes;
    for (u32 i = 0; i < book.meters; ++i) {
        const i32 change = book.meter[i].change;
        if (change > 0) {
            if (l.wait[i]) --l.wait[i];
            else put(l, book, i, l.value[i] + static_cast<u64>(change), changes);
        } else if (change < 0) {
            const u64 loss = static_cast<u64>(-static_cast<mealkit::i64>(change));
            put(l, book, i, l.value[i] > loss ? l.value[i] - loss : 0, changes);
        }
    }
    return changes;
}

// Movement speed multiplier in thousandths: the slowest of the empty meters
inline u32 speed(const Levels& l, const Book& book) {
    u32 out = 1000;
    for (u32 i = 0; i < book.meters; ++i)
        if (!l.value[i] && book.meter[i].slow < out) out = book.meter[i].slow;
    return out;
}

} // namespace meters
