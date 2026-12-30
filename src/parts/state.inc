// part: state.inc - Constants, object type sets, the Buf state struct, tick scaling, the on-screen panel, and the log basics (LogCheck, FullLog, fullWrite, say).
// Included by main.cpp at this exact spot; the parts are one file split for reading, so the
// order they're included in matters (a function has to be declared before it's used).
    constexpr int HOOK_PRIORITY = -1000000;
    constexpr float TICK = 0.25f;
    constexpr size_t PANEL_LINES = 8;
    constexpr int SPIDER_LAND = 12;  // v2.15: ticks on a surface after a spider input = safe
    // v4.11: a landing only counts as safe once this many more ticks after it are survived (with
    // no input, or with a jump again right at the landing)
    constexpr int LANDING_SETTLE = 6;
    // v4.12: ticks a run has to live in a new mode after a mode portal to count as made it
    constexpr int PORTAL_SETTLE = 20;
    // v4.14: a wave turn that's already safe is never held back any more. Holding safe turns back
    // 3-8 ticks "to give your next turn more time" (v4.8) and the v4.12 "wave plan" moved 275 safe
    // turns in your last seven logs, most by 6 ticks, and broke your spam rhythm (worst on the
    // first taps after a respawn, before your rhythm is known again).
    // v4.28: except where you're known to hold longer than the turn lasts (turnMemory).
    // v4.13 Rescue: it only clicks for you when doing nothing crashes within this many ticks (it
    // used to from 24, ahead of your own click: in your v4.12 logs your press came 2-14 ticks after
    // it and the auto click's jump died), and only your press within RESCUE_COPY ticks after it
    // counts as your late copy of it (it ignored every press for 30 ticks)
    constexpr int RESCUE_MAX_IDLE = 16;
    constexpr int RESCUE_COPY = 6;

    constexpr uint64_t typeBit(GameObjectType type) {
        return 1ull << static_cast<int>(type);
    }

    // Objects the ghost always collides with.
    // v2.61: back to the v2.48 set (v2.49 left CollisionObject out; cube and wave got less consistent)
    constexpr uint64_t COLLIDING_TYPES = typeBit(GameObjectType::Solid) | typeBit(GameObjectType::Hazard) | typeBit(GameObjectType::Slope) |
                                         typeBit(GameObjectType::CollisionObject) | typeBit(GameObjectType::AnimatedHazard);

    constexpr uint64_t HAZARD_TYPES = typeBit(GameObjectType::Hazard) | typeBit(GameObjectType::AnimatedHazard);

    // Objects the ghost may also interact with when smart prediction is on.
    constexpr uint64_t INTERACT_TYPES =
        typeBit(GameObjectType::YellowJumpPad) | typeBit(GameObjectType::PinkJumpPad) | typeBit(GameObjectType::RedJumpPad) |
        typeBit(GameObjectType::GravityPad) | typeBit(GameObjectType::SpiderPad) | typeBit(GameObjectType::YellowJumpRing) |
        typeBit(GameObjectType::PinkJumpRing) | typeBit(GameObjectType::RedJumpRing) | typeBit(GameObjectType::GravityRing) |
        typeBit(GameObjectType::GreenRing) | typeBit(GameObjectType::DropRing) | typeBit(GameObjectType::CustomRing) |
        typeBit(GameObjectType::DashRing) | typeBit(GameObjectType::GravityDashRing) | typeBit(GameObjectType::SpiderOrb) |
        typeBit(GameObjectType::InverseGravityPortal) | typeBit(GameObjectType::NormalGravityPortal) |
        typeBit(GameObjectType::GravityTogglePortal);

    // Portals that change too much state to simulate: reaching one ends prediction as "safe".
    constexpr uint64_t STOP_TYPES =
        typeBit(GameObjectType::ShipPortal) | typeBit(GameObjectType::CubePortal) | typeBit(GameObjectType::BallPortal) |
        typeBit(GameObjectType::UfoPortal) | typeBit(GameObjectType::WavePortal) | typeBit(GameObjectType::RobotPortal) |
        typeBit(GameObjectType::SpiderPortal) | typeBit(GameObjectType::SwingPortal) | typeBit(GameObjectType::DualPortal) |
        typeBit(GameObjectType::SoloPortal) | typeBit(GameObjectType::TeleportPortal) | typeBit(GameObjectType::TeleportOrb);

    // v2.8: size portals are applied to the ghost instead of ending the prediction.
    // (Mirror portals only flip the screen, so the ghost simply ignores them.)
    constexpr uint64_t SIZE_TYPES = typeBit(GameObjectType::RegularSizePortal) | typeBit(GameObjectType::MiniSizePortal);

    // v4.24: the letter blocks. They only set something on the player that touches them: D (1755) lets a
    // wave slide along blocks, J (1813) stops a held jump from jumping again, S (1829) ends a dash,
    // H (1859) lets a cube bump its head without dying, F (2866) flips it there. The forecast left them
    // out, so a wave sliding along blocks was "crushed" in every one of its forecasts (Shadow KOCMOC
    // 27-28%: "crash in 11t" on turn after turn while you slid through).
    bool letterBlock(GameObject* object) {
        if (object->m_objectType != GameObjectType::Special) {
            return false;
        }
        switch (object->m_objectID) {
            // v4.27: and force blocks (2069) and circles (3645), which push you every tick you're in them
            case 1755: case 1813: case 1829: case 1859: case 2866: case 2069: case 3645: return true;
            default: return false;
        }
    }

    bool hasType(uint64_t mask, GameObject* object) {
        auto type = static_cast<unsigned>(object->m_objectType);
        return type < 64 && ((mask >> type) & 1);
    }

    float speedPortalValue(int id) {
        switch (id) {
            case 200: return 0.7f;   // slow
            case 201: return 0.9f;   // normal
            case 202: return 1.1f;   // fast
            case 203: return 1.3f;   // faster
            case 1334: return 1.6f;  // fastest
            default: return 0.f;
        }
    }

    struct Stage {
        bool enabled;
        int ticksAll;
        int ticksWave;
        bool custom;
    };

    constexpr Stage STAGES[] = {
        { true, 2, 2, false },
        { true, 4, 4, false },
        { true, 8, 8, false },
        { true, 16, 8, false },
        { true, 24, 12, false },
        { true, 32, 16, false },
        { true, 40, 16, false },  // v4.2: 10f (wave stays at 4f)
        { true, 48, 16, false },  // v4.2: 12f
        { true, 0, 0, true },
        { false, 0, 0, false },
    };
    constexpr int STAGE_COUNT = sizeof(STAGES) / sizeof(STAGES[0]);
    constexpr int STAGE_CUSTOM = STAGE_COUNT - 2;
    constexpr int STAGE_PRESETS = STAGE_COUNT - 2;  // the fixed presets come first

    struct QueuedInput {
        int ticksLeft;
        bool down;
        // v2.85 no-hitch: not an input yet, the search for it goes on when it comes due
        bool resume = false;
        int from = 0;      // first delay (from then) not tried yet
        int elapsed = 0;   // ticks since your click
        int resumes = 0;
        bool badLanding = false;  // v4.24: as you did it, it crashes right as it lands
        bool touchedDown = false;  // ...and it was back on the ground at some point
        bool needOrb = false;  // v4.25: the click was in an orb
        int idle = -1;     // v4.25: how long you live without pressing at all (-1 = not looked at)
        int base = -1;     // v4.24: how long pressing right then lives (it's a timing already tried)
        // v4.18 aim (see aimHeldPress): a held cube / ball press checks once, while it waits, where it
        // sits in the timings that make it
        int aimHorizon = 0;  // 0: no check
        int aimRelease = -1;
        int aimFrom = 0;     // ticksLeft when queued
        int aimMax = 0;      // the buffer's limit, in ticks from then
        float aimX = 0.f;
        // v4.21 between ticks (see refineSubTick): every whole-tick timing crashes, but the crash changes
        // between this tick and the next one, so a timing between them may make it
        int subHorizon = 0;  // 0: no check
        int subLo = 0;       // how long pressing at this tick lives
        int subHi = 0;       // how long pressing a tick later lives
        float frac = 0.f;    // the press lands this far into its tick
        // v4.26 spider and ball, also in a dual (see aimRoute): each timing from this one on. 0 not looked at,
        // 1 makes it, 2 doesn't, 3 makes it into a dead end, 4 makes it and a next click can too
        int routeHorizon = 0;  // 0: no check
        std::array<signed char, 17> route {};
        std::array<int, 17> routeLand {};  // the tick it lands (tickCount), -1: it ends another way
    };

    struct ObjSnapshot {
        GameObject* object;
        bool isActivated;
        EffectGameObject* effect;
        bool activated;
        bool byP1;
        bool byP2;
        bool animated = false;  // v2.84.6: m_animationTriggered (a pad's animation played)
    };

    struct Buffer {
        PlayerObject* ghost1 = nullptr;
        PlayerObject* ghost2 = nullptr;
        CCLayer* ghostLayer = nullptr;
        unsigned ghostLayerBase = 0;  // v2.24: children the ghost layer has right after the ghosts are made

        CCNode* panel = nullptr;
        CCLabelBMFont* panelTitle = nullptr;               // current stage
        std::vector<CCLabelBMFont*> panelLines;            // one label per log line (colored)
        bool panelOpen = false;  // closed by default, remembered for the session
        bool panelDirty = false; // v2.71: new log lines, the panel is redrawn once on the next step
        bool perfMode = false;   // v2.71: performance mode
        double userBudget = 6.0; // v2.75: the budget from the settings (budgetMs is this click's)
        bool autoBudget = true;  // v2.75: budget follows the frame rate
        std::unordered_set<GameObject*> simDisabled;  // v2.75: objects a toggle orb switched off in this prediction
        std::deque<std::string> logLines;

        bool simulating = false;
        bool injecting = false;
        bool ghostDied = false;
        bool ghostHitPortal = false;
        bool portalPredict = true;    // v2.79: the ghost takes mode portals instead of stopping there
        bool ghostSwitched = false;   // v2.79: the ghost changed mode through a portal in this run
        bool lastRunSwitched = false; // v2.83: the last finished run went through a mode portal
        bool ghostSolo = false;       // v2.84: a dual ghost went through a solo portal (only P1 goes on)
        bool simSecond = false;       // v2.85: ghost 2 is being simulated (dual from the start, or after a dual portal)
        bool noHitch = true;          // v2.85: a search that ran out of time goes on next tick
        std::vector<GameObject*> simEnabled;  // v2.85: switched-off objects a toggle switched on in this prediction
        std::unordered_set<GameObject*> simOn;  // v4.29: the same, for looking one up
        bool nextClick = true;        // v2.83: plan two clicks ahead
        bool realInput = false;
        bool appliedInput = false;
        bool isPlayer1 = true;

        bool enabled = true;
        int stage = 0;
        int ticksAll = 2;
        int ticksWave = 2;

        std::deque<QueuedInput> queue;
        int shift = 0;  // delay applied to inputs while the queue is active

        float tickLength = TICK;
        int sinceInput = 999;
        int rapid = 0;

        bool smart = true;
        bool console = false;
        double budgetMs = 6.0;
        bool practiceOnly = true;    // v2.1: only buffer in practice mode
        int groundHorizon = 130;     // v2.1: how far ahead cube/ball/spider predictions look
        int releaseShift = 0;        // v2.1: delay of the last delivered press, reused for its release
        int waveHorizon = 65;        // v2.2: how far ahead wave predictions look (mini = 15 less)
        bool assumeOrbs = true;      // v2.2: the ghost clicks every orb it touches ("calculation mode")
        bool held1 = false, held2 = false;   // button state the ghosts are meant to be in
        bool auto1 = false, auto2 = false;   // an orb auto-click is currently held on this ghost
        bool orbTiming = true;       // v2.26: orb clicks at specific timings inside the orb
        int orbClickDelay = 0;       // v2.26: ghost orb auto-clicks wait this many ticks into the orb
        int autoAt1 = -1, autoAt2 = -1;      // v2.26: tick a delayed orb auto-click fires (-1 none, -2 done)
        bool orbWasTiming = false;   // v2.26: the last orb save re-timed a press that was already in the orb

        bool tryBothOrbs = true;     // v2.4: if a run touches an orb and dies, retry with the other orb choice
        bool orbClick = true;        // v2.4: orb choice of the current run
        bool touchedOrb = false;     // v2.4: the current run touched an orb
        bool fullHorizon = false;
        bool checkManualWaveBounds = false;
        bool manualWaveExitedBounds = false;
        // v6 port (v3.6.x): Wide forecasts
        int landingGoal = -1;        // a cube landing only ends a forecast early from this tick on
        // v4.11 landing settle: the tick a run landed at when it then crashed within LANDING_SETTLE
        // ticks (-1 = it didn't), and per delay what this click's plain runs vouched for
        int settleLand = -1;
        // v4.24: what the forecast's object lists cost (see NearCache)
        long nearSeen = 0, nearKept = 0, nearHits = 0;
        std::vector<std::array<int, 4>>* recordTouch = nullptr;  // full log: orbs, pads and portals this forecast used (tick, id, x, y)
        bool addingObjects = false;  // the mod's own extra objects are being checked, not one of the game's lists
        int settleRejumps = 0;       // runs this click that only made it by jumping again right at landing
        std::array<int, 64> safeAtByDelay {};
        std::array<int, 64> safeWhyByDelay {};
        // v4.2 plan ahead (cube / ball / orbs, never wave or ship)
        bool planAhead = true;       // the setting
        bool fullLogOn = true;       // v4.7: the full log setting
        int lastBase = -2;           // v4.7: what pressing / releasing as you did would do (this click), -2 = not run
        int lastHorizon = 0;
        bool lastBaseCut = false;    // v4.13: lastBase is where it ran out of time, not a crash
        int lastNeedBy = -1;         // v4.8: safe only if your next input comes within this many ticks (wave)
        // v4.9: why the last forecast counted as safe (0 whole look-ahead, 1 landed / settled,
        // 2 reached the next orb, 3 a portal, -1 crashed; v4.13: -3 stopped early, alive at runSafeAt)
        // and at which tick (from now). safeWhyByDelay uses -2 for "no run for this delay".)
        int runSafeWhy = -1;
        int runSafeAt = 0;
        bool searchCut = false;      // v4.9: this click's search ran out of time
        bool planNow = false;        // on for the click being decided
        bool guideOn = false;        // v4.2 macro guide: the setting
        bool coreDone = false;       // v4.3: this click's save was finished in time (extras after it may run over)
        int leftGroundTick = -1;     // v3.7.4: first tick of the last run with the ghost off the ground
        bool killed = false;         // v3.7.5 killswitch: the whole mod hands your input straight to the game
        // v3.7.6 forecast extras (set by Wide / Straight-fly checks, read after simulate)
        bool extendFalls = false;    // keep going through a fall until the ghost lands or crashes
        int simExtra = 0;            // ticks added to the last run that way
        int switchTick = -1;         // tick the ghost took a mode portal in the last run
        int turnDir = 0;             // +1 / -1: world direction to watch the ghost turn toward
        int turnTick = -1;           // first tick (from the input on) it moved that way
        bool simDeadlineOn = false;  // stop a forecast mid-run at simDeadline
        bool simAborted = false;
        bool leftAlone = false;  // v4.16: this click was left alone (its spot's forecast went wrong earlier)
        float leftAloneX = 0.f;  // v4.18: where
        // v4.17 dash: the ghost lets go of a dash this many ticks after the press (-1: it holds it, v2.16)
        int dashLetGo = -1;
        int ghostDashStart = -1;     // the last forecast: tick its dash began (-1: no dash)
        bool dashCrashSeen = false;  // a forecast since this was cleared crashed while still dashing
        int dashCrashStart = -1;     // that forecast's dash start
        bool clickExpired = false;   // a forecast of this click ran out of time
        bool lateClicks = false;     // v4.23 Late clicks: see lateClickTick
        bool frozen = false;         // v4.23: this forecast leaves moving objects where they are now
        bool rescueArmed = false;    // Rescue: a fresh P1 press happened this attempt
        // v4.10 Wave wall rescue (strict, off by default): see tryWaveRescue
        bool waveRescue = false;
        bool waveRescued = false;    // it turned for you; your own matching input is already done
        bool waveRescueDown = false; // what it turned to (held / let go)
        int waveRescueClock = -100000;
        int lastAutoPoll = -1000;
        std::chrono::steady_clock::time_point simDeadline{};
        bool wideEnabled = false;
        int wideWindowMs = 500;
        bool shipGuard = false;      // v4.15: its switch is gone (wide.inc's guard)
        bool routePreview = false;   // v4.15: route planner in watch-only mode (see routePreviewTick)
        std::vector<int> const* plan = nullptr;  // v3.0 autoplay: ticks (from now) at which the ghost flips its button
        std::vector<std::pair<void*, int>> orbTouches;
        std::vector<int> orbTouchLast;  // v3.0 test 35: the last tick each of those orbs was still touched  // v3.0 test 8: orbs the planning ghost touched, and when    // v3.0 autoplay: only surviving the whole look-ahead counts (no "landed = safe")
        bool skipPress = false;      // v2.4: run without pressing anything (auto-release hold check)
        bool avoidMovers = true;     // v2.4: don't buffer when the ghost's path has moving objects
        bool sawMover = false;       // v2.4: a run this decision touched a moving object
        bool trackMovers = false;    // v2.5.1: watch objects only in this run (not in every search run)
        bool autoRelease = false;    // v2.4: wave auto-release (practice mode only)
        int autoWindow = 6;          // v2.4: hold must die within this many ticks to auto-release
        bool autoReleased = false;   // v2.4: we released for you; your real release is swallowed
        bool autoClick = false;      // v2.80: click for you at the last moment when you didn't
        bool autoClicked = false;    // v2.80: we clicked for you; your own late click is swallowed
        bool autoSwallowing = false; // v4.13: your press was taken as its copy, so its release is too
        bool autoHoldYours = false;  // v4.13: ...and the auto click stays held until that release
        int autoClickTick = 0;       // v2.80: when that was
        PlayLayer* owner = nullptr;  // v2.86: the level the mod has set up (null while one loads)
        int spamGap = 16;            // v2.5.2: inputs closer than this (ticks) count toward wave spam
        int spamStreak = 3;          // v2.58: this many fast inputs in a row = spam (was fixed at 3)
        bool waveMargin = true;      // v2.10: center wave saves in the safe window (1 tick of room)
        bool waveV46 = false;        // v2.7: use the old v4.6 wave rules instead of the cube-style ones
        bool orbAlign = true;        // v2.6: hold an early press back until the ghost is inside the orb
        bool orbAlignGround = false; // v2.11.1: also align presses made on the ground (jumps)
        bool ignoreTouching = true;  // v2.31: hazards you touch right now without dying can't kill the ghost
        bool haveRealRect = false;
        bool haveStartRects = false;  // v2.78.1: realRect1/2 hold where you are as this prediction starts (portal check)
        CCRect realRect1, realRect2;  // your hitboxes when the prediction starts
        std::unordered_set<GameObject*> harmless;  // hazards on you at the start of this prediction
        std::unordered_set<GameObject*> portalsDone[2];  // v4.27: portals each hidden player has been through in this one
        PlayerObject* startP1 = nullptr;  // v4.27: who this prediction started from
        PlayerObject* startP2 = nullptr;
        int baseEscape = -1;         // v2.36: press-now run only survives if you react by this tick
        int baseCrash = -1;          // v2.36: ...otherwise it crashes here
        bool lowLatency = false;     // v2.35: never chain delays, small budget and max delay
        bool explain = false;        // v2.33: log why an input was passed through untouched
        bool deathLog = false;       // v2.32: log what kills the press-now ghost on every no-save
        bool captureKiller = false;  // v2.30: record what kills the ghost in the press-now run
        bool baseTouchedDown = false;  // v2.63: the press-now ghost was back on the ground at some point
        bool killerSeen = false;
        int killerTick = -1;
        int killerId = 0, killerType = -1;
        GameObject* killerObj = nullptr;  // v4.6
        // v4.6: an object that hit the ghost on its first tick while you're fine (a forecast error):
        // left out of this click's forecasts for their first few ticks
        GameObject* graceObj = nullptr;
        int graceUntil = 0;
        long movedAdded = 0;              // v4.6: moved objects added to the ghost's collision check (this click)
        long movingMax = 0;               // v4.6: most moving objects one forecast of this click followed
        // v4.8: where a click's forecast time went (microseconds): moving objects, collision
        // checks, the player's own physics, and setting each forecast up
        double tObjects = 0.0, tCheck = 0.0, tStep = 0.0, tSetup = 0.0;
        double tickCostUs = 0.0;          // v4.8: recent cost of one forecast step in this level
        int horizonCut = 0;               // v4.8: the look-ahead this click was cut to (0 = not cut)
        bool killerNoTouch = false, killerDisabled = false;
        CCRect killerRect, ghostDeathRect;
        bool killerGhost2 = false;   // v4.13: the ghost that died was player 2's
        bool robustSaves = true;     // v2.28: a save must also survive with you slightly off
        float ghostShiftX = 0.f;     // v2.28: horizontal offset applied to the ghost's start
        int lateCrash = 90;          // v2.27: cube / ball crashes after this many ticks aren't this click's (0 = off)
        bool predictMovers = false;  // v2.27: move objects along their current motion during predictions
        bool observeMovers = false;  // v4.4 (Plan ahead): the same for objects no known trigger moves
        bool predictTriggers = true; // v2.81: objects that a move trigger ahead will start moving
        int triggersAhead = 0;       // v2.81: move triggers the last prediction looked at (explain log)
        bool shipBuffer = false;     // v2.25: buffer ship inputs too
        int shipSpamGap = 6;         // v2.44: ship feathering is normal control, only taps closer than this are spam
        int shipMaxDelay = 2;        // v2.25: ship's own max delay (240/s ticks)
        // v2.88 per-mode frames (menu's Custom tab): each game mode's own max delay, in 240/s
        // ticks, used instead of the stage's when on. Order: MODE_NAMES.
        bool perMode = false;
        std::array<int, 8> modeTicks { 40, 4, 40, 40, 20, 40, 40, 40 };
        // v3.0 Modes page: bit (mode * 2 + mini) set = that mode isn't buffered at all (raw clicks)
        uint32_t modeOff = 0;
        bool perfLog = false;        // v2.21: log time / runs / ghost ticks per click
        int simRuns = 0;             // v2.21: predictions run for the current click
        long simTicks = 0;           // v2.21: ghost ticks stepped for the current click
        bool cbfSync = true;         // v2.18: line the ghost up with Click Between Frames' mid-tick clicks
        float pressFrac = 0.f;       // v4.21: the forecast's held press lands this far into its tick (0 = at its start)
        float subShift = 0.f;        // v4.21: how far you were moved along before a mid-tick held press, this tick
        float subCut = 0.f;          // v4.21: the part of this tick already used up by it
        float firstStep = 1.f;       // v2.18: fraction of a tick the ghost's first step lasts
        bool inRealUpdate = false;   // v2.18: inside P1's physics step (a CBF click lands here)
        float tickStartX = 0.f;      // v2.18: P1's x at the start of the current tick
        float tickDx = 0.f;          // v2.18: how far P1 moved in the last full tick
        bool dashAutoRelease = false;  // v2.16: let go of a dash for you when it would crash
        bool autoDash = false;       // v2.16: the current auto-release ended a dash
        std::unordered_set<GameObject*> orbsUsed;  // v2.16: orbs the ghost actually used this run
        // v4.20: orbs you (player 1 / player 2) really used this attempt. The ghost starts where you are,
        // often still inside the orb you just clicked, and it may not use that orb again: the game doesn't
        // let you (unless the orb is set to multi activate).
        std::unordered_set<GameObject*> realOrbs[2];
        // v4.25: the tick you used each orb, pad and portal at (see ghostSpent), and what Late clicks needs to
        // play the last few ticks again: from which tick on what you used counts as not used yet, and what
        // the replay itself used on the way
        std::unordered_map<GameObject*, int> realUsedAt[2];
        int replayFrom = INT_MAX;
        std::vector<GameObject*> const* replayUsed = nullptr;
        std::vector<GameObject*>* recordUsed = nullptr;
        int autoOrbTick = -1;        // v4.20: first tick the current run clicked an orb for you (the forecast's guess)
        bool moreTime = true;       // v2.43: at spots you keep dying, delay to give you more time
        bool ballSmart = true;       // v2.45: ball landing rules + spam guard
        bool swingSmart = true;      // v2.51: swing "could you have flipped back" scoring + spam guard
        bool train = false;          // v2.51: training mode: predict, never delay, show how early you were
        bool perLevel = true;        // v2.51: stage + switches remembered per level
        bool heatmap = true;         // v2.51: death marks on the progress bar
        bool saveDing = true;        // v2.56: ding when a click is saved
        CCLabelBMFont* hintLabel = nullptr;  // v2.51: training hint ("2t early")
        CCDrawNode* heatNode = nullptr;      // v2.51: death marks on the progress bar
        bool ufoSmart = true;        // v2.40: UFO landing + "could you have flapped again" scoring
        bool spiderSmart = true;     // v2.15: spider-aware landing + "could you have flipped back" scoring
        int retapAt = -1;            // v2.15: ticks after the input at which the ghost taps again (-1 = never)
        bool robotSmart = true;      // v2.12: robot presses count as safe if some hold length survives
        bool robotAutoRelease = false;  // v2.12: robot auto-release (practice mode only)
        bool autoNormalRuns = false; // v2.14: let auto-release work outside practice too
        CCLabelBMFont* autoTag = nullptr;  // v2.14: on-screen "AUTO-RELEASE ON" tag
        CCLabelBMFont* watermark = nullptr;  // v2.46: always-on "Click Before Frames" label while the buffer is on
        bool usedThisAttempt = false;      // v2.46: the buffer was on at some point of this attempt
        bool learn = true;           // v2.13: per-level memory learned from your runs
        bool fullState = true;       // v2.11.1: copy the full v2.8 player state into the ghost
        int orbWindow = 16;          // v2.6: how far ahead (ticks) an orb may be for that
        int simTick = 0;             // v2.6: tick of the current run
        int firstOrbTick = -1;       // v2.6: first tick the current run touched an orb
        int lastOrbTick = -1;        // v2.78: last tick the current run was inside an orb
        bool orbAfterFirst = false;  // v2.78: orb alignment: once your click used an orb, click the later ones too
        bool laterOrbTouched = false;  // v2.78: the run reached another orb after the one your click used
        int orbUsedTick = -1;        // v2.6: first tick the current run actually used an orb
        GameObject* orbUsedRing = nullptr;  // v4.29: that orb
        int laterOrbTick = -1;       // v4.4: first tick the run touched an orb after the one it used
        bool trackClear = false;     // v4.4: measure how close the run passes hazards
        float minClear = 1e9f;       // v4.4: the closest the last run got to a hazard (units, 0 = touching)
        bool trustOrbAligned = false;  // v4.4: the save being checked is an orb alignment (your click is the orb click)
        // v4.4 (Plan ahead): a forecast for your click ends at the next orb it reaches alive (that
        // orb is your next click, not this one's job)
        bool orbGoal = false;
        int goalAfter = 0;           // orbs touched up to this tick belong to the click itself
        int goalTick = -1;           // the tick the run reached a new orb
        std::vector<GameObject*> pressRings;
        // v4.5 (Plan ahead): the run goes on through that orb without clicking it, to see how long
        // you're inside it; then the orb is clicked at a few times inside that stretch (separate
        // runs), and the input only counts as safe if one of those makes it
        GameObject* goalRing = nullptr;
        int goalLastTouch = -1;      // last tick the run was inside that orb
        int goalEnd = -1;            // the run left it (or crashed) after this tick
        int goalClickAt = -1;        // this run clicks that orb at this tick ...
        GameObject* branchRing = nullptr;  // ... this orb
        int goalTap = 12;            // how long that click is held
        int goalAfterMin = -1;       // orb alignment: orbs touched up to here are the aligned click's own
        int aheadFails = 0;          // runs that reached the next orb, but no click inside it made it
        bool driftCheck = false;     // v2.4: log how far the real player strays from the prediction
        std::vector<CCPoint>* recordPath = nullptr;  // v2.4: ghost1 positions of the current run
        std::vector<std::array<float, 3>>* recordNotes = nullptr;  // v4.13: and its state (LogCheck::notes)
        bool showPath = false;       // v2.11: draw the predicted path (F10)
        CCDrawNode* pathNode = nullptr;  // v2.11: owned by the level's object layer
        // v3.0 test 26: spots where autoplay really died although the ghost thought it was safe
        // (something the ghost can't see). Its ghost counts touching them as a death.
        std::vector<CCRect> autoDangers;
        // v3.0 test 27, the route: a prediction can start from a saved hidden-player state further
        // along (simFrom, simOffset ticks from now) instead of from you, and save states on the way
        PlayerObject* simFrom = nullptr;
        bool simFromHeld = false;
        int simOffset = 0;
        int cpEvery = 0;
        void (*cpSink)(int, PlayerObject*, bool) = nullptr;
        std::vector<CCPoint> const* crossPos = nullptr;  // the route's positions (for triggers it already passed)
        int crossBase = 0;                               // crossPos[k] is after tick crossBase + k (from now)
        // v3.0 test 27: GD only gives a player the objects near the camera; a hidden player past the
        // screen gets the rest from this index of the level (built when autoplay starts)
        bool offscreenFill = false;
        std::unordered_map<int, std::vector<GameObject*>> objIndex;
        std::unordered_set<GameObject*> seenThisCheck;
        bool inCheck = false;
        // v3.0 test 45: wave / ship routes stay in a band around where the stretch starts (leaving it
        // counts as a death in the route's tests), so the route flies steadily instead of to the
        // top and bottom of every corridor
        // v3.0 test 50: the floor / ceiling a mode portal puts around you (ship, UFO, wave, swing,
        // ball, spider), for the route's ghost: two invisible solid slabs it collides with
        bool gBounds = false;
        float gBoundLo = 0.f, gBoundHi = 0.f;
        bool simFromBounds = false;
        float simFromLo = 0.f, simFromHi = 0.f;
        GameObject* boundSlabs[2] = { nullptr, nullptr };
        int portalLogs = 0;
        bool yBand = false;
        float yBandCenter = 0.f;
        float yBandHalf = 0.f;
        bool postCollisionSeen = false;  // test 33: GD called postCollision inside this collision check
        long long offscreenAdded = 0;    // objects the index added (shown at a death)
        long long offscreenFallback = 0; // ...of those, added after the check (postCollision never came)
        int pathHoldUntil = 0;       // v2.65: live path waits while a click's path is on screen

        std::unordered_set<GameObject*> simUsed;
        std::vector<ObjSnapshot> snapshots;
    } buf;

    std::string stageText();
    std::string guideStatus();  // v4.2 macro guide
    void forgetMoveTriggers();

    // v2.23 unlocked FPS: GD runs round(max(1, frameTime * 240)) physics steps per frame,
    // so only 60 / 120 / 240 FPS give 240 steps a second (144 FPS -> 288, 360 FPS -> 360).
    // Every window in this mod was written in 240-per-second ticks, so at other frame rates
    // it covered the wrong amount of time (at 360 FPS the cube's look-ahead ended before a
    // jump could land, so every click looked like a death). `st()` converts a 240-tick
    // amount into physics steps at the current rate. At 60 / 120 / 240 FPS it changes nothing.
    float stepScale() {
        float dt = buf.tickLength;
        if (!(dt > 0.001f && dt < 2.f)) {
            return 1.f;
        }
        return std::clamp(TICK / dt, 0.25f, 8.f);
    }

    // alpha.18: the TPS a macro was made at, used while autoplay plays it (0: the setting). A macro
    // played at its own TPS is played by time like on the bot that made it (Grief at 360: past 36%,
    // where played by position at 240 it died)
    int tpsOverride = 0;

    int st(int ticks240) {
        if (ticks240 <= 0) {
            return ticks240;
        }
        return std::max(1, static_cast<int>(std::lround(ticks240 * stepScale())));
    }

    // v2.4 moving-object guard: last known position of each object the ghost collided with.
    struct Watched {
        double x;
        double y;
        int movedTick;
        double vx = 0.0;  // v2.27: movement per physics step while it's moving
        double vy = 0.0;
        double pvx = 0.0;  // v2.68: the step before (curved paths: how the direction turns)
        double pvy = 0.0;
        double rot = 0.0;  // v2.68: rotation, and how much it turns per step
        double vrot = 0.0;
    };
    constexpr int MOVER_TICKS = 120;
    constexpr size_t WATCH_LIMIT = 4096;
    std::unordered_map<GameObject*, Watched> watched;

    // v2.4 drift check: the recorded ghost run for your last input and how far you strayed.
    struct Drift {
        std::vector<CCPoint> path;
        bool active = false;
        int index = -1;
        int compared = 0;
        float maxErr = 0.f;
        int maxAt = 0;
    } drift;

    constexpr float PANEL_W = 320.f;
    constexpr float PANEL_H = 178.f;

    // Log line colors: saves green, orbs cyan, auto-release purple, misses grey,
    // budget / skips orange, drift yellow.
    ccColor3B lineColor(std::string const& line) {
        auto starts = [&](char const* prefix) { return line.rfind(prefix, 0) == 0; };
        if (starts("SAVED") || starts("MORE TIME")) return { 120, 255, 140 };
        if (starts("ORB") || starts("orb")) return { 90, 220, 255 };
        if (starts("AUTO")) return { 200, 150, 255 };
        if (starts("no save")) return { 175, 175, 190 };
        if (starts("skip") || starts("prediction budget")) return { 255, 180, 80 };
        if (starts("drift")) return { 255, 240, 150 };
        if (starts("ghost killed") || starts("  hitbox")) return { 255, 120, 120 };
        if (starts("perf")) return { 150, 200, 255 };
        if (starts("Stage") || starts("v2") || starts("path") || starts("Click") || starts("CBF")) return { 255, 215, 90 };
        if (starts("pass")) return { 140, 150, 170 };
        if (starts("memory")) return { 255, 150, 220 };
        if (starts("console")) return { 150, 255, 200 };
        return { 255, 255, 255 };
    }

    // In-game console (F9): current stage + the same live log the Windows console shows.
    // Hidden by default; only touched when open, so it costs nothing while closed.
    void refreshPanel() {
        if (!buf.panel) {
            return;
        }
        buf.panel->setVisible(buf.panelOpen);
        if (!buf.panelOpen) {
            return;
        }
        buf.panelTitle->setString(stageText().c_str());
        buf.panelTitle->limitLabelWidth(PANEL_W - 20.f, 0.4f, 0.2f);
        size_t first = buf.logLines.size() > buf.panelLines.size() ? buf.logLines.size() - buf.panelLines.size() : 0;
        for (size_t i = 0; i < buf.panelLines.size(); ++i) {
            auto* label = buf.panelLines[i];
            size_t at = first + i;
            if (at < buf.logLines.size()) {
                auto const& line = buf.logLines[at];
                label->setString(line.c_str());
                label->setColor(lineColor(line));
                label->limitLabelWidth(PANEL_W - 20.f, 0.55f, 0.3f);
            }
            else {
                label->setString("");
            }
        }
    }

    // Log line -> in-game panel history, plus the Windows console if enabled.
    // (Formatting a short string is cheap; it was the synchronous console writes
    //  that hitched, and those still only happen with the console setting on.)
    // v2.29: the full log (not just the 8 lines on screen) for the F8 export, with the
    // physics step each line happened on.
    constexpr size_t EXPORT_LINES = 400;
    std::deque<std::string> exportLines;
    int logClock = 0;  // physics steps since the level started, kept by the update hook

    // v4.7 full log: everything the buffer does in a level, written to logs/full as you play:
    // every input (where you were, what was done with it, what pressing as-is would have done,
    // what it cost), every save / no save line, every death and attempt, the settings, and a
    // summary when you leave. One file per level visit, the newest 40 kept.
    struct FullLog {
        std::shared_ptr<std::ofstream> out;  // v4.22: only touched by the log's own thread once open
        std::string pend;  // v4.14: written to disk only at deaths / level end, never during a click
        bool open = false;
        long bytes = 0;
        int sinceFlush = 0;
        int inputs = 0, held = 0, saves = 0, noSaves = 0, slow = 0, timeouts = 0, deaths = 0, attempts = 0, completes = 0;
        double msSum = 0.0, msMax = 0.0;
        std::map<int, int> deathPct;  // whole percent -> deaths there
        int attemptInputs = 0, attemptHeld = 0;
        int lastInputClock = -1;
        int lastNeedBy = -1;  // v4.8
        std::string lastInput;
        // v4.9: the last input that mattered, for telling what caused a death
        int lastKind = 0;     // 0 none yet, 1 not checked (assistance off / ship), 2 safe as you did it, 3 crash as you did it, 4 held back
        int lastCrash = -1;   // as you did it: crashes this many ticks after your click
        bool lastCut = false; // its search ran out of time
        bool lastLeftAlone = false;  // v4.16: it was left alone (untrusted spot)
        int lastNo = 0;       // its input number
        int checkNo = 0;      // the input the running forecast check belongs to
        int checks = 0, checksOff = 0;
        int waveRescues = 0, waveRescueDeaths = 0;  // v4.10
        int lateFixed = 0, lateNot = 0, lateDeaths = 0;  // v4.23: late clicks fixed, not fixable, deaths within 60t of a fix
        // v4.10: the input the cause is judged from (an unjudged cube release doesn't move it)
        int lastMatterClock = -1;
        int lastHorizonT = 0;  // its forecast's look-ahead, counted from your click
        // v4.10: how far off each checked forecast got at most: <=2, <=4, <=8, >8 units
        // ([0] cube-like modes, [1] wave / ship)
        int errHist[2][4] = {};
        std::map<std::string, int> causes;
        std::map<std::string, std::map<int, int>> causePct;
    } fullLog;
    constexpr long FULL_LOG_CAP = 16L * 1024L * 1024L;

    // v4.9 full log: the forecast of what was done with your input (as you did it, or the held
    // timing) is compared with what really happens until your next input. A death can then be
    // told apart: the forecast was wrong, your click came too late, your next click was missing.
    struct LogCheck {
        bool active = false;
        std::vector<CCPoint> path;
        int index = 0;
        int limit = 0;
        float maxErr = 0.f;
        int offAt = -1;     // first tick it was more than 8 units off (-1 = never)
        int compared = 0;
        int safeWhy = -1;   // as buf.runSafeWhy
        int safeAt = 0;     // ticks after your click (with a crash: the tick it crashes)
        bool recorded = false;
        bool steered = false;  // v4.10: wave / ship (the forecast assumes no next input)
        float clickX = 0.f;    // v4.14: where the click was made
        bool distrusted = false;
        int wrongAt = -1;      // v4.14: first tick (within 30) it was clearly wrong: > 12 units, or a
        float wrongErr = 0.f;  // different mode / size / gravity while more than 8 units off
        // v4.13: the ghost's state at each recorded tick (vy, mode, size, gravity), and yours and
        // the forecast's where it first went off, so a check line says what differed
        std::vector<std::array<float, 3>> notes;  // vy, mode code, flags (1 upside down, 2 mini)
        std::vector<std::array<int, 4>> touch;  // v4.24: what the forecast used on its way (tick, id, x, y)
        std::array<float, 3> offYou {}, offGhost {};
        CCPoint offYouPos, offGhostPos;
        // v4.15: a teleport one side has and the other doesn't (a teleport portal or trigger the
        // forecast didn't model) ends the check there instead of counting as the click's forecast
        // being wrong. Slaughterhouse 13%: matched for 45t, then 390 units apart in one tick.
        CCPoint lastReal;
        bool haveLast = false;
        int teleportAt = -1;
        float teleportDist = 0.f;
        // v4.18: the forecast lets go of a press here (its tap). If the game is still holding after
        // that, a cube re-jumps when it lands and the forecast doesn't: a gap from then on is your
        // longer hold, not the forecast being wrong. Shadow KOCMOC 4.7%: you held 45t, re-jumped on
        // landing at t21, and that spot (the second set of mini double spikes) was left alone for the
        // session; you died there 4 more times with nothing held back.
        int releaseAt = -1;
        bool heldPast = false;
        int heldAt = -1;
    } logCheck, logPending;

    // v4.15: one tick where you (or the forecast) moved this far while the other moved little,
    // right after they matched, is a teleport, not the click's forecast going wrong
    constexpr float TELEPORT_JUMP = 90.f;
    constexpr float TELEPORT_CALM = 30.f;
    bool teleportedApart(CCPoint youPrev, CCPoint youNow, CCPoint ghostPrev, CCPoint ghostNow, float prevErr) {
        if (prevErr > 8.f) {
            return false;
        }
        float you = ccpDistance(youPrev, youNow);
        float ghost = ccpDistance(ghostPrev, ghostNow);
        return (you > TELEPORT_JUMP && ghost < TELEPORT_CALM) || (ghost > TELEPORT_JUMP && you < TELEPORT_CALM);
    }  // the running check, and the one this click just recorded

    std::array<float, 3> playerNote(PlayerObject* p) {
        float mode = p->m_isDart ? 1.f : p->m_isShip ? 2.f : p->m_isBird ? 3.f : p->m_isBall ? 4.f : p->m_isRobot ? 5.f
            : p->m_isSpider ? 6.f : p->m_isSwing ? 7.f : 0.f;
        float flags = (p->m_isUpsideDown ? 1.f : 0.f) + (p->m_vehicleSize < 0.9f ? 2.f : 0.f);
        return { static_cast<float>(p->m_yVelocity), mode, flags };
    }

    void logCheckStep(PlayerObject* real) {
        if (!logCheck.active) {
            return;
        }
        if (logCheck.index >= 0) {
            if (logCheck.index >= logCheck.limit || logCheck.index >= static_cast<int>(logCheck.path.size())) {
                logCheck.active = false;
                return;
            }
            float err = ccpDistance(real->getPosition(), logCheck.path[logCheck.index]);
            // v4.17: you and the forecast start from the same spot, and no forecast error opens a gap of
            // 30+ units in one tick: that's a teleport or a respawn (Fiberglass: "174 units off 0t after a
            // click", "71 units off 0t", "49 units off 0t", each leaving the spot alone for the session)
            if (!logCheck.haveLast && err > TELEPORT_CALM) {
                logCheck.teleportAt = logCheck.index;
                logCheck.teleportDist = err;
                logCheck.active = false;
                return;
            }
            if (logCheck.haveLast && logCheck.index > 0 && logCheck.offAt < 0 &&
                teleportedApart(logCheck.lastReal, real->getPosition(), logCheck.path[logCheck.index - 1], logCheck.path[logCheck.index],
                    ccpDistance(logCheck.lastReal, logCheck.path[logCheck.index - 1]))) {
                logCheck.teleportAt = logCheck.index;
                logCheck.teleportDist = err;
                logCheck.active = false;  // compared up to here; the rest isn't about the click
                return;
            }
            if (logCheck.releaseAt >= 0 && logCheck.index > logCheck.releaseAt && buf.appliedInput) {
                logCheck.heldPast = true;  // v4.18
            }
            if (logCheck.heldPast && err > 8.f && logCheck.offAt < 0) {
                logCheck.heldAt = logCheck.index;  // v4.18: your longer hold, not a wrong forecast
                logCheck.active = false;
                return;
            }
            logCheck.lastReal = real->getPosition();
            logCheck.haveLast = true;
            logCheck.maxErr = std::max(logCheck.maxErr, err);
            if (logCheck.wrongAt < 0 && logCheck.index <= st(30) && err > 8.f) {
                bool differs = false;
                if (logCheck.index < static_cast<int>(logCheck.notes.size())) {
                    auto you = playerNote(real);
                    auto const& g = logCheck.notes[logCheck.index];
                    differs = you[1] != g[1] || you[2] != g[2];
                }
                // v4.19: a mode / size / gravity change a tick or two off from the game's no longer
                // switches the spot off on its own: in your Dec 23 Kyouki run, 20 of the 25 checks that
                // switched spots off were 8-12 units off with the mode or gravity changed on a different
                // tick, and 28 deaths came with those spots left alone. Over 12 units still counts, and a
                // save you die right after still switches its spot off (v4.17).
                (void)differs;
                if (err > 12.f) {
                    logCheck.wrongAt = logCheck.index;
                    logCheck.wrongErr = err;
                }
            }
            if (err > 8.f && logCheck.offAt < 0) {
                logCheck.offAt = logCheck.index;
                logCheck.offYou = playerNote(real);
                logCheck.offYouPos = real->getPosition();
                logCheck.offGhostPos = logCheck.path[logCheck.index];
                if (logCheck.index < static_cast<int>(logCheck.notes.size())) {
                    logCheck.offGhost = logCheck.notes[logCheck.index];
                }
            }
            ++logCheck.compared;
        }
        ++logCheck.index;
    }


    // v4.23 Late clicks (lateClickTick in rescue_tick.inc, rules in src/late_click.hpp)
    std::unordered_map<int, int> lateBad;    // slice -> deaths right after a fix there, this session
    struct {
        bool active = false;
        int slice = 0;
        int tick = 0;
        int inputs = 0;  // your inputs by then
    } lateWatch;
    struct {             // your click that crashes and that no later timing saves
        bool active = false;
        bool down = false;
        bool mid = false;    // it came partway through a tick (Click Between Frames)
        int tick = 0;
        int inputs = 0;
        int base = 0;        // it crashes this many ticks after it
        int horizon = 0;
        int from = 0;        // the next earlier moment to try
        int waited = 0;      // v4.26: ticks it was held for a search that found nothing
        bool look = true;    // false: only put it back to when you made it
        int goal = 0;        // v4.28 wave: safe, but it doesn't last (turnWant): the least that's clearly better
        int full = 0;        // and how long it should last
        int best = 0;        // v4.28: the longest any earlier moment lived so far, if none makes it all the way
        int bestTick = 0;
        int tried = 0;
        int firstTick = 0;   // v4.30 wave: the first earlier moment that made it, but didn't last
    } lateAsk;
    constexpr int ORB_LIVED = 72;  // ticks after an orb you have to live for it to have worked out
    basu::OrbMemory orbMemory;                  // v4.29: which orbs worked out, and which are decoys
    std::vector<basu::KillSpot> killSpots;      // v4.29: where something killed you
    long killSpotHits = 0;
    long wokeHits = 0;    // forecasts that hit something a trigger ahead switches on
    GameObject* killSpotObject(basu::KillSpot const& k) {
        return static_cast<GameObject*>(const_cast<void*>(k.object));
    }
    int recentGaps[3] = { 1000, 1000, 1000 };  // ticks between your last inputs, newest first (pushGap)
    basu::TurnMemory turnMemory;  // v4.28: how long you hold each wave turn, by place
    struct {             // you've hit something, and your click may be just coming (see lateHoldDeath)
        bool active = false;
        bool over = false;   // no more waiting
        int tick = 0;
        GameObject* object = nullptr;
        PlayerObject* player = nullptr;  // v4.26: which of you hit it
    } lateGrace;
    int lateLag = 0;         // this death was held back this many ticks (what's judged by it counts from the crash)
    int lateAfter = -1;      // this click came this many ticks after the crash (-1: before it)

    // v4.22: how long the mod itself works on the game's thread, and what a respawn costs, in real
    // time (every other time in the log is in ticks, so a stutter never showed in it)
    using WallClock = std::chrono::steady_clock;
    double msSince(WallClock::time_point t) {
        return std::chrono::duration<double, std::milli>(WallClock::now() - t).count();
    }
    struct {
        int depth = 0;
        double frame = 0.0;               // ms of the mod's work since the last frame started
        WallClock::time_point lastFrame {};
        bool haveFrame = false;
        bool dead = false;                // from your death until 30 ticks into the next attempt
        WallClock::time_point diedAt {};
        double worst = 0.0, worstMod = 0.0;  // the longest frame since then, and the mod's part of it
        double wait = -1.0, restart = 0.0, restartGame = 0.0;
        int reportTick = -1;
        int slowFrames = 0;
        int lastSlow = -100000;
    } wall;
    struct ModWork {  // counts the outermost piece of the mod's work once
        WallClock::time_point start {};
        ModWork() {
            if (wall.depth++ == 0) {
                start = WallClock::now();
            }
        }
        ~ModWork() {
            if (--wall.depth == 0) {
                wall.frame += msSince(start);
            }
        }
    };

    void fullWrite(std::string const& line) {
        if (!fullLog.open || fullLog.bytes > FULL_LOG_CAP) {
            return;
        }
        // v4.14: kept in memory and written out at the next death (or level end). A disk write
        // inside a click could stall it: one Fiberglass click took 98.5 ms with about 1 ms of
        // forecasting in it.
        fullLog.pend.append(line);
        fullLog.pend.push_back('\n');
        fullLog.bytes += static_cast<long>(line.size()) + 1;
        if (fullLog.bytes > FULL_LOG_CAP) {
            fullLog.pend.append("(log full at 16 MB: nothing more is written)\n");
        }
    }

    // v4.22: the log is written by a thread of its own. It was written on the game's thread at every
    // death (v4.14 moved it there out of clicks, after one write stalled a click for 98 ms), so a slow
    // disk or a virus scan froze the game right as you died, before the respawn. The thread and its
    // queue live until the game closes (never joined: that can hang while a Windows game shuts down).
    class LogWriter {
        struct Job {
            std::shared_ptr<std::ofstream> out;  // the last job holding a file closes it
            std::string text;
        };
        std::mutex m_lock;
        std::condition_variable m_wake;
        std::deque<Job> m_jobs;

        void run() {
            while (true) {
                Job job;
                {
                    std::unique_lock<std::mutex> lock(m_lock);
                    m_wake.wait(lock, [this] { return !m_jobs.empty(); });
                    job = std::move(m_jobs.front());
                    m_jobs.pop_front();
                }
                if (job.out && !job.text.empty()) {
                    job.out->write(job.text.data(), static_cast<std::streamsize>(job.text.size()));
                    job.out->flush();
                }
            }
        }

    public:
        LogWriter() {
            std::thread([this] { run(); }).detach();
        }
        static LogWriter& get() {
            static auto* writer = new LogWriter();
            return *writer;
        }
        void add(std::shared_ptr<std::ofstream> out, std::string text) {
            {
                std::lock_guard<std::mutex> lock(m_lock);
                m_jobs.push_back({ std::move(out), std::move(text) });
            }
            m_wake.notify_one();
        }
    };

    void fullFlush() {
        if (!fullLog.pend.empty() && fullLog.out) {
            LogWriter::get().add(fullLog.out, std::move(fullLog.pend));
        }
        fullLog.pend.clear();
        fullLog.sinceFlush = 0;
    }

    template <class... Args>
    void say(fmt::format_string<Args...> f, Args&&... args) {
        auto msg = fmt::format(f, std::forward<Args>(args)...);
        exportLines.push_back(fmt::format("[{:>6}] {}", logClock, msg));
        if (fullLog.open) {
            fullWrite(exportLines.back());
            if (msg.starts_with("SAVED")) ++fullLog.saves;
            if (msg.starts_with("WAVE RESCUE: turned")) ++fullLog.waveRescues;
            else if (msg.starts_with("LATE CLICK: counted")) ++fullLog.lateFixed;
            else if (msg.starts_with("LATE CLICK: not")) ++fullLog.lateNot;
            else if (msg.starts_with("no save")) ++fullLog.noSaves;
            else if (msg.starts_with("slow click")) ++fullLog.slow;
            else if (msg.starts_with("time limit")) ++fullLog.timeouts;
            if (msg.starts_with("prediction budget hit")) buf.searchCut = true;
        }
        while (exportLines.size() > EXPORT_LINES) {
            exportLines.pop_front();
        }
        buf.logLines.push_back(msg);
        while (buf.logLines.size() > PANEL_LINES) {
            buf.logLines.pop_front();
        }
        if (buf.console) {
            std::printf("[InputBuffer] %s\n", msg.c_str());
        }
        // v2.71: redrawn once per physics step instead of on every line (a click that logs
        // 4 lines rebuilt all 8 labels 4 times)
        buf.panelDirty = buf.panelOpen;
    }

    int trackCount = 0, trackedMost = 0;  // v4.27, for the log: objects remembered, and the most one click used

    // v4.27: the player's own clock (m_totalTime). The game measures with it how long you've been on a slope (what
    // it throws you off with), and the tenth of a second after a gravity flip or mode change in which hitting
    // your head is fine. The hidden player's stood still through every forecast: slopes let go of it with 40% at
    // most, and after a flip it could hit its head for ever. Kyouki 66.9%: the ball slides along under a slope
    // for 12 ticks, leaves it with 50% (-8.5, the forecast: nothing, -7.9), lands hard and bounces, and a ball in
    // a bounce can't flip. The forecast had it lying flat: 40 deaths there on Dec 27.
    // What one tick adds is measured, so it's right at any speed and frame rate.
    struct {
        double last = -1.0, sum = 0.0, step = -1.0;
        int n = 0;
    } playClock;

    void clockTick(double now) {
        auto& c = playClock;
        double d = now - c.last;
        bool jump = c.last < 0.0 || d < 0.0 || d > 0.5;  // (a checkpoint, a new level)
        c.last = now;
        if (jump) {
            c.sum = 0.0;
            c.n = 0;
            return;
        }
        c.sum += d;
        if (++c.n >= 60) {
            c.step = c.sum / c.n;
            c.sum = 0.0;
            c.n = 0;
        }
    }

    double clockStep(float dt) {
        return playClock.step >= 0.0 ? playClock.step : dt / 60.0;
    }

    // v4.26 trouble spots: what happened in each half percent, for the list at the end of the log
    struct Trouble {
        int deaths = 0, held = 0, back = 0, moved = 0, marks = 0;
        float most = 0.f;  // the furthest a late click moved you
        std::map<std::string, int> causes;
    };
    std::map<int, Trouble> trouble;  // half percent -> what happened there
    int marks = 0;

    Trouble& troubleAt(float pct) {
        return trouble[static_cast<int>(std::floor(pct * 2.f))];
    }

    void noteMoved(float pct, float units) {
        auto& t = troubleAt(pct);
        ++t.moved;
        t.most = std::max(t.most, units);
    }

    // v4.26: the frames right after a restart. Putting the level back takes the game 60-130 ms (Dec 26 logs, on
    // nearly every death), and the next frame is told that much time went by. Playing it all at once puts you a
    // few blocks past your checkpoint before you see anything. In practice mode those frames count as usual ones.
    struct {
        int frames = 0;
        float usual = 1.f / 240.f;
        float wanted = 0.f, given = 0.f;  // seconds, the longest of them
        int ticks = 0;                    // physics ticks the game played in that frame
    } spawnClock;

    float spawnFrame(float dt, bool practice) {
        auto& s = spawnClock;
        if (s.frames <= 0) {
            if (dt > 0.f && dt < 0.05f) {
                s.usual = s.usual * 0.95f + dt * 0.05f;
            }
            return dt;
        }
        --s.frames;
        float give = dt;
        if (practice && dt > std::max(s.usual * 2.f, 1.f / 120.f)) {
            give = std::max(s.usual, 1.f / 1000.f);
        }
        if (dt > s.wanted) {
            s.wanted = dt;
            s.given = give;
            s.ticks = -1;  // counted after the step
        }
        return give;
    }

    // v4.22: once a frame (from the layer's update)
    void wallFrame(bool playing) {
        auto now = WallClock::now();
        double ms = wall.haveFrame ? std::chrono::duration<double, std::milli>(now - wall.lastFrame).count() : 0.0;
        wall.lastFrame = now;
        wall.haveFrame = playing;
        double mod = wall.frame;
        wall.frame = 0.0;
        if (!playing) {
            return;
        }
        if (wall.dead && ms > wall.worst) {
            wall.worst = ms;
            wall.worstMod = mod;
        }
        if (ms > 25.0) {
            ++wall.slowFrames;
            if (!wall.dead && fullLog.open && logClock - wall.lastSlow > 240) {
                wall.lastSlow = logClock;
                fullWrite(fmt::format("[{:>6}] slow frame: {:.0f} ms ({:.1f} ms of it this mod)", logClock, ms, mod));
            }
        }
    }

