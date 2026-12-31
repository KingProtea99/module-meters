#pragma once

#include "meters/sim/Meters.h"

#include "mealkit/core/Composition.h"

#include <string>
#include <string_view>
#include <vector>

// The registered system (sim/MeterSystem.cpp, docs/index.md "Designer surface"): its meters are the project's
// assets/meter/*.meter files
namespace meters {

// What the files hold. View code reads it with runner.fileData<meters::Files>("meters")
struct Files {
    Book book;
    u32 numbering = 0;               // changes when meters are numbered differently
    std::vector<std::string> names;  // meter names
    std::vector<std::string> titles; // per meter: a strings key or the text

    u32 meter(std::string_view name) const {
        for (u32 i = 0; i < names.size(); ++i)
            if (names[i] == name) return i;
        return kNone;
    }
};

// Reads .meter texts. Also usable without composition.
bool read(Files& out, const std::vector<mealkit::systems::SourceFile>& files, mealkit::systems::FileNames& names, std::vector<std::string>& errors);

// State of the registered system
MEALKIT_STRUCT(Meters) {
    MEALKIT_FIELD(Levels, levels, {}, "Meters");
    MEALKIT_FIELD(u32, speed, 1000, "Speed multiplier in thousandths (output \"speed\")");
    MEALKIT_FIELD(u32, files, 0, "Which meter files the numbers belong to");
};

inline const Meters* metersOf(const mealkit::systems::ComponentStore& parts, const char* kind = "Pawn", mealkit::u32 slot = 0) {
    return parts.find<Meters>(kind, slot, "meters");
}

} // namespace meters
