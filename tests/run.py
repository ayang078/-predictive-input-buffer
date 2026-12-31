"""Compile the portable policy tests from this source checkout."""
from pathlib import Path
import os
import re
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]


def assembled():
    """src/main.cpp with its src/parts/*.inc pieces put back in place (v4.10 split; each part
    starts with a 3-line header that isn't part of the code)."""
    out = []
    for line in (root / "src/main.cpp").read_text(encoding="utf-8").splitlines(keepends=True):
        m = re.match(r'#include "parts/(\w+)\.inc"\n', line)
        if m:
            out += (root / "src/parts" / f"{m.group(1)}.inc").read_text(encoding="utf-8").splitlines(keepends=True)[3:]
        else:
            out.append(line)
    return "".join(out)


source = assembled()
compiler = os.getenv("CXX", "g++")


def extract(pattern):
    parts = re.findall(pattern, source, re.M | re.S)
    assert parts, pattern
    return "\n".join(parts) + "\n"


with tempfile.TemporaryDirectory(prefix="basu-legacy-") as tmp:
    temp = Path(tmp)
    tests = temp / "tests"
    shutil.copytree(root / "tests", tests)
    shutil.copytree(root / "src", temp / "src")
    (tests / "block.inc").write_text(source[source.index("namespace cbfprofile {"):
        source.index("using namespace geode::prelude;")], encoding="utf-8")
    (tests / "landing.inc").write_text(extract(r"^inline bool landing(?:Done|AirReady)\(.*?^}"), encoding="utf-8")
    (tests / "wave_score.inc").write_text(
        extract(r"^    enum class SimEnd\b[^\n]+") +
        extract(r"^    constexpr int WAVE_(?:TURN_MARGINS|MIN_TURN|ESCAPE)\b[^\n]+") +
        extract(r"^    int waveScore\(.*?^    }"), encoding="utf-8")
    start = source.index("    int guideDelay(PlayLayer* layer, PlayerObject* p1, bool down, int maxDelay) {")
    (tests / "guide.inc").write_text(source[start:source.index("    void fetchOnlineMacro(int levelId);", start)], encoding="utf-8")
    (tests / "cube_search.inc").write_text(
        extract(r"^    bool letterBlock\(.*?^    }") +
        extract(r"^    bool hasType\(.*?^    }") +
        extract(r"^    struct NearCache \{.*?^    } nearCache;") +
        extract(r"^    bool sameCrash\(.*?^    }") +
        extract(r"^    bool lostOrb\(.*?^    }") +
        extract(r"^    int searchSmallest\(.*?^    }") +
        extract(r"^    int searchTwoPass\(.*?^    }") +
        extract(r"^    int searchDelay\(.*?^    }"), encoding="utf-8")
    for case in ("settings_test", "landing_test", "wide_harness", "wave_policy_test", "guide_test", "late_click_test", "trail_glide_test", "cube_search_test", "object_track_test", "turn_memory_test", "orb_memory_test"):
        program = temp / case
        print(f"-- {case} --", flush=True)
        subprocess.run([compiler, "-std=c++20", "-O2", "-Wall", "-Wextra",
            str(tests / f"{case}.cpp"), "-o", str(program)], check=True)
        subprocess.run([str(program)], check=True)
print("PASS portable tests; native loading and live Geometry Dash still require validation.")
