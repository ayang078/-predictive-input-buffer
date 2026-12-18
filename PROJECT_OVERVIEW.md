# Click Before Frames (BASU input buffer): project overview

This document explains the whole project for someone (a person or another AI) who has the
source and needs to work on it. It describes v5.0.0. Read it before changing anything.

**v5.0 in one paragraph.** The main path is now the **pilot** (`src/parts/pilot.inc`, section
4a). Autoplay's route planner plans the level ahead of the player, continuously and from their
real state, about 2.5 s ahead. Each real input is mapped to the plan's next input of the same
direction and held until that planned tick. Everything v4.x did (sections 4 and on) is still
there, but now as the **backup judging**: it handles inputs when the pilot has no plan or doesn't
want the input. The only settings left are Full log and the keys; on/off is the killswitch.

## 1. What the mod is

- **Name / ID**: "Click Before Frames" (old name BASU), Geode mod ID `basu.input-buffer`.
- **Target**: Geometry Dash 2.2091, Geode 6.0.0, Windows x64. Built as a `.geode` package.
- **What it does**: an input buffer that runs *forecasts*. When you click (press or release), the
  mod runs a hidden copy of your player (a "ghost") forward through the real level for up to
  ~120 physics ticks. It checks whether your click, as you made it, would crash. If so, it
  searches later timings and holds your click back by the first (or best) timing that survives.
  It can only ever **delay** a click (up to 12 frames = 48 ticks for most modes, 4 frames = 16
  ticks for wave). It never moves a click earlier, and outside "Rescue" (cube-like modes) it
  doesn't click for you (Wave wall rescue, off by default, is the wave's equivalent).
- **Intended use**: practice. It is not for verified or leaderboard runs.
- **The player using it**: plays at 0.7x game speed (speedhack), 480 FPS, 240 TPS physics, with
  the separate mod Click Between Frames (CBF) loaded. Usual settings: 12f max delay, Plan ahead
  on, Rescue on, Wide off, lookahead 120. **Their clicks arrive on the alternate (player 2 side)
  jump key** (`isPlayer1 == false` in one-player levels; logged as "(P2)").

Units used everywhere: **tick** = one physics step (1/240 s). **1f** = 4 ticks (one 60 FPS
frame). `st(n)` converts a 240-TPS tick count to the current physics rate.

## 2. Lineage

- v2.x to v3.x: the original mod (by the user with ChatGPT and Claude). It had many features and
  settings: autoplay, macros, an online counter, a website.
- v3.7.8: the last version before the branch used today.
- **v4.0.3 "Legacy"**: a ChatGPT rewrite on top of v3.7.8. Compact menu, fixed profile for most
  old settings. This is the base the current work builds on.
- **v4.2.0 to v5.0.0**: Claude's work on branch `v4` (see section 11 for each version).

## 3. Repository layout

| Path | What it is |
|---|---|
| `src/main.cpp` | The includes, the setting helpers that the tests extract, and the list of parts in order. Since v4.10 the code lives in `src/parts/*.inc`: one translation unit split into files, included at fixed spots (mostly inside one anonymous namespace, then the menu and the Geode `$modify` hooks). **Order matters**: a helper must be defined or forward-declared before its first use, so new code goes in the part where it's used or an earlier one. Putting the parts back in place gives the old single file byte for byte (`tests/run.py` does that). |
| `src/parts/` | `state` (constants, the `Buf` struct, panel, `say`/`fullWrite`), `ghost_portals`, `settings`, `full_log`, `ghost_player`, `movers`, `move_triggers`, `trust_memory`, `ghost_sim` (`simulate()`), `search` (time limit, scorers, delay searches), `session`, `decision` (`intercept()`), `online`, `macros`, `macro_guide`, `online_macros`, `brain`, `route`, `beam`, `pathfinder`, `autoplay`, `pilot` (v5.0: the planned route and the portal calibration), `rescue_tick` (Rescue, Wave wall rescue, `deliverPending()`), `menu`, `hooks_level`, `hooks_player`, `keybinds`, `hooks_base_layer`. |
| `src/wide.inc` | The "Wide early-click window" (holding very early clicks, in milliseconds), included into `main.cpp`. |
| `src/assistance_indicator.hpp`, `src/edge_order.hpp` | Small helpers (the green "assistance off" dot, wave edge ordering). |
| `mod.json` | Geode manifest: version, settings, keybinds. |
| `about.md` | In-game changelog (newest first). |
| `README.md`, `VALIDATION.md` | User-facing readme and manual test cases. |
| `CMakeLists.txt` | Geode CMake build. |
| `resources/` | Icon (`cbf-icon.png`), fonts, sprites. |
| `tests/` | Portable tests that don't need the game: `run.py` (runs all), `settings_test.cpp`, `guide_test.cpp` (macro guide timing), `landing_test.cpp`, `wave_policy_test.cpp`, `wide_harness.cpp`, and `verify_package.py` (checks a built `.geode`). |
| `.github/workflows/v4.yml` | **The build used now**: on a push to branch `v4`, builds on Windows and pushes the result to the `ci-results` branch (`latest/status.txt`, `latest/build.log`, `latest/basu.input-buffer.geode`). |
| `Build-Windows.cmd`, `Verify-Windows-Package.ps1` | Optional local build/verify on Windows. |

