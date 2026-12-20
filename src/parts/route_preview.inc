// part: route_preview.inc - v4.15 Route preview: autoplay's route planner planning the level ahead of you, changing none of your inputs.
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    // v4.15 Route preview (switch "Route preview", off by default). A test of the idea of judging
    // clicks with a planner that looks for future inputs too, instead of a forecast that assumes you
    // never click again. It changes none of your inputs: the route planner autoplay uses (route.inc,
    // pathfinder.inc) plans from where you are, between clicks, with a small share of each frame;
    // after each of your inputs it starts over from you. For each click that matters (a press, or a
    // wave / ship release) the full log gets a "route preview" line: the timings the planner found
    // working for the click it needed there, and where yours fell. Nothing it finds is used yet.
    constexpr double PREVIEW_FRAME_MS = 0.6;  // planning per drawn frame (autoplay: half a frame)
    constexpr int PREVIEW_CHUNK = 48;         // ticks one route step plans (autoplay: 240)
    constexpr int PREVIEW_AHEAD = 720;        // how far ahead of you it plans (3 s; autoplay: 10 s)
    constexpr int PREVIEW_STEP_US = 2000;     // one step longer than this is cut off (its result is
                                              // then wrong, so the route starts over from you)

    struct Preview {
        PlayLayer* layer = nullptr;
        bool restart = true;
        int origin = 0;             // tickCount the current route started from you at
        bool indexed = false;
        unsigned frame = 0;
        double frameMs = 0.0;
        std::string pending;        // the line for the input just made (written after its own line)
        // the level session's totals
        int compared = 0, inside = 0, early = 0, late = 0, noneNeeded = 0, notReady = 0, stuck = 0, aborts = 0;
        long long offSum = 0;       // |your timing - the planner's pick|, over the compared clicks
        double msTotal = 0.0, msMax = 0.0;
        int frames = 0;
    } preview;

    void routePreviewFlush() {
        if (!preview.pending.empty()) {
            if (fullLog.open) {
                fullWrite(preview.pending);
            }
            preview.pending.clear();
        }
    }

    // your input (before the buffer judges it): how it compares with the route planned from you
    void routePreviewInput(PlayLayer* layer, bool down) {
        if (!buf.routePreview || !layer || preview.layer != layer || autoplay.active) {
            return;
        }
        routePreviewFlush();
        auto* p1 = layer->m_player1;
        bool restart = true;
        bool matters = p1 && (down || p1->m_isDart || p1->m_isShip);
        if (matters && route.active && route.originHeld != down) {
            int yours = tickCount + 1;  // an input now reaches the game at the next physics step
            int first = -1;
            for (int f : route.flips) {
                if (f > preview.origin) {
                    first = f;
                    break;
                }
            }
            std::string what;
            if (first >= 0) {
                int lo = first, hi = first;
                for (auto it = route.windows.rbegin(); it != route.windows.rend(); ++it) {
                    if ((*it)[0] == first) {
                        lo = (*it)[1];
                        hi = (*it)[2];
                        break;
                    }
                }
                ++preview.compared;
                preview.offSum += std::abs(yours - first);
                std::string verdict;
                if (yours < lo) {
                    ++preview.early;
                    verdict = fmt::format("yours {}t before the first that works", lo - yours);
                }
                else if (yours > hi) {
                    ++preview.late;
                    verdict = fmt::format("yours {}t after the last that works", yours - hi);
                }
                else {
                    ++preview.inside;
                    verdict = "yours works";
                }
                what = fmt::format("its click {:+}t from yours, timings that work {:+}t to {:+}t: {}", first - yours, lo - yours, hi - yours,
                    verdict);
            }
            else if (route.stuck && route.stuckAt <= yours + st(60)) {
                ++preview.stuck;
                what = fmt::format("found no way past {:+}t", route.stuckAt - yours);
            }
            else if (route.end >= yours + st(30)) {
                ++preview.noneNeeded;
                what = fmt::format("needs no click until at least {:+}t (planned that far)", route.end - yours);
            }
            else {
                ++preview.notReady;
                what = fmt::format("hadn't planned this far yet (up to {:+}t)", route.end - yours);
            }
            preview.pending = fmt::format("[{:>6}] route preview: your {} at {:.2f}% -> planner {}", logClock, down ? "press" : "release",
                layer->getCurrentPercent(), what);
        }
        preview.restart = restart;
    }

    // a small share of each frame: plan ahead from you (physics step hook, between your clicks)
    void routePreviewTick(PlayLayer* layer, PlayerObject* p1) {
        if (!buf.routePreview || autoplay.active || !layer || !p1) {
            return;
        }
        if (preview.layer != layer) {
            routeReset();
            preview = {};
            preview.layer = layer;
        }
        routePreviewFlush();
        if (layer->m_isPlatformer || layer->m_gameState.m_isDualMode || (layer->m_level && layer->m_level->m_twoPlayerMode) ||
            layer->m_levelEndAnimationStarted) {
            return;
        }
        if (p1->m_isDead || !buf.ghost1 || buf.owner != layer) {
            preview.restart = true;
            return;
        }
        // the hidden players it plans with: 2 per step until all 112 are made (about 0.2 s)
        if (snapOwner != layer || snapAll.size() < static_cast<size_t>(SNAP_MAX + PF_SNAPS)) {
            makeSnapsUpTo(layer, 2);
            return;
        }
        if (!preview.indexed || buf.objIndex.empty()) {
            buildObjIndex(layer);  // the level's objects by x (once a level; it plans past what GD gives it)
            preview.indexed = true;
            return;
        }
        if (!buf.queue.empty()) {
            preview.restart = true;  // your delayed input is still to come: plan from after it
            return;
        }
        unsigned frame = CCDirector::get()->getTotalFrames();
        if (frame != preview.frame) {
            preview.frame = frame;
            preview.frameMs = 0.0;
        }
        double left = PREVIEW_FRAME_MS - preview.frameMs;
        if (left < 0.15) {
            return;
        }
        auto start = std::chrono::steady_clock::now();
        if (preview.restart || !route.active) {
            routeReset();
            routeStart(layer, p1);
            preview.restart = false;
            preview.origin = tickCount;
            if (!route.active) {
                return;
            }
        }
        // what autoplay changes for its own planning, kept as it was
        auto deadline = buf.simDeadline;
        bool deadlineOn = buf.simDeadlineOn;
        int reports = routeReports;
        routeReports = 1 << 20;  // its "route stuck" notes stay out of your console
        routeChunkTicks = PREVIEW_CHUNK;
        routeAheadTicks = PREVIEW_AHEAD;
        bool cut = false;
        while (left > 0.15 && route.active && !route.stuck) {
            buf.simDeadline = std::chrono::steady_clock::now() + std::chrono::microseconds(PREVIEW_STEP_US);
            buf.simDeadlineOn = true;
            buf.simAborted = false;
            bool more = true;
            if (pf.active) {
                pfStep(layer, p1);
            }
            else if (beam.active) {
                beamStep(layer, p1);
            }
            else if (route.sprinting) {
                routeSprintStep(layer, p1);
            }
            else {
                more = routeExtend(layer, p1);
            }
            if (buf.simAborted) {
                cut = true;
                break;
            }
            if (!more) {
                break;
            }
            double used = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
            left = PREVIEW_FRAME_MS - preview.frameMs - used;
        }
        routeChunkTicks = 240;
        routeAheadTicks = 2400;
        routeReports = reports;
        buf.simDeadline = deadline;
        buf.simDeadlineOn = deadlineOn;
        buf.simAborted = false;
        buf.clickExpired = false;
        sweepGhostLayer();
        if (cut) {
            ++preview.aborts;
            preview.restart = true;
        }
        double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (preview.frameMs <= 0.0) {
            ++preview.frames;
        }
        preview.frameMs += ms;
        preview.msTotal += ms;
        preview.msMax = std::max(preview.msMax, preview.frameMs);
    }

    // leaving the level: the planner lets go of it (the snapshots go with dropSnaps in onQuit)
    void routePreviewEnd() {
        if (preview.layer && !autoplay.active) {
            routeReset();
            buf.objIndex.clear();
        }
        preview = {};
    }

    std::string routePreviewSummary() {
        if (!buf.routePreview && preview.compared == 0) {
            return {};
        }
        int n = preview.compared;
        return fmt::format("route preview (test, changed nothing): {} clicks compared: {} at a timing it found working, {} earlier than "
                           "any that work, {} later | avg {:.1f}t from its pick | it needed no click: {} | not planned that far: {} | "
                           "it found no way: {} | cost {:.2f} ms a frame on average, most {:.2f} ms, {} steps cut off",
            n, preview.inside, preview.early, preview.late, n > 0 ? static_cast<double>(preview.offSum) / n : 0.0, preview.noneNeeded,
            preview.notReady, preview.stuck, preview.frames > 0 ? preview.msTotal / preview.frames : 0.0, preview.msMax, preview.aborts);
    }
