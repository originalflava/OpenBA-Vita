// ============================================================================
// src/diag/pad_script.cpp -- HARNESS: BANISHED_PAD_SCRIPT plays a gamepad for ext.gamepad
// ============================================================================
// BANISHED_PAD_SCRIPT=<second>:<buttons>[:<held seconds>],...   for example
//   40:select,42:right,43:cross,45:lx=0.8+ry=-0.5:2
// Buttons joined with '+': up down left right cross circle square triangle l r start select, and the stick
// axes lx ly rx ry with a value. A finger: tx ty = where it goes down, ux uy = where it is lifted (shares of the
// window; the same place when left out), through SDL's queue as a touch screen's. Seconds count from the first poll. A press without a time is one poll long.
// Unset: ext.gamepad reads the platform's pad.
// ============================================================================

#include "diag/pad_script.h"

#include "app/options.h"
#include "ext/gamepad/gamepad.h"
#include "platform_gamepad.h"

#include <SDL3/SDL.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace Diag {
namespace PadScript {

namespace {

namespace Pad = Platform::Gamepad;

struct Event {
    double at = 0.0;
    double hold = 0.0;
    Pad::State state;   // `down` = the buttons
    float finger[4] = {-1.0f, -1.0f, -1.0f, -1.0f};   // tx ty ux uy; tx < 0 = no finger
    bool begun = false;
    bool ended = false;
};
std::vector<Event> g_events;

struct Name {
    const char* name;
    uint32_t button;
};
constexpr Name kNames[] = {
    { "up", Pad::kUp }, { "down", Pad::kDown }, { "left", Pad::kLeft }, { "right", Pad::kRight },
    { "cross", Pad::kSouth }, { "circle", Pad::kEast }, { "square", Pad::kWest }, { "triangle", Pad::kNorth },
    { "l", Pad::kLeftShoulder }, { "r", Pad::kRightShoulder }, { "start", Pad::kStart }, { "select", Pad::kSelect },
};

std::vector<std::string> Split(const std::string& text, char by) {
    std::vector<std::string> out;
    size_t from = 0;
    while (true) {
        const size_t to = text.find(by, from);
        out.push_back(text.substr(from, to == std::string::npos ? to : to - from));
        if (to == std::string::npos) return out;
        from = to + 1;
    }
}

bool ParseInput(const std::string& word, Event& e) {
    Pad::State& s = e.state;
    for (const Name& n : kNames) {
        if (word != n.name) continue;
        s.down |= n.button;
        return true;
    }
    if (word.size() < 4 || word[2] != '=') return false;
    const float v = std::strtof(word.c_str() + 3, nullptr);
    const std::string axis = word.substr(0, 2);
    if (axis == "lx") s.leftX = v;
    else if (axis == "ly") s.leftY = v;
    else if (axis == "rx") s.rightX = v;
    else if (axis == "ry") s.rightY = v;
    else if (axis == "tx") e.finger[0] = v;
    else if (axis == "ty") e.finger[1] = v;
    else if (axis == "ux") e.finger[2] = v;
    else if (axis == "uy") e.finger[3] = v;
    else return false;
    return true;
}

void PushFinger(uint32_t type, const Event& e, float t) {
    const float endX = e.finger[2] >= 0.0f ? e.finger[2] : e.finger[0];
    const float endY = e.finger[3] >= 0.0f ? e.finger[3] : e.finger[1];
    SDL_Event ev;
    SDL_zero(ev);
    ev.type = type;
    ev.tfinger.timestamp = SDL_GetTicksNS();
    ev.tfinger.touchID = 0x0BA5;   // any id but SDL's own mouse and pen ones
    ev.tfinger.fingerID = 1;
    ev.tfinger.x = e.finger[0] + (endX - e.finger[0]) * t;
    ev.tfinger.y = e.finger[1] + (endY - e.finger[1]) * t;
    ev.tfinger.pressure = type == SDL_EVENT_FINGER_UP ? 0.0f : 1.0f;
    if (!SDL_PushEvent(&ev)) std::fprintf(stderr, "[PadScript] SDL refused the finger event\n");
}

bool Read(Pad::State* out) {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    const double now = std::chrono::duration<double>(Clock::now() - start).count();
    *out = Pad::State();
    for (Event& e : g_events) {
        if (e.ended || now < e.at) continue;
        if (!e.begun) {
            e.begun = true;
            out->pressed |= e.state.down;
            if (e.finger[0] >= 0.0f) PushFinger(SDL_EVENT_FINGER_DOWN, e, 0.0f);
            std::fprintf(stderr, "[PadScript] %.1f s: buttons %03x sticks %.1f,%.1f %.1f,%.1f\n", now, e.state.down,
                         e.state.leftX, e.state.leftY, e.state.rightX, e.state.rightY);
        }
        if (now >= e.at + e.hold) {
            e.ended = true;
            if (e.finger[0] >= 0.0f) PushFinger(SDL_EVENT_FINGER_UP, e, 1.0f);
            continue;
        }
        if (e.finger[0] >= 0.0f) PushFinger(SDL_EVENT_FINGER_MOTION, e, static_cast<float>((now - e.at) / e.hold));
        out->down |= e.state.down;
        out->leftX += e.state.leftX;
        out->leftY += e.state.leftY;
        out->rightX += e.state.rightX;
        out->rightY += e.state.rightY;
    }
    return true;
}

}  // namespace

void Arm() {
    const char* script = Opt().padScript;
    if (script == nullptr || *script == '\0') return;
    for (const std::string& item : Split(script, ',')) {
        const std::vector<std::string> part = Split(item, ':');
        Event e;
        bool good = part.size() == 2 || part.size() == 3;
        if (good) {
            e.at = std::strtod(part[0].c_str(), nullptr);
            for (const std::string& word : Split(part[1], '+')) good = ParseInput(word, e) && good;
            if (part.size() == 3) e.hold = std::strtod(part[2].c_str(), nullptr);
        }
        if (good) g_events.push_back(e);
        else std::fprintf(stderr, "[PadScript] \"%s\" not understood, left out\n", item.c_str());
    }
    std::fprintf(stderr, "[PadScript] %d step(s)\n", static_cast<int>(g_events.size()));
    Ext::Gamepad::SetSource(&Read);
}

}  // namespace PadScript
}  // namespace Diag