## 4a. The pilot (v5.0, `pilot.inc`)

**What it does, step by step:**

1. **Planning, every physics step.** `pilotTick()` runs from the physics-step hook (`hooks_player`,
   after `deliverPending`, while assistance is on). It runs the route planner:
   - `routeStart` from the real state (button = `buf.appliedInput`);
   - then `routeExtend` (48-tick steps, `routeChunkTicks`), `routeSprintStep` (the search for an
     input at the next death: latest timing first, then the window of timings that work;
     `routeAccept` takes the middle and records `{picked, first, last}` in `route.windows`), and
     the pathfinder or beam search in wave and ship;
   - up to `PILOT_AHEAD` (600 ticks) ahead;
   - with `PILOT_STEP_MS` (1 ms) per physics step, or `PILOT_RUSH_MS` (2 ms) while the plan
     reaches less than 60 ticks ahead;
   - each step is cut off at `PILOT_STEP_US` (4 ms). A cut-off step means a restart.
2. **Plan check.** Before planning, `route.pos` (the planned path) is compared with the player's
   position. More than `PILOT_DRIFT` (6 units) off means the player left the plan, and it's
   restarted from them. The same happens when the plan fell behind, after a death or reset, or
   while an input of the backup judging is waiting. Planned states behind the player are freed.
3. **Inputs** (`pilotDecide`, called in `intercept()` right after the queue-shift block):
   - **(1) Now:** the plan already has the button that way at the next step (on time, or late
     inside the window); the input goes in at once.
   - **(2) Wait:** the plan's next input (it must be the same direction) has window `[lo, hi]`.
     The input goes in at `earliest`: `lo + 3` ticks in a window of 8 ticks or more, else the
     middle. If `earliest` is within `PILOT_EARLY` (48 ticks, 12f), the input is queued for that
     tick (`queueInput(earliest - tickCount - 1)`, marked `queueFromPilot`). If the input is
     already at or past `earliest`, it goes in at once (1). Going in off the planned tick makes the
     plan restart from the player right after.
   - **(3) Not wanted:** no such input soon. The backup judging decides.
   - **(0) No plan:** not planned that far, no way found just ahead, the player off the planned
     path, a distrusted spot, 2-player, dual, or platformer. The backup judging decides.
   - Cube-like releases (not wave, ship, robot or dash) skip the pilot; they keep their press's
     hold length as before.
   - An input made while a planned one waits (`pilotFollow`) goes to the plan's next input of its
     direction after that one, if that's near.
4. **Death causes** (`pilotDeathCause`):
   - **PLAN, YOUR CLICK LATE:** a planned input the player hadn't made.
   - **OFF PLAN:** the last input was one the plan didn't want.
   - **PLAN WRONG:** the player was on the plan and it said they'd live. This also calls
     `distrustAround`, so that spot uses the backup judging for the session.
   - **PLAN LOST:** the plan had been restarted and wasn't ready again.
5. **Portal calibration** (`portalLearn`, `PortalCal` in `ghost_portals.inc`):
   - When the real player's size or mode changes, the nearest matching portal is recorded with
     the player's x relative to it.
   - Forecasts (`hooks_base_layer`, ghost only) then don't take that portal before the same x
     (`portalNotYet`).
   - Reason: Cosmic Cyclone, v4.15. The forecast took size and mode portals a few ticks early,
     16 times.

