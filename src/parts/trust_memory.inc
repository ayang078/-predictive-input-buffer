// part: trust_memory.inc - Drift and trust checks after saves, and the per-level memory of what worked at each spot.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v2.4 drift check: the ghost run for the input you actually made is recorded, then
    // compared tick by tick with where the real player goes, until your next input.
    void finishDrift(char const* why) {
        if (!drift.active) {
            return;
        }
        drift.active = false;
        if (drift.compared >= 8) {
            say("drift {:.1f}u max at t{} over {}t{}", drift.maxErr, drift.maxAt, drift.compared, why);
        }
    }

    void driftStep(PlayerObject* real) {
        if (!drift.active) {
            return;
        }
        if (drift.index >= 0) {
            if (drift.index >= static_cast<int>(drift.path.size())) {
                finishDrift("");
                return;
            }
            float err = ccpDistance(real->getPosition(), drift.path[drift.index]);
            if (err > drift.maxErr) {
                drift.maxErr = err;
                drift.maxAt = drift.index;
            }
            ++drift.compared;
        }
        ++drift.index;
    }

    // v4.3 trust check (Plan ahead): after a save, where the forecast said you'd go is compared
    // with where you really go, until your next input. If they part (more than 8 units), or you die
    // where the forecast said you'd live, the forecast is wrong at that spot (things it can't
    // predict: some moving or changing objects), and its saves there were wrong assists. For the
    // rest of this level session, inputs at that spot are left alone instead of the same wrong
    // assist again every attempt.
    struct Trust {
        bool active = false;
        std::vector<CCPoint> path;
        int index = 0;
        int limit = 0;
        int slice = 0;
        int delay = 0;
        int release = -1;  // the forecast lets go here: if the game still holds then, you held longer
    } trust;
    std::unordered_map<int, int> untrusted;  // slice -> times a save's forecast was off there
    std::unordered_map<int, int> autoUntrusted;  // v4.13: slice -> deaths after an auto click there
    // v4.11: a save made without time to record its forecast (slow clicks skip the trust check):
    // a death before its forecast's safe end (+ the settle ticks) with no new press since still
    // counts against the spot. At Shadow defeated circ 61.99% the same failing save was made 12
    // times because those clicks took 2.4-3.6 ms and never got a trust check.
    struct SaveWatch {
        bool active = false;
        int slice = 0;
        int delay = 0;
        int clickTick = 0;
        int until = 0;   // ticks after the click
        int safeAt = 0;
    } saveWatch;
    // v4.13: the same for an AUTO click (Rescue): dying before its forecast's safe end, with no
    // press of yours since that it didn't take as its copy, takes the spot off auto clicks and saves.
    // Fiberglass 45% (UFO): the same wrong auto click 8 times in a row.
    struct AutoWatch {
        bool active = false;
        int slice = 0;
        int clickTick = 0;
        int safeAt = 0;
    } autoWatch;
    int untrustNoted = -100000;

    bool untrustedNear(int slice) {
        for (int s = slice - 1; s <= slice + 1; ++s) {
            if (untrusted.contains(s)) {
                return true;
            }
        }
        return false;
    }

    void distrust(char const* how, int at) {
        trust.active = false;
        ++untrusted[trust.slice];
        say("plan: the +{}t save's forecast was off ({} at t{}): no more saves at this spot this session", trust.delay, how, at);
    }

    void trustStep(PlayerObject* real) {
        if (!trust.active) {
            return;
        }
        if (trust.index >= 0) {
            if (trust.index >= trust.limit || (trust.release >= 0 && trust.index >= trust.release && buf.appliedInput)) {
                trust.active = false;  // done, or you held longer than the forecast (a re-jump it didn't model)
                return;
            }
            float err = ccpDistance(real->getPosition(), trust.path[trust.index]);
            if (err > 8.f) {
                distrust(fmt::format("{:.0f} units apart", err).c_str(), trust.index);
                return;
            }
        }
        ++trust.index;
    }

    void saveWatchDeath() {
        if (autoWatch.active) {
            autoWatch.active = false;
            int at = tickCount - autoWatch.clickTick;
            if (at >= 0 && at <= autoWatch.safeAt) {
                ++autoUntrusted[autoWatch.slice];  // auto clicks only: your own clicks' saves here are judged as before
                say("AUTO click: you died {}t after it (its forecast said fine until t{}): no more auto clicks at this spot this session",
                    at, autoWatch.safeAt);
            }
        }
        if (!saveWatch.active) {
            return;
        }
        saveWatch.active = false;
        int at = tickCount - saveWatch.clickTick;
        // v4.13: only a death the forecast vouched against (it said fine until safeAt) counts; a death
        // after that, even 1 tick (Shardscapes: "fine until t125", died at t126), is a later obstacle
        if (at >= 0 && at <= saveWatch.until) {
            ++untrusted[saveWatch.slice];
            say("plan: you died {}t after the +{}t save here (its forecast said fine until t{}): no more saves at this spot this session",
                at, saveWatch.delay, saveWatch.safeAt);
        }
    }

    void trustDeath() {
        saveWatchDeath();
        if (trust.active && trust.index < trust.limit) {
            distrust("you died, it said you'd live", std::max(trust.index, 0));
        }
        trust.active = false;
    }

    // v2.13 level memory. Each level is cut into half-block slices along x. Every buffer
    // decision is remembered at the slice where it was made, and ~0.4 s later it is
    // scored: still alive = it worked, died = it didn't. Over your runs this learns, per
    // spot, which delays work there, where saves keep failing (the ghost doesn't match
    // the level there: triggers, moving objects) and where you keep dying. Stored per
    // level in the mod's save folder, so it carries over between sessions.
    constexpr float SLICE = 15.f;          // half a block
    constexpr int OUTCOME_TICKS = 90;      // alive this long after a decision = it worked

    struct Spot {
        uint32_t ok = 0;        // saves here that you survived
        uint32_t bad = 0;       // saves here followed by a death
        uint32_t deaths = 0;    // deaths after any decision here
        uint32_t delaySum = 0;  // sum of the delays of the saves that worked
        uint32_t last = 0;      // v2.79: the delay of the last save that worked here (240/s), 0 = none
    };

    std::unordered_map<int, Spot> memory;
    std::string memoryKey;
    bool memoryDirty = false;
    int memoryUpdates = 0;

    struct PendingOutcome {
        bool active = false;
        int slice = 0;
        int tick = 0;
        int delay = 0;
        bool skipped = false;  // v2.64: a save was held back here because of memory
    } pending;

    int sliceOf(PlayerObject* p) {
        return static_cast<int>(std::floor(p->getPosition().x / SLICE));
    }

    // A spot plus its two neighbours: the same gap is never hit at exactly the same x.
    Spot spotAround(int slice) {
        Spot sum;
        for (int s = slice - 1; s <= slice + 1; ++s) {
            auto it = memory.find(s);
            if (it == memory.end()) {
                continue;
            }
            sum.ok += it->second.ok;
            sum.bad += it->second.bad;
            sum.deaths += it->second.deaths;
            sum.delaySum += it->second.delaySum;
        }
        return sum;
    }

    std::filesystem::path memoryFile() {
        // v2.37: slices keyed by the real position. v2.75: _v3, a fresh start after the
        // prediction fixes of v2.61-v2.74 (old files learned from the buggy versions)
        return saveDir() / "memory" / (memoryKey + "_v3.txt");
    }

    size_t memorySpots() {
        return memory.size();
    }

    void saveMemory() {
        if (!memoryDirty || memoryKey.empty()) {
            return;
        }
        std::error_code ec;
        std::filesystem::create_directories(memoryFile().parent_path(), ec);
        std::ofstream out(memoryFile(), std::ios::trunc);
        for (auto const& [slice, spot] : memory) {
            out << slice << ' ' << spot.ok << ' ' << spot.bad << ' ' << spot.deaths << ' ' << spot.delaySum << ' ' << spot.last << '\n';
        }
        memoryDirty = false;
    }

    void loadMemory(GJGameLevel* level) {
        memory.clear();
        memoryDirty = false;
        memoryUpdates = 0;
        pending.active = false;
        memoryKey.clear();
        if (!level) {
            return;
        }
        int id = level->m_levelID.value();
        if (id > 0) {
            memoryKey = fmt::format("level_{}", id);
        }
        else {
            std::string name = level->m_levelName;
            for (auto& c : name) {
                if (!std::isalnum(static_cast<unsigned char>(c))) {
                    c = '_';
                }
            }
            memoryKey = "local_" + name;
        }
        std::ifstream in(memoryFile());
        // v2.79: lines may have a 6th number (last working delay); older files have 5
        std::string line;
        while (std::getline(in, line)) {
            std::istringstream fields(line);
            int slice;
            Spot spot;
            if (!(fields >> slice >> spot.ok >> spot.bad >> spot.deaths >> spot.delaySum)) {
                continue;
            }
            fields >> spot.last;
            memory[slice] = spot;
        }
        // v2.75: memory fades. Opened again more than 12 hours later, everything learned counts
        // a quarter less (the average delay at a spot stays the same), so old mistakes and
        // old death spots don't stick forever.
        std::error_code ec;
        auto written = std::filesystem::last_write_time(memoryFile(), ec);
        if (!ec && std::filesystem::file_time_type::clock::now() - written > std::chrono::hours(12)) {
            for (auto it = memory.begin(); it != memory.end();) {
                auto& s = it->second;
                uint32_t ok = s.ok * 3 / 4;
                s.delaySum = s.ok > 0 ? static_cast<uint32_t>(static_cast<uint64_t>(s.delaySum) * ok / s.ok) : 0;
                s.ok = ok;
                if (ok == 0) {
                    s.last = 0;  // v2.79: nothing that worked is left to reuse
                }
                s.bad = s.bad * 3 / 4;
                s.deaths = s.deaths * 3 / 4;
                it = (s.ok | s.bad | s.deaths) == 0 ? memory.erase(it) : std::next(it);
            }
            memoryDirty = true;
            saveMemory();
        }
        if (!memory.empty()) {
            say("memory: {} spots learned on this level", memory.size());
        }
    }

    void memoryChanged() {
        memoryDirty = true;
        if (++memoryUpdates % 10 == 0) {
            saveMemory();
        }
    }

    void creditPending() {
        if (!pending.active) {
            return;
        }
        pending.active = false;
        if (pending.delay > 0) {
            auto& spot = memory[pending.slice];
            auto delay = static_cast<uint32_t>(std::lround(pending.delay / stepScale()));  // stored at 240/s
            ++spot.ok;
            spot.delaySum += delay;
            // v2.79: the exact delay that just worked is reused next time, and each save that works
            // takes back one old failure here, so a spot you've started making stops being skipped
            spot.last = delay;
            if (spot.bad > 0) {
                --spot.bad;
            }
            memoryChanged();
        }
    }

    // Called for every decision: remembers it until it can be scored.
    void memoryNote(PlayerObject* p1, int delay) {
        if (!buf.learn || memoryKey.empty()) {
            return;
        }
        // A decision that lived long enough before the next one counts as having worked.
        if (pending.active && tickCount - pending.tick >= st(30)) {
            creditPending();
        }
        pending = { true, sliceOf(p1), tickCount, delay, false };
    }

    void memoryTick() {
        if (pending.active && tickCount - pending.tick >= st(OUTCOME_TICKS)) {
            creditPending();
        }
    }

    bool memorySaysSkip(int slice);

    void memoryDeath() {
        if (!pending.active) {
            return;
        }
        pending.active = false;
        auto& spot = memory[pending.slice];
        ++spot.deaths;
        if (pending.delay > 0) {
            ++spot.bad;
        }
        // v2.64: memory held a save back and you died anyway, so leaving the input alone
        // isn't working either: take back one failed save, so after a death or two the mod
        // tries saving here again instead of skipping this spot forever (first jump of
        // Slaughterhouse, after older versions' bad saves there).
        if (pending.skipped) {
            int worst = pending.slice;
            for (int s = pending.slice - 1; s <= pending.slice + 1; ++s) {
                auto it = memory.find(s);
                if (it != memory.end() && it->second.bad > memory[worst].bad) {
                    worst = s;
                }
            }
            if (memory[worst].bad > 0) {
                --memory[worst].bad;
            }
            if (!memorySaysSkip(pending.slice)) {
                say("memory: died with the input left alone, saves will be tried here again");
            }
        }
        memoryChanged();
    }

    // Saves made here keep ending in deaths: the ghost is wrong at this spot, leave it alone.
    bool memorySaysSkip(int slice) {
        if (!buf.learn) {
            return false;
        }
        auto spot = spotAround(slice);
        return spot.bad >= 2 && spot.bad > spot.ok;
    }

    // The delay that has worked here before, or 0.
    // v2.79: the last delay that worked (this spot first, then its neighbours) instead of the
    // average of all of them: +4 and +12 both working averaged to +8, which may never have
    // worked (narrow orb timings and wave turns). It's still checked by a prediction before use.
    int memoryDelay(int slice) {
        if (!buf.learn) {
            return 0;
        }
        for (int s : { slice, slice - 1, slice + 1 }) {
            auto it = memory.find(s);
            if (it != memory.end() && it->second.last > 0) {
                return st(static_cast<int>(it->second.last));
            }
        }
        auto spot = spotAround(slice);  // older files: no last delay yet, the average
        if (spot.ok < 2) {
            return 0;
        }
        return st(static_cast<int>(std::lround(static_cast<double>(spot.delaySum) / spot.ok)));
    }

    bool memoryRisky(int slice) {
        auto spot = spotAround(slice);
        return spot.deaths >= 3;
    }

