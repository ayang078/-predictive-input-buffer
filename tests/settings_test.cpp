// Settings helper test. Build: extract the cbfprofile block from src/main.cpp into block.inc, then
//   a=$(grep -n "^namespace cbfprofile {" src/main.cpp|cut -d: -f1); b=$(grep -n "^using namespace geode::prelude;" src/main.cpp|cut -d: -f1)
//   sed -n "${a},$((b-1))p" src/main.cpp > tests/block.inc && g++ -std=c++20 -o /tmp/st tests/settings_test.cpp && /tmp/st
// v3.7.0 crashed at startup here: cbfSetting() called itself for every real setting.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <string_view>
#include <type_traits>
namespace geode {
struct Mod {
    std::map<std::string, double, std::less<>> v{{"delay-ticks", 8}, {"lookahead-ticks", 120}, {"rescue-inputs", 1},
                                                  {"wide-window", 1}, {"wide-window-ms", 700}, {"ship-release-help", 0}};
    static Mod* get() { static Mod m; return &m; }
    bool hasSetting(std::string_view k) { return v.find(k) != v.end(); }
    template <class T> T getSettingValue(std::string_view k) { if constexpr (std::is_arithmetic_v<T>) { auto it = v.find(k); return it == v.end() ? T{} : static_cast<T>(it->second); } else { return T{}; } }
};
}
#include "block.inc"
int main() {
    int bad = 0;
    auto chk = [&](char const* what, bool ok) { std::printf("%s %s\n", ok ? "ok  " : "FAIL", what); bad += !ok; };
    chk("wide-window live = true", cbfSetting<bool>("wide-window") == true);
    chk("wide-window-ms live = 700", cbfSetting<int64_t>("wide-window-ms") == 700);
    chk("ship-release-help live = false", cbfSetting<bool>("ship-release-help") == false);
    chk("profile sim-budget-ms = 3.4 (under the 4 ms hard limit)", cbfSetting<double>("sim-budget-ms") == 3.4);
    // v5.0: no timing setting (12f fixed) and no auto clicks
    chk("profile auto-release-normal-runs = off (v5.0)", cbfSetting<bool>("auto-release-normal-runs") == false);
    chk("profile orb-align-ticks = min(48,16) = 16 (v5.0)", cbfSetting<int64_t>("orb-align-ticks") == 16);
    chk("profile plan-ahead and straight-fly on (v5.0)", cbfSetting<bool>("plan-ahead") && cbfSetting<bool>("straight-fly"));
    chk("profile ship-assist, wave-rescue, macro-guide off (v5.0)",
        !cbfSetting<bool>("ship-assist") && !cbfSetting<bool>("wave-rescue") && !cbfSetting<bool>("macro-guide"));
    chk("profile menu-theme", cbfSetting<std::string>("menu-theme") == "Purple");
    std::printf(bad ? "FAILED\n" : "ALL PASSED\n");
    return bad;
}
