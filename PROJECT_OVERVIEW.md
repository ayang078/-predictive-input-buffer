# Click Before Frames (BASU input buffer): project overview

This document explains the whole project for someone (a person or another AI) who has the
source and needs to work on it. It describes v4.31.0. Read it before changing anything.

## 1. What the mod is

- **Name / ID**: "Click Before Frames" (old name BASU), Geode mod ID `basu.input-buffer`.
- **Target**: Geometry Dash 2.2091, Geode 6.0.0, Windows x64. Built as a `.geode` package.
- **What it does**: an input buffer that runs *forecasts*. When you click (press or release), the
  mod runs a hidden copy of your player (a "ghost") forward through the real level for up to
  ~120 physics ticks. It checks whether your click, as you made it, would crash. If so, it
  searches later timings and holds your click back by the first (or best) timing that survives.
  It can only ever **delay** a click (up to 12 frames = 48 ticks for most modes, 4 frames = 16
  ticks for wave). It never moves a click earlier, and unless **Late rescue** (v4.22, off
  by default) is on it never clicks for you.
- **Intended use**: practice. It is not for verified or leaderboard runs.
- **The player using it**: 720 FPS cap, 240 TPS physics, 1.0x speed in the latest logs (they also
  practice at 0.7-0.85x and move up), with the separate mod Click Between Frames (CBF) loaded. Usual
  settings: 12f max delay, Plan ahead on, Ship assist on, Straight fly off, Rescue off, lookahead 180. **Their clicks arrive on the alternate (player 2 side)
  jump key** (`isPlayer1 == false` in one-player levels; logged as "(P2)").

Units used everywhere: **tick** = one physics step (1/240 s). **1f** = 4 ticks (one 60 FPS
frame). `st(n)` converts a 240-TPS tick count to the current physics rate.

## 2. Lineage

- v2.x to v3.x: the original mod (by the user with ChatGPT and Claude). It had many features and
  settings: autoplay, macros, an online counter, a website.
- v3.7.8: the last version before the branch used today.
- **v4.0.3 "Legacy"**: a ChatGPT rewrite on top of v3.7.8. Compact menu, fixed profile for most
  old settings. This is the base the current work builds on.
- **v4.2.0 to v4.22.0**: Claude's work on branch `v4` (see section 11 for each version).

## 3. Repository layout

| Path | What it is |
|---|---|
| `src/main.cpp` | The includes, the setting helpers that the tests extract, and the list of parts in order. Since v4.10 the code lives in `src/parts/*.inc`: one translation unit split into files, included at fixed spots (mostly inside one anonymous namespace, then the menu and the Geode `$modify` hooks). **Order matters**: a helper must be defined or forward-declared before its first use, so new code goes in the part where it's used or an earlier one. Putting the parts back in place gives the old single file byte for byte (`tests/run.py` does that). |
| `src/parts/` | `state` (constants, the `Buf` struct, panel, `say`/`fullWrite`), `ghost_portals`, `settings`, `full_log`, `ghost_player`, `movers`, `move_triggers`, `trust_memory`, `ghost_sim` (`simulate()`), `search` (time limit, scorers, delay searches), `session`, `decision` (`intercept()`), `online`, `macros`, `macro_guide`, `online_macros`, `brain`, `route`, `beam`, `pathfinder`, `autoplay`, `rescue_tick` (Rescue, Wave wall rescue, `deliverPending()`), `menu`, `hooks_level`, `hooks_player`, `keybinds`, `hooks_base_layer`. |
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

## 4. How a click is decided (the core pipeline)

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

### Late clicks (v4.23: `src/late_click.hpp`, `lateClickTick` in `rescue_tick.inc`)

One switch (`rescue-inputs`, key 9, off by default). It replaced v4.22's Late rescue, which clicked for the player.
Nothing is ever clicked for them: a click of theirs that crashes and that no hold-back saves is played again from up
to 8 ticks earlier, and the first moment that makes it is where they go on from. A death waits 4 ticks for such a
click. Details: RECENT_CHANGES.md, v4.23.0.

