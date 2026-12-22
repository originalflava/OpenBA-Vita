#pragma once
// ============================================================================
// src/ext/gamepad/bindings.h -- which button does what (pure, unit-tested)
// ============================================================================
// NOT RETAIL. Every action of ext.gamepad has one chord, chosen by the player on the Options' "Vita buttons" tab
// and kept in settings.cfg as `pad.<action>=<chord>`: a button ("triangle"), a button held for a moment
// ("square_hold"), a button pressed while another is held ("triangle+l"), or "none". Nothing else in the row
// names a button, but the way back to the defaults: Select and Start held together for three seconds.
//
// An action counts in one or more places (a window, the map with a tool in hand, the map without). Two actions
// may share a chord when no place has both: L is the previous tab in a window, turns a building in hand and
// zooms out over the map. A chord given to an action is swapped with whatever had it there.

#include <cstdint>
#include <string>

namespace Ext {
namespace Gamepad {

enum class Act : int32_t {
    Up,
    Down,
    Left,
    Right,
    Press,        // the left mouse button; builds
    Back,
    Toolbar,      // the toolbar, or back to the map
    Menu,
    Pause,
    Slower,
    Faster,
    PrevTab,
    NextTab,
    TurnLeft,     // the building in hand
    TurnRight,
    OtherModel,
    LastTool,
    ZoomOut,
    ZoomIn,
    ViewLeft,     // the camera
    ViewRight,
    CopyBuilding, // the building under the pointer, another one of it in hand
    Favorites,    // ext.building_finder's window with the player's own buildings
    NextAlert,    // ext.alert_cycle
    Count,
};
constexpr int32_t kActCount = static_cast<int32_t>(Act::Count);

enum Place : uint32_t {
    kInWindow = 1u << 0,
    kInHand = 1u << 1,    // the map, a tool in hand
    kOnMap = 1u << 2,     // the map, none
    kEverywhere = kInWindow | kInHand | kOnMap,
};

struct Chord {
    uint32_t button = 0;     // one Platform::Gamepad::Button; 0 = none
    uint32_t with = 0;       // held first; 0 = none
    bool hold = false;       // counts once held kHoldSeconds (never together with `with`)

    bool operator==(const Chord& o) const { return button == o.button && with == o.with && hold == o.hold; }
    bool operator!=(const Chord& o) const { return !(*this == o); }
};

constexpr float kHoldSeconds = 0.45f;
constexpr float kResetSeconds = 3.0f;

struct ActInfo {
    const char* id;        // settings.cfg: pad.<id>
    const char* label;     // the tab's row
    uint32_t places;
    Chord chord;           // the default
};
const ActInfo& Info(Act act);

struct Bindings {
    Chord of[kActCount];

    static Bindings Defaults();
    const Chord& operator[](Act act) const { return of[static_cast<int32_t>(act)]; }

    // Gives `act` the chord. Whoever has it in a place `act` counts in takes `act`'s old one, and so on, so that
    // no place ever has one chord twice. If `act` had none, a chord nothing uses is given instead: nothing that
    // had a chord is ever left without one.
    void Assign(Act act, const Chord& chord);
};

std::string ChordText(const Chord& chord);                 // "triangle+l"
bool ParseChord(const std::string& text, Chord* out);      // false: `out` is left as it is
std::string ChordLabel(const Chord& chord);                // "Triangle + L", "Square (hold)", "Not set"

// What the buttons do in a place, one line for the bottom of the screen. `toolbar`: over the game's toolbar.
std::string HintLine(const Bindings& bindings, uint32_t place, bool toolbar);

// While one button alone is held (`down`) that leads to combinations: what the second one does. "" for none.
std::string LeadLine(const Bindings& bindings, uint32_t down, uint32_t place);

// The buttons of one read turned into actions.
class Resolver {
public:
    struct Out {
        uint32_t pressed = 0;   // 1 << act: happened now
        uint32_t down = 0;      // its button is still held
    };

    // `down` / `pressed`: Platform::Gamepad::State's. A button that is part of a longer chord in this place (held
    // for another, or held long) does its own action when it is let go, if nothing came of it.
    Out Step(const Bindings& bindings, uint32_t down, uint32_t pressed, uint32_t place, float dt);
    void Clear();

private:
    struct Held {
        bool waits = false;      // its own action is due when it is let go
        bool used = false;       // a combination or its hold came of it
        float time = 0.0f;
        uint32_t acts = 0;       // the actions it keeps down
    };
    Held _held[32];
};

// Takes the next chord the player presses, for the tab. Buttons held at the start are not part of it.
class Catcher {
public:
    void Start() { *this = Catcher(); }
    // True when `chord` is whole: at the letting go, or when one button has been held long enough.
    bool Step(uint32_t down, uint32_t pressed, float dt, Chord* chord);

private:
    bool _clear = false;    // every button has been up once
    uint32_t _first = 0;
    uint32_t _second = 0;
    float _time = 0.0f;
};

// Select + Start held together: true once, after kResetSeconds.
class ResetHold {
public:
    bool Step(uint32_t down, float dt);

private:
    float _time = 0.0f;
};

}  // namespace Gamepad
}  // namespace Ext
