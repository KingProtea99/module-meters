// Registers meters for module composition (docs/index.md "Designer surface")
#include "meters/sim/MeterSystem.h"

#include "mealkit/core/Hash.h"
#include "mealkit/core/SystemRegistry.h"
#include "mealkit/core/TextFormat.h"

namespace meters {

using mealkit::f32;
using mealkit::systems::Components;
using mealkit::systems::Context;
using mealkit::systems::FileNames;
using mealkit::systems::kNoObject;
using mealkit::systems::SourceFile;

namespace {

inline constexpr mealkit::text::Format kFormat{"meter", 1};

enum Event : u32 { kLow, kEmpty, kFull, kRefused };
enum Action : u32 { kAdd, kSpend };

// "12", "0.5" or "-1.25" as thousandths, without floats (the same on every peer)
bool points(std::string_view text, mealkit::i64& out) {
    const bool minus = !text.empty() && text[0] == '-';
    if (minus) text.remove_prefix(1);
    mealkit::i64 whole = 0, fraction = 0, scale = 1000;
    bool digit = false, dot = false;
    for (const char c : text) {
        if (c == '.' && !dot && digit) {
            dot = true;
            continue;
        }
        if (c < '0' || c > '9') return false;
        digit = true;
        if (!dot) whole = whole * 10 + (c - '0');
        else if (scale > 1) fraction += (c - '0') * (scale /= 10);
        else return false;
        if (whole > kMaxPoints) return false;
    }
    out = (whole * 1000 + fraction) * (minus ? -1 : 1);
    return digit;
}

bool positive(std::string_view text, u32& out) {
    mealkit::i64 value = 0;
    if (!points(text, value) || value < 0) return false;
    out = static_cast<u32>(value);
    return true;
}

} // namespace

bool read(Files& out, const std::vector<SourceFile>& files, FileNames& names, std::vector<std::string>& errors) {
    const size_t before = errors.size();
    out = {};
    for (const SourceFile& f : files) {
        std::vector<mealkit::text::Block> blocks;
        mealkit::text::readBlocks(f.text, kFormat, f.asset, "meter", blocks, errors);
        for (const mealkit::text::Block& b : blocks) {
            const std::string where = f.asset + "(" + std::to_string(b.line) + "): ";
            if (out.meter(b.name) != kNone) {
                errors.push_back(where + "another file has a meter '" + b.name + "' too");
                continue;
            }
            if (out.book.meters >= kMaxMeters) {
                errors.push_back(where + "more than " + std::to_string(kMaxMeters) + " meters");
                continue;
            }
            Meter meter;
            std::string title = b.name;
            bool started = false;
            for (const auto& [key, value] : b.fields) {
                mealkit::i64 rate = 0;
                u32 delay = 0;
                if (key == "title") title = value;
                else if (key == "change" && points(value, rate)) meter.change = static_cast<i32>(rate);
                else if (key == "start" && positive(value, meter.start)) started = true;
                else if ((key == "max" && positive(value, meter.max) && meter.max) || (key == "low" && positive(value, meter.low))) continue;
                else if (key == "slow" && positive(value, meter.slow) && meter.slow <= 1000) continue;
                else if (key == "delay" && positive(value, delay) && delay <= 3600u * 1000u)
                    meter.delay = static_cast<u32>((static_cast<u64>(delay) * mealkit::reflect::tickRate() + 999) / 1000);
                else errors.push_back(where + "can't read '" + key + " " + value + "'");
            }
            if (!started) meter.start = meter.max;
            if (meter.start > meter.max) errors.push_back(where + "'" + b.name + "' starts above its max");
            out.book.meter[out.book.meters++] = meter;
            out.names.push_back(b.name);
            out.titles.push_back(title);
        }
    }
    if (errors.size() != before) out = {}; // a broken set has no meters rather than half of them
    mealkit::Hasher h;
    for (const std::string& n : out.names) h.bytes(n.data(), n.size() + 1);
    out.numbering = static_cast<u32>(h.value ^ (h.value >> 32));
    names.with = out.names;
    names.events = out.names;
    return errors.size() == before;
}

namespace {

void report(Context& c, u32 slot, const Files& files, const Changes& changes) {
    for (u32 i = 0; i < files.book.meters; ++i) {
        const auto tell = [&](u32 bits, u32 event) {
            if ((bits >> i) & 1u) c.emit(event, slot, kNoObject, 1.0f, files.names[i].c_str());
        };
        tell(changes.low, kLow);
        tell(changes.empty, kEmpty);
        tell(changes.full, kFull);
    }
}

void attach(Context& c, Meters& m, u32) {
    const Files& files = c.dataAs<Files>();
    m = {};
    m.files = files.numbering;
    reset(m.levels, files.book);
    m.speed = speed(m.levels, files.book);
}

// Meters added, removed or renamed while the match runs (solo play) are numbered differently: they start over
void follow(Context& c, Meters& m, u32 slot) {
    if (m.files != c.dataAs<Files>().numbering) attach(c, m, slot);
}

void stepAll(Context& c, Components<Meters> all) {
    const Files& files = c.dataAs<Files>();
    all.forEach([&](Meters& m, u32 slot) {
        follow(c, m, slot);
        report(c, slot, files, step(m.levels, files.book));
        m.speed = speed(m.levels, files.book);
    });
}

// Context::name is the meter, amount is in points (0.5 is half a point)
bool act(Context& c, Meters& m, u32 slot, u32 action, f32 amount) {
    const Files& files = c.dataAs<Files>();
    follow(c, m, slot);
    const u32 i = c.name ? files.meter(c.name) : kNone;
    if (i == kNone || !(amount > 0.0f && amount <= 1000000.0f)) return false; // const-ok: kMaxPoints
    const u32 n = static_cast<u32>(amount * 1000.0f + 0.5f);
    Changes changes;
    bool done = false;
    if (action == kAdd) done = add(m.levels, files.book, i, n, changes);
    else if (action == kSpend) {
        done = spend(m.levels, files.book, i, n, changes);
        if (!done && n) c.emit(kRefused, slot, kNoObject, 1.0f, files.names[i].c_str());
    }
    report(c, slot, files, changes);
    m.speed = speed(m.levels, files.book);
    return done;
}

f32 output(const Meters& m, u32) { return static_cast<f32>(m.speed) * 0.001f; }

} // namespace

MEALKIT_SYSTEM(meters, "meters") {
    system.component<Meters>();
    system.files<Files, &read>("meter", ".meter");
    system.events = {"low", "empty", "full", "refused"};
    system.actions = {"add", "spend"};
    system.named = {"add", "spend"};
    system.outputs = {"speed"};
    system.onOutput<Meters, &output>();
    system.onInit<Meters, &attach>();
    system.onStep<Meters, &stepAll>();
    system.onAct<Meters, &act>();
}

} // namespace meters