**Why:** in the v4.15 logs, 73 of 133 deaths were the next input coming late after a click the
buffer had passed or saved. A forecast with no further input can't tell where the route needs
the input.

**Known limits:**
- A plan is only as good as the forecast (moving objects, triggers it can't model).
- Planning cost depends on the level: about 2-15 µs per simulated tick, more with many moving
  objects.
- A late input can't be helped.
- The plan picks one route; the player can't pick another except by leaving it.

## 4. How a click is decided by the backup judging (v4.x pipeline)

All of this runs inside one click and must finish in time (section 6).

1. **`handleButton` hook** (GJBaseGameLayer). Catches the real press/release, starts the per-click
   clock and deadline, calls `intercept()`, then logs. If `intercept` returns true the click is
   queued (`queueInput`) and the game gets it later. Otherwise it passes through untouched.
2. **`intercept()`** works out the mode (cube, ship, ball, UFO, wave, robot, spider, swing, dual,
   2-player), the max delay (`maxDelay`, from the stage) and the look-ahead (`horizon`). Then it
   runs these steps in order, and any one of them can decide and return:
   - **Guards**: assistance off / killswitch, not in a level, dead, autoplay, etc.
   - **Macro guide** (optional): if a GDR/JSON macro of the level is loaded, a click a little
     early can be aligned to the macro's click (`guideDelay`).
   - **Orb alignment** (`alignOrb`): a click near an orb is aligned to the timing inside the orb
     that clears hazards widest (v4.4), checking the orb after it too (v4.5).
   - **Wave spam rhythm** (v4.3): in fast wave spam, judged by the player's own recent rhythm
     (the next turn is assumed `rhythm` ticks after the click). Since v4.12 a spam save must also
     last until 4 ticks past that turn without it; if none does, the normal wave search runs.
     The rhythm resets every attempt.
   - **Base forecast**: "as you did it". `runBase()` calls the mode's scorer: `waveScore`,
     `robotScore` (tries hold lengths), `spiderScore`, `ufoScore`, `shipScore`, or
     `simulateOrbs` (cube/ball). The result is the number of ticks survived, or `horizon` if safe.
   - **First-tick grace** (v4.6, narrowed in v4.10): if that forecast "dies" on its first tick
     while you're alive, the killing object is ignored for 3 ticks and the base is run again; it
     only counts if the path then clearly goes on past that window.
   - **If safe as you did it**, it may still hold the click back a little:
     - wave: if a 1-6 tick delay gives clearly more time before your next turn is needed (v4.8);
     - jump into an orb: if 1-2 ticks later makes more orb-click times work (v4.5);
     - a tight pass (within 3 units of a hazard): if 1-3 ticks later passes clearly wider (v4.6).
   - **Otherwise search**: `searchDelay` / `searchTwoPass` / `searchWave` / `searchSmallest`
     (ship, robot, spider, UFO...) try delays 1..maxDelay (quick pass first, then full). The first
     safe one is used. With Plan ahead (not wave/ship) it may shift 1-2 ticks for clearance
     ("wider", v4.4), and a robust check tries ±half a tick.
   - **Wave next-turn plan** (v4.10, ran in v4.12-4.13, **off since v4.14**: `WAVE_SAFE_TURN_DELAYS`): for a wave save, timings up to
     8 ticks later are compared with `waveTurnWindow()`; the one that needs your next turn latest
     (≥ 4 ticks later, window not much narrower) is used, or one needing no next turn at all.
   - **Ship** (v4.12, setting `ship-buffer`; since v4.14 `ship-assist`, **off by default**): ship inputs are searched up to 4 ticks with
     `shipScore` (safe if a recovery input 8/16/24 ticks before the crash works); only full saves.
   - **Straight fly** (v4.15, setting `straight-fly`, on; block right after `bool shipInput` in
     `intercept`): a corridor is when holding and letting go both crash within
     `STRAIGHT_FLY_CORRIDOR` (40) ticks with no further input. Then the click is simulated with the
     player's next click planned at `next` = the gap two clicks back (`recentGaps[1]`, 3-24
     ticks), through `buf.plan`, and scored by clearance (`buf.trackClear` / `minClear`, hazards
     only) until 8 ticks after `next`. Hold-backs up to `min(maxDelay, next/2)` are tried only if
     the click as made crashes or passes within 4 units; one is used only if it survives and
     passes at least 2 units wider. Outside a corridor ship clicks pass untouched unless Ship
     assistance is on. Logged as "SAVED ... straight fly" or "straight fly: ...".
   - **Route preview** (v4.15, setting `route-preview`, off; `route_preview.inc`): autoplay's
     route planner (`routeStart` / `routeExtend` / `routeSprintStep`, pathfinder, beam) runs in
     the physics-step hook between clicks, at most `PREVIEW_FRAME_MS` (0.6 ms) a frame, 48-tick
     steps, 3 s ahead, each step cut off at 2 ms (then the route starts over). It starts over
     from the player after every input. At each press (and wave / ship release) the full log
     gets a "route preview" line: the planner's first click and the window of timings it found
     working (`route.windows`, recorded in `routeAccept`), relative to the player's click. The
     summary has the totals and the cost. Nothing it finds changes an input.
   - **Ran out of time** (`no-hitch-searches`, on in v4.12-4.13, **off since v4.14**: the click goes through on time): the click waits one tick and the
     search goes on from where it stopped (`resumeClick`, with its own 4 ms limit). Since v4.13
     only once (`MAX_RESUMES` 1) and only while the crash is more than 2 ticks past where it
     stopped (and at least 6 ticks away); one that still finds nothing is logged as "search went
     on Nt and found no save" and judged as an unsaved click in the full log.
   - **SAVED / no save**: logged; on a save the click is queued for `delay - early` ticks.