### Attempts, checkpoints and respawns (v4.22)

- `forgetRunning()` at every `resetLevel`: running / pending triggers, watched objects and their speeds.
- `createCheckpoint` / `loadFromCheckpoint` hooks save and restore what was running (`RunningSave`: moves
  with how long ago they started, trigger fires, delayed spawns, used orbs).
- `LogWriter` (state.inc): the full log is written by its own thread; game code only queues text.
- `wall`, `ModWork`, `wallFrame`: real-time measurements. The log gets a `respawn:` line 30 ticks into each
  attempt after a death (wait, restart time split into game / mod, longest frame) and `slow frame:` lines
  for frames over 25 ms with the mod's share.

## 5. Settings (mod.json)

| Key | Default | Meaning |
|---|---|---|
| `delay-ticks` | 16 | Max hold-back in ticks (presets in the menu: 0.5f..12f; 12f = 48). |
| `lookahead-ticks` | 90 | Forecast length (30-180; the user uses 120). Cut automatically when forecasts are slow (v4.8). |
| `rescue-inputs` | off | Late clicks (above, v4.23). Key 9 (`bind-rescue`). |
| `ship-assist` | off (v4.14; was `ship-buffer`, on, in 4.12-4.13) | Ship assistance (max 4 ticks). Off = ship inputs outside a corridor untouched, as in 4.0.3. |
| `plan-ahead` | on | All the "judge the next click too" logic (v4.2+). Off = 4.0.3 behavior. |
| `route-preview` | off (v4.15, test) | Route preview: autoplay's route planner plans ahead of you and the full log compares your clicks with it. Changes no inputs. |
| `macro-guide` / `macro-guide-file` | off | Align clicks to a GDR/JSON macro of the level. |
| `full-log` | on | The full log (section 7). |
| Keybinds | 7 menu, 8 killswitch, 9 Late rescue, F8 copy log | The four compatibility keys are gone (v4.15). |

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

