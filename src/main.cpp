// Click Before Frames v2.9 (cube-style wave, wave auto-release, orb alignment, full ghost state, drift check, in-game console on F9)
//
// When you click (or release, in wave / robot), a hidden "ghost" player is simulated
// ahead with your input. If the ghost dies, the input is retried with 1..N ticks of
// delay and, if a delayed version clearly survives longer, your input is held back
// and delivered that many physics ticks later. 1 tick = 1/240 s = 0.25 frames @ 60fps.
//
// v2 changes:
//  - Bigger windows: F6 stages up to 32 ticks (8 frames) plus a CUSTOM stage (settings).
//  - Smart prediction: ghost uses orbs, pads, gravity portals and speed portals; mode /
//    size / dual / mirror / teleport portals end the prediction as "safe".
//  - Input queue: every input arriving during a delay is shifted by the same amount,
//    so taps and hold lengths are preserved (no more swallowed clicks / 1-tick taps).
//  - Time budget per click so big windows don't hitch.
//  - Fixes: ghost lifetime, init using `this`, time-warp dt, F6 only when GD focused,
//    dead flipGravity hook priority, optional console, in-game console (stage + live log, hidden by default).

#include <set>
#include <Geode/Geode.hpp>
#include <array>
#include <chrono>
#include <asp/fs/std.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/EndLevelLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <map>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/RingObject.hpp>
#ifdef GEODE_IS_WINDOWS
#include <Windows.h>
#endif
#include <ctime>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cctype>
#include <climits>
#include <cmath>
#include <complex>
#include <deque>
#include <filesystem>
#include <cstring>
#include <optional>
#include <functional>
#include <fstream>
#include <sstream>
#include <thread>
#include <atomic>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "edge_order.hpp"

// Geode v6 returns asp::fs paths; the mod's file code uses std::filesystem.
static std::filesystem::path toStd(asp::fs::Path const& p) { return std::filesystem::path(p.native()); }
static asp::fs::Path toAsp(std::filesystem::path const& p) { return asp::fs::Path::fromStdPath(p); }
static std::filesystem::path saveDir() { return toStd(geode::Mod::get()->getSaveDir()); }
static std::filesystem::path configDir() { return toStd(geode::Mod::get()->getConfigDir()); }

// ---- v3.6.x stable profile -------------------------------------------------
// v3.6.x keeps 14 settings (see mod.json). Every other v3.2.0 setting is fixed to
// the value the v3.6.x stable profile forced (from its native field map), plus
// v3.6.8's move-trigger prediction. cbfSetting<T>() returns the live value for
// the kept settings and the profile value for everything else.
// v3.7.3, the v3.6.2+ cube landing gate: inside a local Wide cube check (goal >= 0), the first
// collision-checked landing at or after the goal ends the hop as safe. A local single-cube
// forecast needs two observed airborne ticks, allowing a short ceiling-bump hop to finish;
// ordinary forecasts retain their existing minimum. Demanding several ground steps also demanded your NEXT tight
// jump, so one-tick platforms and back-to-back jumps "failed" and Wide gave no help. Outside that
// scope the native rule (more than `groundNeeded` ground ticks) is unchanged.
inline bool landingAirReady(int airTicks, int goal, bool singleCube, int ordinaryAir, int shortAir) {
    return airTicks >= ((goal >= 0 && singleCube) ? shortAir : ordinaryAir);
}

inline bool landingDone(int groundTicks, int tick, int goal, int groundNeeded) {
    if (goal >= 0) {
        return tick >= goal;
    }
    return groundTicks > groundNeeded;
}