3. **`decided()`** runs after a decision: memory note, the **trust check** (records a save's
   forecast path and compares it with what really happens; if more than 8 units off, that spot
   gets no more saves this session, v4.3; only when the click has time left), the **save watch**
   (v4.11: a save without a trust check is still distrusted if you die before its forecast's safe
   end + 6 ticks with no new press), and the full log's **forecast check** (v4.9).

### Forecasts (`simulate`)

- `simulate(layer, p1, p2, dual, delay, down, horizon, releaseAfter, stopAt, &end)` copies the
  real player's state into a ghost `PlayerObject` and steps it with GD's own physics
  (`advanceGhost`) and GD's own collision check (`checkGhost` calls `layer->checkCollisions`).
  The collision hook filters what the ghost may touch. Objects the ghost changes (orbs, pads,
  toggles) are snapshotted and restored afterwards.
- **It must leave the real game exactly as it was**: object positions, rotations and states are
  restored at the end of every forecast.
- **A run ends "safe" when**: the whole look-ahead passes; or a cube/robot/ball/UFO lands and
  settles (the landing rule: 2 ground ticks, 8 for ball, **then 6 more ticks survived**
  (`LANDING_SETTLE`, v4.11); if those 6 fail, `simulate()` retries once with a jump again on the
  landing tick and keeps the plain result if that fails too); or a spider settles; or it
  reaches a portal it can't simulate; or it lives 20 ticks in a new mode after a mode portal
  (`PORTAL_SETTLE`, v4.12); or, with Plan ahead, it reaches your **next orb** alive (that orb is
  your next click).
- `simulate()` is a wrapper (v4.11) around `simulateOnce()`, which is the actual forecast. A scope
  guard (v4.10) puts everything a forecast moved back on any way out. Since v4.5 it then follows
  through the orb unclicked and `orbAhead` checks that clicking the orb ¼, ½ or ¾ of the way in
  works.
- `simulateOrbs` wraps `simulate` for orbs: it tries both "orbs are clicked" and "not clicked",
  and later-orb timing variants when there's time.
- Robot: holds matter, so `robotScore` tries the player's usual hold lengths (from their history).
- Wave: `waveScore` judges a turn as safe if a later "escape" turn exists. `buf.baseCrash` is
  where it crashes without that next turn.

### Moving objects and triggers

- **Scripted triggers** (`collectScripted`, `fireScripted`, `placeScripted`): move, rotate,
  toggle and spawn triggers the ghost will reach are fired in the forecast at the right step,
  with GD's easing. Move/rotate triggers already running when you click follow their exact paths
  (`firedMoves`).
- **Observed movers** (v4.4, `watched` / `updateWatched` / `collectMovers` / `placeMovers`):
  anything else that is moving (followed objects, animated groups...) is extrapolated from its
  measured velocity, turning and easing. `scoutMovers` runs a short do-nothing forecast every 6
  ticks so speeds are known before you click.
- **Performance** (v4.6, v4.8): only objects near the ghost are moved each step, using a cheap
  position-only placement (`quickPlace`). A move's progress is computed once per step, and the
  mover list is shared by a click's forecasts while nothing has moved.
