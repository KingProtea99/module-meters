# Meters

Stamina, hunger, mana, breath: bars that drain or refill by themselves, are spent by actions, and tell your game when they run low or out.

- Version 0.1.1, engine 0.9.74 or later, requires the `sim` engine module
- State: `meters::Levels`
- Code: `sim/Meters.h` (rules), `sim/MeterSystem.cpp` (registered system), `view/MetersView.h` (bars), `editor/Demo.cpp` (demo in the editor)

## Adding

```
tools\module.ps1 add -Project <your project> meters
```

Copy `modules/meters/docs/examples/hero.meter` to your project's `assets/meter/` and edit it.

## Writing meters

```
@format meter 1

meter hunger
  title Food
  change -0.5
  low 20
  slow 0.6
```

| Line | Meaning |
|---|---|
| `max` | Full (default 100) |
| `start` | At the start (default: full) |
| `change` | Points per second; below 0 it drains (default 0). Up to 3 decimals |
| `delay` | Seconds after a spend before it refills |
| `low` | At or below this it is low |
| `slow` | Movement speed while empty, 0 to 1 |
| `title` | A strings key or the text |

At most 8 meters.

## Designer surface

```
kind Pawn
  use meters
order
  meters
```

| | Names |
|---|---|
| Events | `low`, `empty`, `full`, `refused` (a spend with too little). `from` picks a meter |
| Actions | `add`, `spend` (with a meter, amount in points; `spend` takes all of it or nothing) |
| Output | `speed`: the `slow` of an empty meter, otherwise 1. It slows nothing by itself: movement code reads `parts.value("Pawn", slot, "speed", 1.0f)` |

Food for a crafted meal:

```
row eat
when crafting.crafted
from stew
run meters.add
with hunger
amount 40
```

## From code

```cpp
#include "meters/sim/Meters.h"
MEALKIT_FIELD(meters::Levels, meters, {}, "Meters");

meters::Changes changes;
if (meters::spend(state.meters, files.book, files.meter("stamina"), 20000, changes)) dash(); // thousandths: 20 points
const auto passed = meters::step(state.meters, files.book); // once per tick
```

## The bars

`assets/ui/meter_bars.ui` shows one bar per meter at the bottom left. Fill it with `meters::fill(vm, levels, files, ctx.strings)` and set `vm.open`.

## Version history

- 0.1.0: first version