- **7** (any screen) opens/closes the menu: main switch, Max delay, Plan ahead, Ship assist, Late clicks, Macro guide; **Tools** (Full log, Route preview, pause icon, show log, copy log, logs folder, statistics, pick macro).
- **9** switches Late clicks (v4.23), with a short on-screen note.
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
- **4.31.0**: `src/trail_glide.hpp` (portable, `tests/trail_glide_test.cpp`): while a late wave click glides, the trail is drawn as if the turn counted from a little less early each frame; `glideWave` (glide.inc) rebuilds the trail's points from the replay (`latePath`), the `HardStreak::updateStroke` hook shifts them for the drawing only, `glideFrame` redraws. `glideMark` and the `addPoint` offset removed. The wave's v4.30 limits undone: `LATE_MAX_WAVE` 8, 30 units, no 1.5x wait, no kept history; `LATE_GRACE` 4; `LATE_MAX_SHIFT` 45.
- **4.30.0**: `glideMark` / linear wave glide (glide.inc) and `glideOffset` in the `HardStreak::addPoint` hook: the wave trail is only ever added to, at the icon; `glideCorner` removed. `late_click.hpp` limits 16 / 20 ticks, 48 / 60 units (`LATE_NEAR_*` for turns that don't last), 36 remembered ticks, `LATE_GRACE` 8, `lateKeepSink` (the replay's ticks become the history). Longest wait 1.5x in wave and +4t in ship when not tapping (decision.inc). `tryGetMainObject` for rotation centers and move targets (move_triggers.inc).
- **4.29.0**: `src/orb_memory.hpp` (`OrbMemory`: which orbs are decoys; `KillSpot`: what killed you, where); `wakeNear` / `sleepAgain` (ghost_sim.inc: objects a predicted toggle switches on stay on for the whole collision check); `simToggle` works on what you can touch and asks `seenState` (tracks.inc) first; tracked places go before scripted moves; `resetTouchedRings` for the hidden players; linked gravity in dual (`flipGravity` hook, `ghostTakePortal`); `ghostTeleport` for portal pairs; `lostOrb` / `idleActAt` (search.inc); `shipAt` and the wait past a fatal orb (decision.inc); one big jump isn't a speed (`collectMovers`).
- **4.28.0**: `src/turn_memory.hpp` (`clipsCorner`: a short turn while you aren't tapping; `turnMemory`: how long you hold each wave turn, by place); `turnWant` / `waveLasts` / `waveLonger` (search.inc) hold a turn or a wave save back to one that lasts, in dual too; `lateMove` keeps the angle of flying modes and moves `m_lastPlayerPos` along; `lateAsk.goal` / `full` (Late clicks for a turn that doesn't last), `lateAsk.best` (the longest-living earlier moment, not wave / ship), robot holds in `lateScore`. Removed: `WAVE_SAFE_TURN_DELAYS`, `waveTurnWindow` (off since v4.14).
- **4.27.0**: `clockTick` / `clockStep` (the ghost's `m_totalTime` runs, measured from yours); `touchesExactly` (turned portals, as in the game's `collisionCheckObjects`), `portalsDone`, disabled portals skipped; moved objects handed over with the first list of a check (`movedGiven`, `movedMarks`); `tracks.inc` + `src/object_track.hpp` (remembered positions by your x); force blocks in `letterBlock`; `playGravityEffect` hook; `killerStory` in death lines.
- **4.26.2**: `latePlay` / `routeDead` reject a run that turned dual on the way (`simSecond`); `copyState` ignores a missing player.
- **4.26.1**: Late clicks, glide, `routeDead` and `lateSnaps2` are off in duals (crash while drawing, cause not proven); `ghostEffect` covers every hidden player.
- **4.26.0**: `glide.inc` (what's drawn eases to a late click's new place, `glideCorner` moves the wave trail's corner); Late clicks for both players in a dual (`lateSnaps2`) and "give back" (`lateAsk.waited`: a click that waited for nothing counts from when it was made); `pressResume` 4 ticks only for the press's own crash and while the search moves on; full spider saves only; `routeDead` / `aimRoute` (spider and ball, also dual: timings that land into a dead end); `spawnFrame`; `troubleSummary` and the mark key; `strikeTwo`.
- **4.25.0**: `ghostSpent` / `realUsedAt`: the ghost can't take a gravity portal, pad or size portal you already used; Late clicks replays clicks that used an orb (`own`, `replayFrom`, `replayUsed`), 12 ticks back outside wave / ship; `idleLives` (how long you live without pressing) bounds and extends every press search, `pressResume` up to 4 ticks; `needOrb` / `lostOrb`; a forecast check has to fail twice at a spot; `simulateOrbs` skips its three extra runs when no orb was auto clicked.
- **4.24.0**: the late crash rule skips crashes right at the landing (`baseBadLanding`); a search cut off inside a timing goes on (`searchAborted`), without a new base run (`QueuedInput::base`), up to 3 ticks when the crash is 60+ ticks off; aim after resumed searches; Late clicks for a press's own jump up to 120 ticks and up to 4 ticks of looking; letter blocks (D, J, S, H, F) in the forecast; `NearCache`; the plain run isn't repeated after a failed re-jump.
- **4.23.0**: Late clicks replaces Late rescue (your own late click counts up to 8 ticks earlier; nothing is clicked for you; a death waits 4 ticks for a click); Straight fly removed; new small menu.
- **4.22.0**: Late rescue for every mode; the full log written on its own thread; trigger / mover state reset per attempt and restored per checkpoint; the level's trigger list extended instead of rebuilt when objects are added; trigger self-check capped at 300 objects; respawn and slow-frame timing in the log.
- **4.21.0**: (1) held cube / ball ground presses can land partway through a tick. `searchDelay` notes the first neighbouring whole-tick timings that crash 8+ ticks apart (`subK`, `subLo`, `subHi`); if no whole tick works the press waits, and `refineSubTick` (rescue_tick.inc) bisects between them on the next tick with its own 3 ms, then takes the middle of the timings that work. `buf.pressFrac` drives the ghost; for the real press `deliverPending` slides you along the ground (`slideAlong`) and the update hook steps only the rest of the tick (`subCut`, `subShift`). Single player only (no dual). (2) `copyState` copies `m_touchingRings`: the game uses an orb at the moment you press inside it, the ghost only did after its first step. (3) A cube / ball ground press that crashes 20+ ticks out and runs out of search time goes on searching for up to 2 more ticks (`groundResume`).
- **4.20.0**: (1) the ghost can't use an orb the real player (P1 / P2, matched to ghost 1 / 2) already used this attempt (`buf.realOrbs`, filled by the real `ringJump` / `startDashing` hooks when the orb changed motion, gravity, dash or position; multi-activate orbs excepted; cleared on reset, level load and quit; route forecasts from a saved state (`simFrom`) keep the old rule). Checked in `canBeActivatedByPlayer`, the ghost's `ringJump` and `playerTouchedRing` (no orb bookkeeping or auto click for such an orb). (2) `orbCheckLimit` (search.inc): only a press's own orb use (`down`, and not after an auto click, `buf.autoOrbTick`) extends a forecast check to the next orb, and no check goes past the forecast's first auto orb click. (3) `alignOrb`: when your press already uses the orb and only crashes later, it's left alone if `nextClickAt` finds a later click that makes it; a move of a press already in the orb stays within 3 ticks of the first safe timing. (4) Full log: "orb used at x, y (obj id)" for each real orb use.
- **4.19.0**: a forecast check only marks a spot wrong (`wrongAt`) when it's more than 12 units off. A mode / size / gravity change on a different tick at 8-12 units no longer does. Speed changes are logged ("game speed now", and "at 0.80x speed" on attempt lines).
- **4.18.0**: (1) forecast checks (`logCheckStep`, `trustStep`) don't count a gap that opens while the game is still holding after the forecast's tap (`releaseAt` / `tapEnd`): a held cube re-jumps on landing, a held UFO press enters a wave portal going up. Death cause YOUR HOLD. (2) Held cube / ball presses are aimed on the next tick (`aimHeldPress` in rescue_tick.inc): delays +0..+8 from the current one are tried and the press moves to the middle of the working run, at most +4t, release moved with it. (3) `searchDelay`: when delays keep crashing at the same tick, a no-press forecast (`noPressLivesPast`) decides whether it's the press's own crash; if so the search goes on past it. (4) A distrusted spot gets another try after 3 deaths with clicks left alone there (`leftAloneDeath`).
- **4.17.0**: (1) the save-death checks (v4.13 `saveWatch`, v4.14 `saveMarks`, `autoWatch`) are judged in `destroyPlayer` before being cleared; before this they were cleared first and never fired. Wave / ship saves count only when no input of yours came after them. (2) Dash orbs: a press whose forecast crashes only while holding the dash (`dashCrashSeen`) is tested with the dash let go every 3t (`dashLetGo`); if one lives, the press goes through untouched. (3) A forecast check or trust check 30+ units off on its first compared tick is a teleport or respawn, not a wrong forecast (no distrust).
- **4.16.0**: at a spot left alone because its forecast went wrong, a press that crashes within the stretch the forecast had been right for (`verifiedFor`, from the check that went wrong) is still moved: to the middle of the first run of timings that get through that stretch (cube, ball, UFO, spider, swing). Death lines say LEFT ALONE instead of guessing TOO LATE for clicks that weren't searched.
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
