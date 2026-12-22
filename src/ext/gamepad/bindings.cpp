// ============================================================================
// src/ext/gamepad/bindings.cpp -- NOT RETAIL. ext.gamepad's chords (bindings.h has the contract)
// ============================================================================

#include "ext/gamepad/bindings.h"

#include "platform_gamepad.h"

#include <vector>

namespace Ext {
namespace Gamepad {

namespace {

namespace Pad = Platform::Gamepad;

constexpr ActInfo kInfo[] = {
    { "up", "Up", kEverywhere, { Pad::kUp } },
    { "down", "Down", kEverywhere, { Pad::kDown } },
    { "left", "Left", kEverywhere, { Pad::kLeft } },
    { "right", "Right", kEverywhere, { Pad::kRight } },
    { "press", "Press, select, build", kEverywhere, { Pad::kSouth } },
    { "back", "Back, cancel", kEverywhere, { Pad::kEast } },
    { "toolbar", "Toolbar / map", kEverywhere, { Pad::kSelect } },
    { "menu", "Game menu", kEverywhere, { Pad::kStart } },
    { "pause", "Pause / resume", kEverywhere, { Pad::kNorth } },
    { "slower", "Slower", kEverywhere, { Pad::kLeftShoulder, Pad::kNorth } },
    { "faster", "Faster", kEverywhere, { Pad::kRightShoulder, Pad::kNorth } },
    { "previous_tab", "Previous tab", kInWindow, { Pad::kLeftShoulder } },
    { "next_tab", "Next tab", kInWindow, { Pad::kRightShoulder } },
    { "turn_left", "Turn building left", kInHand, { Pad::kLeftShoulder } },
    { "turn_right", "Turn building right", kInHand, { Pad::kRightShoulder } },
    { "other_model", "Other building model", kInHand, { Pad::kWest } },
    { "last_tool", "Last building or tool", kOnMap, { Pad::kWest } },
    { "zoom_out", "Zoom out", kOnMap, { Pad::kLeftShoulder } },
    { "zoom_in", "Zoom in", kOnMap, { Pad::kRightShoulder } },
    { "view_left", "Turn view left", kInHand | kOnMap, {} },
    { "view_right", "Turn view right", kInHand | kOnMap, {} },
    // Triangle leads these too: it waits for L and R already, and L and R themselves act at once.
    { "copy_building", "Copy building", kInHand | kOnMap, { Pad::kWest, Pad::kNorth } },
    { "favorites", "Favorite buildings", kInHand | kOnMap, { Pad::kEast, Pad::kNorth } },
    { "next_alert", "Next alert", kInHand | kOnMap, { Pad::kSouth, Pad::kNorth } },
};
static_assert(sizeof(kInfo) / sizeof(kInfo[0]) == static_cast<size_t>(kActCount), "one row an action");

struct Name {
    uint32_t button;
    const char* id;
    const char* label;
};
constexpr Name kNames[] = {
    { Pad::kUp, "up", "Up" },
    { Pad::kDown, "down", "Down" },
    { Pad::kLeft, "left", "Left" },
    { Pad::kRight, "right", "Right" },
    { Pad::kSouth, "cross", "Cross" },
    { Pad::kEast, "circle", "Circle" },
    { Pad::kWest, "square", "Square" },
    { Pad::kNorth, "triangle", "Triangle" },
    { Pad::kLeftShoulder, "l", "L" },
    { Pad::kRightShoulder, "r", "R" },
    { Pad::kStart, "start", "Start" },
    { Pad::kSelect, "select", "Select" },
};

const Name* NameOf(uint32_t button) {
    for (const Name& n : kNames) {
        if (n.button == button) return &n;
    }
    return nullptr;
}

uint32_t ButtonOf(const std::string& id) {
    for (const Name& n : kNames) {
        if (id == n.id) return n.button;
    }
    return 0;
}

constexpr uint32_t Bit(int32_t act) { return 1u << act; }

// A chord nothing has: Select with another button first, then the long presses.
Chord Free(const Bindings& b) {
    const auto taken = [&b](const Chord& c) {
        for (const Chord& other : b.of) {
            if (other == c) return true;
        }
        return false;
    };
    for (const bool hold : { false, true }) {
        for (const Name& n : kNames) {
            Chord c;
            c.button = n.button;
            c.with = hold ? 0 : static_cast<uint32_t>(Pad::kSelect);
            c.hold = hold;
            if (c.button != c.with && c.button != Pad::kStart && !taken(c)) return c;
        }
    }
    return Chord();
}

}  // namespace

const ActInfo& Info(Act act) {
    return kInfo[static_cast<int32_t>(act)];
}

Bindings Bindings::Defaults() {
    Bindings b;
    for (int32_t i = 0; i < kActCount; ++i) b.of[i] = kInfo[i].chord;
    return b;
}

void Bindings::Assign(Act act, const Chord& chord) {
    const int32_t first = static_cast<int32_t>(act);
    Chord old = of[first];
    if (chord == old) return;
    if (chord.button == 0) {
        of[first] = chord;
        return;
    }
    of[first] = chord;
    if (old.button == 0) old = Free(*this);
    // From `act` outwards: a neighbour in some place that now has the same chord changes to the other one. Only the
    // two chords move, and an action changes at most once, so this ends with no place having either twice.
    bool changed[kActCount] = {};
    std::vector<int32_t> open = { first };
    changed[first] = true;
    while (!open.empty()) {
        const int32_t at = open.back();
        open.pop_back();
        if (of[at].button == 0) continue;
        for (int32_t i = 0; i < kActCount; ++i) {
            if (changed[i] || of[i] != of[at] || (kInfo[i].places & kInfo[at].places) == 0) continue;
            of[i] = of[at] == chord ? old : chord;
            changed[i] = true;
            open.push_back(i);
        }
    }
}

std::string ChordText(const Chord& chord) {
    const Name* button = NameOf(chord.button);
    if (button == nullptr) return "none";
    const Name* with = NameOf(chord.with);
    if (with != nullptr) return std::string(with->id) + "+" + button->id;
    return std::string(button->id) + (chord.hold ? "_hold" : "");
}

bool ParseChord(const std::string& text, Chord* out) {
    Chord c;
    if (text != "none") {
        const size_t plus = text.find('+');
        std::string button = plus == std::string::npos ? text : text.substr(plus + 1);
        if (plus != std::string::npos) {
            c.with = ButtonOf(text.substr(0, plus));
            if (c.with == 0) return false;
        } else {
            const std::string suffix = "_hold";
            if (button.size() > suffix.size() &&
                button.compare(button.size() - suffix.size(), suffix.size(), suffix) == 0) {
                c.hold = true;
                button.resize(button.size() - suffix.size());
            }
        }
        c.button = ButtonOf(button);
        if (c.button == 0 || c.button == c.with) return false;
    }
    *out = c;
    return true;
}

std::string ChordLabel(const Chord& chord) {
    const Name* button = NameOf(chord.button);
    if (button == nullptr) return "Not set";
    const Name* with = NameOf(chord.with);
    if (with != nullptr) return std::string(with->label) + " + " + button->label;
    return std::string(button->label) + (chord.hold ? " (hold)" : "");
}

std::string LeadLine(const Bindings& b, uint32_t down, uint32_t place) {
    // The acts whose first button is held now, with what the second one does.
    struct Told {
        Act act;
        const char* what;
    };
    constexpr Told kTold[] = {
        { Act::Slower, "Slower" },         { Act::Faster, "Faster" },   { Act::CopyBuilding, "Copy building" },
        { Act::Favorites, "Favorites" },   { Act::NextAlert, "Next alert" },
    };
    std::string line;
    for (const Told& t : kTold) {
        const Chord& c = b[t.act];
        if (c.with == 0 || c.with != down || (Info(t.act).places & place) == 0) continue;
        Chord second;
        second.button = c.button;
        line += (line.empty() ? "" : "    ") + ChordLabel(second) + ": " + t.what;
    }
    return line;
}

std::string HintLine(const Bindings& b, uint32_t place, bool toolbar) {
    std::string line;
    const auto add = [&line](const std::string& buttons, const char* what) {
        if (!line.empty()) line += "    ";
        line += buttons + ": " + what;
    };
    const auto one = [&b, &add](Act act, const char* what) {
        if (b[act].button != 0) add(ChordLabel(b[act]), what);
    };
    // A pair with one leading button is told once: "Triangle + L / R".
    const auto pair = [&b, &add](Act first, Act second, const char* what) {
        const Chord& x = b[first];
        const Chord& y = b[second];
        if (x.button == 0 || y.button == 0) return;
        if (x.with != 0 && x.with == y.with) {
            Chord alone;
            alone.button = y.button;
            add(ChordLabel(x) + " / " + ChordLabel(alone), what);
        } else {
            add(ChordLabel(x) + " / " + ChordLabel(y), what);
        }
    };
    if (place == kInWindow) {
        one(Act::Press, "Select");
        one(Act::Back, "Back");
        pair(Act::PrevTab, Act::NextTab, "Tabs");
        if (toolbar) one(Act::Toolbar, "Map");
    } else if (place == kInHand) {
        one(Act::Press, "Build");
        one(Act::Back, "Cancel");
        pair(Act::TurnLeft, Act::TurnRight, "Turn");
        one(Act::OtherModel, "Model");
    } else {
        one(Act::Press, "Select");
        one(Act::Toolbar, "Toolbar");
        one(Act::LastTool, "Last tool");
        pair(Act::ZoomOut, Act::ZoomIn, "Zoom");
        one(Act::Pause, "Pause");
        pair(Act::Slower, Act::Faster, "Speed");
    }
    return line;
}

void Resolver::Clear() {
    for (Held& h : _held) h = Held();
}

Resolver::Out Resolver::Step(const Bindings& bindings, uint32_t down, uint32_t pressed, uint32_t place, float dt) {
    Out out;
    const auto acts = [&bindings, place](uint32_t button, uint32_t with, bool hold) {
        uint32_t found = 0;
        for (int32_t i = 0; i < kActCount; ++i) {
            const Chord& c = bindings.of[i];
            if (c.button == button && c.with == with && c.hold == hold && (kInfo[i].places & place) != 0)
                found |= Bit(i);
        }
        return found;
    };
    const auto leads = [&bindings, place](uint32_t button) {
        for (int32_t i = 0; i < kActCount; ++i) {
            if (bindings.of[i].with == button && bindings.of[i].button != 0 && (kInfo[i].places & place) != 0)
                return true;
        }
        return false;
    };
    // The new presses that are the second half of a combination, then the others.
    uint32_t taken = 0;
    for (int32_t i = 0; i < 32; ++i) {
        const uint32_t button = 1u << i;
        if ((pressed & button) == 0) continue;
        for (int32_t w = 0; w < 32; ++w) {
            const uint32_t with = 1u << w;
            if (w == i || ((down | pressed) & with) == 0 || (taken & with) != 0) continue;
            const uint32_t found = acts(button, with, false);
            if (found == 0) continue;
            out.pressed |= found;
            _held[i] = Held();
            _held[i].used = true;
            _held[i].acts = found;
            _held[w].used = true;
            _held[w].waits = false;
            taken |= button | with;
            break;
        }
    }
    for (int32_t i = 0; i < 32; ++i) {
        const uint32_t button = 1u << i;
        Held& h = _held[i];
        if ((pressed & button) != 0 && (taken & button) == 0) {
            // Pressed again before this read saw it let go: the first press is over.
            if (h.waits) out.pressed |= acts(button, 0, false);
            h = Held();
            const uint32_t plain = acts(button, 0, false);
            h.waits = leads(button) || acts(button, 0, true) != 0;
            if (!h.waits) {
                out.pressed |= plain;
                h.acts = plain;
            }
        }
        if ((down & button) == 0) {
            if (h.waits && !h.used) out.pressed |= acts(button, 0, false);
            h = Held();
            continue;
        }
        h.time += dt;
        if (h.waits && !h.used && h.time >= kHoldSeconds) {
            const uint32_t held = acts(button, 0, true);
            if (held != 0) {
                out.pressed |= held;
                h.acts = held;
                h.used = true;
                h.waits = false;
            }
        }
        out.down |= h.acts;
    }
    return out;
}

bool Catcher::Step(uint32_t down, uint32_t pressed, float dt, Chord* chord) {
    if (!_clear) {
        _clear = down == 0;
        return false;
    }
    for (const Name& n : kNames) {
        if ((pressed & n.button) == 0) continue;
        if (_first == 0) _first = n.button;
        else if (_second == 0 && n.button != _first) _second = n.button;
    }
    if (_first == 0) return false;
    _time += dt;
    const bool held = _second == 0 && _time >= kHoldSeconds && (down & _first) != 0;
    if (down != 0 && !held) return false;
    Chord c;
    c.button = _second != 0 ? _second : _first;
    c.with = _second != 0 ? _first : 0;
    c.hold = held;
    *chord = c;
    return true;
}

bool ResetHold::Step(uint32_t down, float dt) {
    constexpr uint32_t kBoth = Pad::kSelect | Pad::kStart;
    if ((down & kBoth) != kBoth) {
        _time = 0.0f;
        return false;
    }
    const float before = _time;
    _time += dt;
    return before < kResetSeconds && _time >= kResetSeconds;
}

}  // namespace Gamepad
}  // namespace Ext