- **GD's area lookup** (v4.6): GD finds objects to collide with by the area each one was filed
  under. The forecast moves objects without refiling them, so moved objects near the ghost that
  GD didn't hand over are added to the check (`collectMovedNear` / `injectMoved`).

### Rescue (`tryAutoClick`) and Wave wall rescue (`tryWaveRescue`)

When you're about to crash in cube / ball / robot / spider (since v4.13 not UFO or swing, where
every press is its own flap) and haven't clicked, Rescue checks for the last moment a click (held
your usual time) is fully safe and clicks then, only when doing nothing crashes within
`RESCUE_MAX_IDLE` (16) ticks. It needs a press of yours first each attempt. Until v4.12 it only
armed on the P1 key, so it **never ran for this player** (alternate key); v4.12 was the first
version where it did, and it swallowed every press for 30 ticks after an auto click, which killed
runs (v4.12 logs: Fiberglass 45% UFO 8 times, Verdant cube / ball / UFO). Since v4.13:
- only your press within `RESCUE_COPY` (6) ticks of it counts as its late copy (a robot's also
  while it's still in the air). While the auto click is still held, the copy cancels its planned
  release, so it stays held as long as you hold and your release lets go;
- a later press is a new click: the auto click's hold ends and your press is decided as usual;
- `autoWatch`: dying before the auto click's forecast safe end, with no new press since, takes
  that spot off auto clicks (`autoUntrusted`, separate from the saves' `untrusted`).
It also skips distrusted spots and crashes 0-1 ticks away.

Wave wall rescue (v4.10, off by default) turns the wave only when doing nothing hits something
within 2 ticks, turning now lives 16 ticks, and turning a tick later wouldn't.

## 5. Settings (mod.json)

| Key | Default | Meaning |
|---|---|---|
| *(v5.0)* | | The only settings left are `full-log` and the three keys. Everything else is fixed in `cbfprofile`: max delay 48 ticks (12f, wave 4f) and look-ahead 180 for the backup judging; Plan ahead and Straight fly on; Ship assistance, Rescue, Wave rescue, Macro guide, Wide and the Straight-fly guard off. |
| `full-log` | on | The full log (section 7). |
| Keybinds | 7 menu, 8 killswitch, F8 copy log | The four compatibility keys are gone (v4.15). |

Every older (v3.x) setting not listed is fixed by the `cbfprofile` namespace (`cbfSetting<T>()`
returns either the live setting or the fixed profile value).

**Removed in v4.15** (their code stays, switched off through the profile): `wide-window` /
`wide-window-ms` (Wide early-click window, `src/wide.inc`) and `ship-release-help` (the v3.7
Straight-fly guard, `wide::shipControl`, which pressed or let go for you at the last moment; the
v4.15 Straight fly replaces it). The user had both off. Note: HANDOFF.md for v4.14 wrongly said
these two did nothing; they live in `src/wide.inc`, which is included outside `src/parts`.

**Stages** (`STAGES`): 0.5f, 1f, 2f, 4f, 6f, 8f, 10f, 12f, custom, off. Wave is capped at 4f.

## 6. Hard limits and budgets

- **4 ms per click** (`HARD_MS = 4.0`). `simDeadline` aborts forecasts past it (`simAborted`).
  The search budget is 3.4 ms. Extras (robust checks, orb checks, log checks) only run below a
  fraction of `HARD_MS` (`clickMs()`), so the core decision always gets its time.
- `buf.coreDone`: once a save is decided, a late veto can't throw it away (v4.3 fix).
- Forecast cost per tick is ~2-4 µs in normal levels and 10-70 µs in levels with big moving
  structures. `buf.tickCostUs` tracks it, and the look-ahead is cut to fit (minimum 60 ticks).

## 7. Logs

Folder (Windows): `%LOCALAPPDATA%\GeometryDash\geode\mods\basu.input-buffer\logs\`. In-game:
menu key 7, then **Tools**, then **Logs folder**.

- **Console export** (`logs/<level>_<time>.txt`, and copied to the clipboard by F8 / on leaving a
  level): the settings header plus the last 400 console lines (SAVED, no save, ORB, etc.).
- **Full log** (`logs/full/<level>_<time>.txt`, one per level visit, newest 40 kept, 16 MB cap):
  - the header (settings, game speed, fps cap, practice);
  - `--- attempt N` lines;
  - every input: %, x/y, mode, mini, speed, on ground, upside down, vy, what was done (passed /
    held back Nt), what it would do as you did it (safe / crash in Nt with the killing object /
    safe only if your next input comes within Nt), how long its forecast vouches for you (whole
    look-ahead / until it lands / until your next orb / until a portal), and cost (ms,
    forecasts, ticks, moving objects, look-ahead cut, ran out of time);
  - `check:` lines when a forecast turned out more than 8 units off what really happened;
  - `wave plan:`, `WAVE RESCUE`, `AUTO click`, `plan: ... no more saves at this spot` lines;
  - every death: where, what killed you, the last input and its decision, and a **cause**:
    TOO LATE, NO TIMING WORKED, OUT OF TIME, NEXT INPUT LATE, FORECAST WRONG (with how far off),
    UNASSISTED, NO INPUT;
  - a summary on leaving: totals, deaths by %, deaths by cause (with where), forecast checks
    with a per-check error histogram (v4.10), wave rescue counts.
- Console line glossary: `SAVED press @0.41 +16t (4f) 3->120 [max 48]` = the press at 0.41
  through the tick (CBF sub-tick) was held back 16 ticks; as-is it survived 3 ticks, held back
  it survives the full 120. `no save: ... dies in Nt (max, best +k -> Mt of H)` = no timing up
  to max survived; the best one tried lasted M. `prediction budget hit` = ran out of time.
  `ghost killed at tK by obj ID (type T)` = what the forecast crashed into. `plan: ... forecast
  was off` = trust check fired.

## 8. Menu and controls

- **7** (any screen, v4.8) opens/closes the menu. v5.0: Assistance (the killswitch) and Full log,
  then **Tools** (copy log, statistics, logs folder, pause icon, show log) and Settings (the keys).
- **8** killswitch (a small green dot top-left while assistance is off). **F8** copy log.
- v4.9.1: no menu icon on screens (pause icon only if turned on in Tools); dark themed menu.

## 9. Building and testing

- Push to branch `v4` (remote `github`): GitHub Actions builds. Wait until
  `ci-results:latest/status.txt` shows that commit with `outcome=success`. Compile errors are in
  `latest/build.log`. The package is `latest/basu.input-buffer.geode`.
- `python3 tests/run.py`: portable tests (no game needed). `python3 tests/verify_package.py
  <file>`: checks the package (version, platform, GD and Geode versions).
- **Nothing is tested in the real game by CI.** Behavior is only confirmed by the user playing and
  sending logs.

## 10. Design rules the user has set

- Fixes must be **universal** (no level-specific hacks).
- Assist more rather than less, but **only in the right direction**: never make an outcome worse
  than doing nothing.
- Deliver built `.geode` files (no local build steps for the user). Logs are automatic.
- Keep within the per-click time limit. Never leave the real game changed after a forecast.
- (Dec 18) **One behavior for every mode, nothing to switch or tune.** A click on time or early
  must become the right click on the right route. Late clicks are out of scope (delay-only).

## 11. Version history (v4.x)

- **4.2.0**: Plan ahead (judging clicks with the next one in mind), 10f/12f presets, macro guide
  (GDR/JSON), bigger menu.
- **4.3.0**: removed 4.2 extras that blew the time limit; 4 ms hard cap with `coreDone`; robot
  hold modeled on your own holds; wave spam rhythm; Rescue "last moment"; trust check; automatic
  log copies.
- **4.4.0**: moving objects predicted from observed motion (+ scout); orb timing by widest
  clearance; "wider" timing for saves; trust check covers orbs; forecasts end at the next orb;
  slow-click lines.
- **4.5.0**: a jump into an orb is judged with the orb (follow-through + ¼, ½, ¾ orb clicks);
  orb lead-in timing; robot lets go at the next orb.
- **4.6.0**: moved objects GD's lookup misses are checked; windowed, cheap mover placement;
  first-tick forecast-error grace; safe-but-tight clicks centered (headhitters).
- **4.7.0**: full log (one file per level visit), Logs folder button.
- **4.8.0**: much faster forecasts with many moving objects; adaptive look-ahead; wave
  "more time for your next turn"; menu key anywhere; full log need-by notes.
- **4.9.0**: full log classifies every death's cause and checks every forecast against
  reality; speed/mini/game-speed context; summary by cause.
- **4.9.1**: no on-screen menu icons (key only); restyled menu.
- **4.10.0**: wave next-turn windows, strict Wave wall rescue (off by default), truer death causes in the full log, code split into parts.
- **4.11.0**: a landing only counts as safe if the next 6 ticks are survived (or a jump right at landing makes it); saves made without time for a trust check are still watched by their forecast's safe end.
- **4.12.0**: Rescue works with the alternate jump key; wave saves leave the next turn more time (the v4.10 scoring now actually runs); spam saves need slack; Ship assistance (setting, on); runs through mode portals can count; searches that run out of time go on next tick.
- **5.0.0**: the pilot (section 4a): the route is planned ahead of the player and each input goes in when it needs it; v4.x is the backup judging. Portal calibration. Settings reduced to Full log and the keys (no stages, look-ahead, or per-mode switches); Rescue and Wave rescue off. Ship inputs are no longer all sent at once by `deliverPending` when Ship assistance is off (v4.15 Straight fly's holds only worked with it on).
- **4.15.0**: Straight fly (ship clicks in a tight corridor judged with your next click at your rhythm, held back at most half your gap and 4 ticks, for clearly more room from the spikes or when yours crashes); Route preview (test: the route planner plans ahead of you between clicks, at most ~0.6 ms a frame, and the full log compares each click with the timings it found working; changes no inputs); a teleport the forecast didn't model ends a forecast check instead of marking the spot wrong; wave rescue clock fixed (a rescue in an earlier level made every later death count as "after a WAVE RESCUE" and blocked rescues); Wide clicks, Fly guard, Playback, Run check and the 4 compatibility keys removed from the menu and settings.
- **4.14.0**: spots where a forecast went wrong (a death inside a held-back click's forecast window, or any check more than 12 units off / a different mode, size or gravity within 30 ticks) are left alone for the session, in every mode; no-hitch searches off; already-safe wave turns are never held back, and holds while tapping fast are capped at half the last gap; Ship assistance off by default (new key `ship-assist`); new menu layout; the full log is written to disk only at deaths.
- **4.13.0**: Rescue tightened (no UFO / swing, crash within 16 ticks, your press is only its copy within 6 ticks and then holds it, a spot it failed at gets no more auto clicks); a search that went on finds a save on its first extra tick or lets your click through, logged as no save; save watch no longer blames deaths past the forecast's safe end; ghost copies 33 more player fields; full-log fixes (forecasts cut short, dual P2 deaths, what differed where a forecast went off); robot hold tries capped at 4.

## 12. What the logs showed

See `RECENT_CHANGES.md` for the v4.10-4.13 logs (Dec 13-14) and what each change was based on.

Earlier (before 4.8/4.9):

From about 730 deaths over New Record, Cosmic Cyclone, Aerial Gleam, Tidal Wave, Sonic Wave and
Slaughterhouse:

- Most deaths were in **wave**. About half of the wave clicks with no save came when the crash was
  12 ticks or less away (too late for a delay-only buffer). Many other wave deaths came after a
  turn that was fine only if the next turn came in time, and it came late.
- In heavy moving levels, forecasts were 10-20x slower per tick, so clicks ran out of time
  (New Record: 157 clicks hit the 4 ms limit, 75 searches stopped after one timing).
- A number of deaths followed inputs judged safe, which points at forecast errors with moving
  objects and triggers. The v4.9 log separates these from late clicks.

## 13. Known limits and open questions

- Delay-only: a late click can't be fixed. Wave depends on the player's next turns.
- Forecast accuracy depends on predicting moving objects and triggers. Unknown motion (random,
  oscillating, reacting) is extrapolated and can be wrong. The trust check and grace limit the
  damage.
- Per-tick cost in dense / moving-heavy levels is still the main constraint on how much the
  buffer can search.
- **The user reported v4.12 felt worse** ("this sucks"); v4.13 fixes what another model found in
  the v4.12 logs (see `RECENT_CHANGES.md`, "v4.13.0"). Physics drift after robot releases and
  mode / size / gravity portals isn't fixed: v4.13 copies more state and logs what differed.
- Untested assumptions to keep in mind: GD's step order for moved objects vs player, whether
  holding the button activates an orb, how GD's collision areas work. They are inferred from
  behavior, not confirmed in-game.
- The original repository has no license; this fork is for personal use.