namespace cbfprofile {
    // v5.0: no timing or look-ahead settings any more. The planner decides when each click goes in;
    // the click-time forecasts it falls back on use the most they ever could (12f, 180 ticks).
    // On / off is the killswitch (Assistance in the menu).
    inline int64_t delayTicks() {
        return 48;
    }
    inline int64_t lookahead() {
        return 180;
    }
    inline bool rescue() { return false; }  // v5.0: no auto clicks: only your own clicks are used
    inline double number(std::string_view k) {
        if (k == "sim-budget-ms") return 3.4;  // v4.3: under the 4 ms hard limit, so searches end cleanly (v3.6.4: 4)
        if (k == "ground-horizon") return static_cast<double>(lookahead());
        if (k == "wave-horizon") return static_cast<double>(std::min<int64_t>(lookahead(), 65));
        if (k == "auto-release-window") return 2;
        if (k == "wave-spam-gap") return 4;
        if (k == "wave-spam-streak") return 12;
        if (k == "cube-late-crash") return 90;
        if (k == "ship-max-delay") return 4;  // v4.12: used when Ship assistance is on (v3.x default)
        if (k == "ship-spam-gap") return 6;
        if (k == "custom-ticks") return static_cast<double>(delayTicks());
        if (k == "custom-wave-ticks" || k == "orb-align-ticks") return static_cast<double>(std::min<int64_t>(delayTicks(), 16));
        if (k == "tps") return 240;
        return 0;
    }
    inline bool flag(std::string_view k) {
        static constexpr std::string_view on[] = {
            "smart-prediction", "predict-through-portals", "orb-assume-hit", "orb-try-both", "orb-align",
            "full-ghost-state", "robot-smart", "spider-smart", "ufo-smart", "ball-smart", "swing-smart",
            "predict-move-triggers", "cbf-sync", "performance-mode",
            // v5.0: these were switches; now always on (the planner is the main path, these are its
            // fallback): Plan ahead's judging and Straight fly. Ship assistance, Rescue, Wave rescue,
            // Macro guide, Wide clicks and the Straight-fly guard are always off.
            "plan-ahead", "straight-fly",
            // v4.14: "no-hitch-searches" is off again. A search that ran out of time held your click
            // a tick and went on; in your logs that added a tick to 111 clicks, mostly for nothing,
            // and the saves it did find died 27% of the time (Acu 62%: +11 to +14 ticks). Out of time,
            // your click goes through when you made it.
        };
        if (k == "auto-release-normal-runs") return rescue();
        for (auto o : on) {
            if (o == k) return true;
        }
        return false;
    }
}

template <class T>
T cbfSetting(std::string_view key) {
    auto* mod = geode::Mod::get();
    if (mod->hasSetting(key)) {
        return mod->getSettingValue<T>(key);  // a real setting: its live value
    }
    if constexpr (std::is_same_v<T, bool>) {
        return cbfprofile::flag(key);
    }
    else if constexpr (std::is_arithmetic_v<T>) {
        return static_cast<T>(cbfprofile::number(key));
    }
    else if constexpr (std::is_same_v<T, std::string>) {
        return key == "menu-theme" ? std::string("Purple") : std::string("Small");
    }
    else {
        return T{};
    }
}

using namespace geode::prelude;
#include "assistance_indicator.hpp"

namespace {
#include "parts/state.inc"
#include "parts/ghost_portals.inc"
#include "parts/settings.inc"
#include "parts/full_log.inc"
#include "parts/ghost_player.inc"
#include "parts/movers.inc"
#include "parts/move_triggers.inc"
#include "parts/trust_memory.inc"
#include "parts/ghost_sim.inc"
#include "parts/search.inc"
#include "parts/session.inc"
#include "parts/decision.inc"
#include "parts/online.inc"
#include "parts/macros.inc"
#include "parts/macro_guide.inc"
#include "parts/online_macros.inc"
#include "parts/brain.inc"
#include "parts/route.inc"
#include "parts/beam.inc"
#include "parts/pathfinder.inc"
#include "parts/autoplay.inc"
#include "parts/pilot.inc"
#include "parts/rescue_tick.inc"
}
#include "parts/menu.inc"
// v2.75.1: the level complete screen no longer shows "Click Before Frames was on" or the
// saves count in the top right corner; the attempt is still finished here.
namespace {
#include "wide.inc"
}
#include "parts/hooks_level.inc"
#include "parts/hooks_player.inc"
#include "parts/keybinds.inc"
#include "parts/hooks_base_layer.inc"
