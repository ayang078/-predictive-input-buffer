# Recent changes (v4.9.1 → v5.0.0) and a brief for diagnosing them

Read `PROJECT_OVERVIEW.md` first for how the mod works. This file covers what changed since
v4.9.1, what each change was based on, and what to suspect. v4.13 answers the player's "v4.12 sucks"
with another model's review of the v4.12 logs (section "v4.13.0"). Nothing here was tested in the game: CI only compiles and checks the package. Every
behavior claim comes from the player's full logs.

## What the player has been reporting

- Dec 10: headhitters and timings feel off; big moving blocks with spikes are not seen; "it
  should assist more than it doesn't, only in the right direction".
- Dec 11: "I shouldn't be having to time these clicks, I should be clicking anywhere near the
  right time and it should do the right click. I still die half the time."
- Dec 13 (v4.10): a jump at Shadow defeated circ 61.99% was "literally impossible with the
  buffer, I literally cannot click because of the buffer" (fixed in 4.11, see below).
- Dec 14 (v4.11): Fiberglass clicks "are assisted so little"; in Tidal Wave "it ends up assisting
  toward the wrong route"; "if I have a click that I need to click, it just blocks it".
- Dec 14 (v4.12): "for some reason this sucks". No log of v4.12 has been sent yet.
- Dec 18 (v4.14): "not that bad" but: too many settings, straight fly still doesn't feel good
  ("the lookahead should be determining if it's a straight fly session"), why the look-ahead has
  limits at all, and the Slaughterhouse ~14% part (dash orb, 3-spike, 2-block, single-block
  platforms) "does not feel assisted or good at all".

Player setup: 0.7x speedhack, 480 FPS, 240 TPS, Click Between Frames loaded, 12f max delay,
Plan ahead on, Rescue on, Wide off, lookahead 120. **Clicks come in on the alternate (P2-side)
jump key** in one-player levels.

## Commits (branch `v4`)

| Commit | Version | What |
|---|---|---|
| `e821d4d` | 4.10 | Forecast restore guard (scope guard in `simulate`) |
| `67c8ce3` | 4.10 | Full-log death causes judged from the input that mattered; grace narrowed |
| `4c1cc5e` | 4.10 | Wave next-turn window scoring (did not run, see 4.12) and opt-in Wave wall rescue |
| `7115db0` | 4.10 | Removed `web/` and the legacy workflows |
| `16c7fae` | 4.10 | Split `main.cpp` into `src/parts/*.inc` (byte-identical when reassembled) |
| `0739216` | 4.10 | Version bump |
| `2ca8418` | 4.11 | Landing settle + re-jump retry; save watch; log fixes |
| `d33dffd` | 4.12 | Alternate-key Rescue, wave plan actually runs, spam slack, ship assistance, portal settle, no-hitch searches |

`recent-changes.patch` holds the behavioral commits (all except the split, the removal and the
version bump) as one `git format-patch` file. The split commit only moves code.

## v4.10.0

- **Restore guard** (`ghost_sim.inc`, `simulateOnce`): a `RestoreGuard` scope guard puts movers,
  scripted objects and orb/pad snapshots back if the function is ever left early. The audit found
  no unsafe path, so nothing changes in practice.
- **Full log accuracy** (`full_log.inc`: `fullInput`, `deathCause`, `fullDeath`): the cause is
  judged from the last input that changed anything (an unjudged cube release no longer resets the
  count); a wave/ship/robot release always ends the previous press's check; a death past the
  forecast's look-ahead with no input since is NEXT INPUT LATE; wave inputs log where their
  forecast crashes without another input; a per-check error histogram is added. Log only.
- **First-tick grace** (`decision.inc`, `runBase` lambda): window 6 → 3 ticks, and the re-run
  must clearly go past it. Grace fired about once per log.
- **Wave next-turn window scoring**: written, but gated on `buf.planNow`, which is always false
  for the wave (`planNow = planAhead && !anyWave && !anyShip`), so **it never ran in 4.10/4.11**.
- **Wave wall rescue** (`rescue_tick.inc`, `tryWaveRescue`, setting `wave-rescue`, off).
- **Declined**: prefix caching of the unclicked part of forecasts (measured ≤ 10% of forecast
  ticks; resuming forecasts mid-run risks orb/pad/portal state), and tightening the 8-unit trust
  threshold (4% of checks were 10-20 units off).

## v4.11.0 (from Shadow defeated circ 61.99%)

- **Landing settle** (`ghost_sim.inc`): a landing counted as safe 2 ground ticks after touching
  down. At 61.99%, held-back jumps landed about 6 units before a block that kills there, so the
  same save ("fine until it lands t24", death at t26) was made 12 times in a row. Now a landing
  must also survive `LANDING_SETTLE` = 6 more ticks. If that fails, the wrapper `simulate()`
  re-runs once with `retapAt` set to press again on the landing tick (holding into a landing
  re-jumps). If the re-jump makes it the run counts; otherwise the plain run is re-run so every
  reported field matches it. Applies to every landing-rule run (cube, robot, ball, UFO), not to
  autoplay routes.
- **Save watch** (`trust_memory.inc`, `saveWatchDeath`; set in `decided`): the trust check only
  runs when the click has time left (`clickMs() < HARD_MS * 0.6`), and every click at that spot
  took 2.4-3.6 ms (129 moving objects). Now a save without a trust check is watched: dying before
  its forecast's safe end + 6 ticks, with no new press since, distrusts the spot. The safe end
  comes from `buf.safeAtByDelay[delay]`, filled by this click's plain runs.
- Full log: unrecorded inputs still carry their forecast's safe end.

## v4.12.0 (from Fiberglass, Shadow KOCMOC, Tidal Wave, Cosmic Cyclone, Dec 14)

Data from those four v4.11 logs: 856 inputs in Fiberglass with 186 held back; ship inputs never
judged (165 in Fiberglass, 126 in Shadow KOCMOC); deaths by cause, Fiberglass: TOO LATE 22,
UNASSISTED 21 (15 ship), NO TIMING WORKED 12, NEXT INPUT LATE 10, OUT OF TIME 11; Shadow KOCMOC:
TOO LATE 53 (43 wave), UNASSISTED 34 (16 ship), OUT OF TIME 10.

1. **Rescue for the alternate key** (`rescue_tick.inc`: `tryAutoRelease`, `tryAutoClick`,
   `tryWaveRescue`; `hooks_base_layer.inc` arming; `decision.inc` swallow). Rescue armed only on
   `isPlayer1` presses and its gates required `buf.isPlayer1`. This player's clicks are P2-side,
   so **Rescue had never run for them in any 4.x version**. Now either key counts in a
   one-player level. Added guards: no auto click when the idle crash is under 2 ticks away or at
   a distrusted spot. No "AUTO click" line appears in any earlier log.
2. **Wave next-turn plan runs** (`decision.inc`, block with `say("wave plan: ...")`): gate changed
   to `buf.planAhead`. For a wave save, timings `saved+1 .. saved+8` (capped at the wave max of
   16) are scored with `waveTurnWindow()`. The pick is the one whose no-turn crash (= next-turn
   deadline) is latest: at least 4 ticks later, its escape window ≥ min(original, 6), or one
   needing no next turn. Evidence: wave saves whose next turn was needed 9-14 ticks after the held
   input fired died before the player's next input 21/38 times, against 4/39 at 15-24 ticks.
   Saves from the older v4.8 "more time for your next turn" rule (passes only) died 2-3% of the
   time, plain wave saves 16-19%.
3. **Spam-rhythm saves need slack** (`decision.inc`, the `rhythm` block): a spam save also has to
   survive without the assumed rhythm turn until 4 ticks past it. If none does, it falls through
   to the normal wave search (before, it passed the input as-is). The rhythm (`recentGaps`)
   resets in `resetLevel`. Evidence: Tidal Wave 36.4%, holds of 12-15 ticks with rhythm 18-21
   died 4 times in a row (5 of 7 spam saves in that log died before the next input).
4. **Ship assistance** (new real setting `ship-buffer`, default on; profile `ship-max-delay` 0 → 4;
   ship saves need the full horizon via `searchSmallest(..., needFull=true)`). v3.x had this on
   with max 4; the 4.0.3 Legacy profile turned it off.
5. **Portal settle** (`ghost_sim.inc`, `PORTAL_SETTLE` = 20): after a mode portal the ghost never
   inputs, so every run through a portal crashed later and nothing counted (Fiberglass 22%:
   "best +6t -> 99t of 120", no save, the player died). Living 20 ticks in the new mode now counts
   as safe (`safeWhy = 3`). Applies to base runs and searches.
6. **No-hitch searches** (profile flag `no-hitch-searches` on; v3.x default): a search that hits
   the budget queues the click for 1 tick and `resumeClick` continues from the cut delay. The
   resumed search now gets its own 4 ms `simDeadline` (it had none).
7. Full log: spam-judged wave inputs set `lastBase` (they showed "not judged" → UNASSISTED).

## v5.0.0 (the player's spec of Dec 18 13:38, and Cosmic_Cyclone_2026-12-18_13-32-02)

The spec (HANDOFF section 00):
- A click on time or early must become the right click, in every mode, on the right route.
- No switches or tuning.

Findings (v4.15, 969 inputs, 133 deaths):
- 73 NEXT INPUT LATE (66 in wave).
- 16 forecast checks where the forecast was in another size or mode than the player, at the same
  x, about 10 units apart. Each time the forecast had taken the portal a few ticks early. At 52%
  this cost 20 deaths.
- Cube 8.0%, 11 deaths: the forecast's held press re-jumps on landing; the player let go.

Changes:
1. **The pilot** (`pilot.inc`; PROJECT_OVERVIEW section 4a). The route planner plans from the
   player's real state, between clicks, every physics step (1-2 ms, 48-tick steps, 600 ticks
   ahead). Each input:
   - goes in at once if the plan already has it;
   - waits for the plan's next input of its direction, up to 12f;
   - otherwise goes to the v4.x judging (the "backup judging").

   The plan is restarted when the player is more than 6 units off its path. New death causes:
   PLAN WRONG, PLAN YOUR CLICK LATE, OFF PLAN, PLAN LOST. The summary gets a "pilot:" line.
2. **Portal calibration** (`portalLearn`, `portalNotYet`). Where the player is seen taking a size
   or mode portal, forecasts (ghost only) take it at the same x for the rest of the level session.
   Each one learned is logged as "portal: you took obj N at +x units from its middle".
3. **Settings:**
   - Only `full-log` and the keys remain.
   - `cbfprofile::delayTicks()` is 48 and `lookahead()` is 180.
   - `rescue()` is false. `plan-ahead` and `straight-fly` are on in the profile.
   - The menu has Assistance and Full log, then Tools and Settings. The Timing page is unreachable.
4. **`deliverPending`:** it no longer sends every waiting ship input at once when Ship assistance
   is off. That bug made v4.15's Straight fly holds work only with Ship assistance on.
5. **Tests:** `settings_test` expects the v5 profile.

What to suspect:
- **Stutter:** the pilot plans on every physics step. The summary line gives ms per step and the
  maximum. Heavy moving-object levels cost the most.
- **"PLAN WRONG" deaths:** where the ghost doesn't match the level. Each one turns the pilot off
  around that spot for the session.
- **Many restarts:** the plan picks the middle of each window. A player who's consistently late
  inside the window leaves the path by a few units each time, and the 6-unit drift limit
  restarts the plan. If restarts dominate, consider re-anchoring (`routeRebase`) instead of
  restarting when the button state matches.
- **Ship:** the plan's feathering can differ a lot from the player's. Inputs it doesn't want go
  to the backup judging, and the plan restarts.

## v4.15.0 (the player's Dec 17-18 logs and feedback)

Findings (Dec 17-18 logs, v4.14):

- Slaughterhouse 13.2-13.7% (ship, 0.5x, upside down, spikes about 20 units above and below):
  6 deaths in a row (attempts 4-9). Every ship click there was judged "safe (48t)" and passed;
  the deaths were TOO LATE / NEXT INPUT LATE / NO TIMING WORKED. The ship check asks whether the
  ship can still steer out, which is almost always yes in a corridor, so nothing ever helped.
- Slaughterhouse 12.0-13.1% (cube, the part the player described): 3 passes. One death was the
  player's missing click (no input for 71t before it), one was a forecast wrong 37t after a
  passed mid-air press (obj 1734, likely a mover), one pass survived with a +10t ground hold and
  a +7t orb hold. Then "the +7t save's forecast was off (390 units apart at t45)" took the spot's
  saves away: the forecast had matched for 45t, then the two were 390 units apart in one tick, a
  teleport the forecast didn't model, not the click's forecast being wrong.
- "wave wall rescue: 0 turns made, 57 followed by a death" (Tidal) and "-31720t after a WAVE
  RESCUE" in every death line: `logClock` restarts at each level but `waveRescueClock` didn't, so
  after a rescue in one level every later death counted as "after a rescue", and
  `logClock - waveRescueClock < st(8)` blocked every later rescue. The player had Wave rescue on.
- Settings: the v4.14 HANDOFF said Fly guard and Wide clicks did nothing. That was wrong: they
  live in `src/wide.inc` (included from main.cpp outside `src/parts`). Both were off for the
  player.

Changes:
1. Straight fly (`straight-fly`, on; `decision.inc` after `bool shipInput`). Corridor = holding
   and letting go both crash within 40t. Next click planned at the gap two clicks back (3-24t);
   clearance scored until 8t after it; hold-backs up to min(ship max 4t, next/2), used only when
   the click as made crashes or passes within 4 units and the hold-back passes 2+ units wider.
   The early ship gate now lets ship clicks through to this block when Straight fly is on;
   outside a corridor they pass untouched unless Ship assistance is on.
2. Route preview (`route-preview`, off, test; `route_preview.inc`). See PROJECT_OVERVIEW section
   4. `routeExtend` takes its step / reach from `routeChunkTicks` / `routeAheadTicks` (240 / 2400
   as before for autoplay); `routeAccept` records `route.windows`; `makeSnapsUpTo` makes the
   hidden players a few at a time.
3. Teleports: `teleportedApart` (one side moves 90+ units in a tick while the other moves under 30,
   right after they matched) ends the log check and the Plan-ahead trust check there, without
   counting the forecast as wrong.
4. `waveRescueClock` reset at level start; the death counter needs a non-negative age.
5. Removed from mod.json and the menu: `wide-window`, `wide-window-ms`, `ship-release-help`,
   `bind-stage`, `bind-console`, `bind-path`, `bind-forget`; Playback and Run check buttons. The
   code stays; the reads fall back to the profile (off).
6. Menu switches: Assistance, Plan ahead, Ship assist, Straight fly, Rescue, Wave rescue, Route
   preview, Macro guide, Full log.

What to suspect if something feels off:
- Straight fly holds a ship click when your next click comes much earlier or later than your
  last rhythm (the forecast bets on it). Look for "SAVED ... straight fly" lines before a death.
- Route preview's cost: the summary line gives ms a frame and the most in one frame. With it off
  nothing of it runs.

## v4.14.0 (the player's seven v4.13 logs, Dec 15)

The player: the buffer makes some clicks impossible (with assistance off they make them), it
"only does the too-early or too-late click", forecasts go to wrong places, mini wave spam rhythm
is broken, the ship feels worse, the menu looks bad. Findings (scripts over all seven logs):

- Acu 62%: 13 deaths, all right after held-back clicks (many +11..+14t from no-hitch resumes,
  "FORECAST WRONG (after a save)" x9); assistance off: passed first try.
- Where a judged click went through unchanged and its forecast said it crashes within 60t (no new
  press before), the player lived past the predicted crash 37% of the time in cube, 39% in wave.
- 98 of 202 off-checks with diagnostics differ in mode / size / gravity (forecast took a gravity
  flip, mini portal or mode portal the real player didn't, or the reverse; e.g. Acu 30% mini wave:
  the forecast was mini 70-90 units before the player). Root cause not found from logs.
- Non-wave saves: 6% died within 45t with few movers and a complete search, 14% with heavy
  movers, 30% with heavy movers and a search cut short.
- 275 already-safe wave turns held back (v4.8 next-turn delays + v4.12 wave plan), most by 6t;
  after a respawn the rhythm is unknown, so the first spam taps got them.
- 111 "search went on" holds; resumed saves died 27% (cube 30%) within 45t.
- One click took 98.5 ms with ~1 ms of forecasting (full log disk write suspected).

Changes:
1. `distrustAround(x)` marks +-45 units as untrusted (every mode; `distrusted` no longer needs
   Plan ahead or excludes wave; the spam rhythm path and Rescue respect it). Sources:
   - `saveMarkDeath`: a death within 60t of a held-back click, inside its forecast window
     (`safeWhyByDelay`/`safeAtByDelay`; unknown window counts as inside) with no new press (any
     new input for wave / ship) since -> distrust; with a new press since -> a strike, 2 strikes
     within +-45 units -> distrust.
   - `checkDistrustStep`: the forecast check of any judged input (now recorded without the full
     log too) more than 12 units off, or more than 8 with a different mode / size / gravity,
     within 30t of the click -> distrust (about 3-5% of each level in these logs).
2. `no-hitch-searches` off (profile).
3. `WAVE_SAFE_TURN_DELAYS = false` gates the v4.8 next-turn save and the v4.12 wave plan.
4. Wave tapping fast (last gap <= 20t): max delay = max(1t, last gap / 2).
5. `ship-buffer` renamed `ship-assist`, default off.
6. Menu rewritten (400x280, slider switches, two columns, footer).
7. Full log kept in memory, written at deaths / level end (or past 1 MB between clicks).

## v4.13.0 (another model's review of the v4.12 logs, Dec 14)

Logs: Fiberglass 10-57-42, Verdant Landscape 10-54-15, Shardscapes 10-50-50, Cosmic Cyclone
10-47-31 (v4.12) and 10-42-57 (v4.11). The review's 9 items, and what was done:

1. **Rescue auto clicks killed runs** (checked: AUTO click lines Fiberglass 23, Verdant 29,
   Cosmic 6, Shardscapes 6; 0 in v4.11). Fiberglass 45% UFO: 8 auto flaps "doing nothing dies in
   22-23t", the player's own flap 7-24t later ignored, death. Verdant 7.4% / 9.2% / 26% / 50.6%:
   the same with cube mini, ball, UFO, cube. Fixed in `tryAutoClick` / `intercept`:
   - not UFO or swing (every press is its own flap there);
   - only when doing nothing crashes within `RESCUE_MAX_IDLE` = 16 ticks (it was 24);
   - your press counts as its copy only within `RESCUE_COPY` = 6 ticks (robot: also while still
     airborne). The copy cancels the auto click's planned release while it's still held, so it
     stays held while you hold (v4.12's auto release let go under your held key, so a held jump
     into a landing never jumped again). A later press is your own click, decided as usual;
   - `autoWatch`: a death before the auto click's forecast safe end, with no press since but
     its copy, marks the spot in `autoUntrusted` (auto clicks only, saves unaffected);
   - the log header no longer shows the stale "auto-click false".
2. **Searches that went on (no-hitch) without a save** (checked: resumed saves came on the first
   extra tick in 11 of 12; the no-saves ran 1-4 extra ticks and then the click went through late,
   and their deaths were logged "FORECAST WRONG (after a save)"). `MAX_RESUMES` 4 → 1; it only
   goes on while the crash is more than 2 ticks past where it stopped and at least 6 ticks away;
   one that finds nothing logs "search went on Nt and found no save" and is judged as a crash
   kind (OUT OF TIME / TOO LATE / NO TIMING WORKED), never as a save.
3. **Save watch off by one** (Shardscapes: died t126 after "fine until t125"; also 77 vs t74,
   31 vs t27). The watch now only blames a death at or before the forecast's safe end (the 6
   settle ticks were added on top; a landing's safe end already includes them).
4. **Dual diagnostics mixed P1 / P2** ("hitbox ghost 10x10 vs you 30x30, dy 148.5"). The
   ghost-death capture records which ghost died (`killerGhost2`) and the "ghost killed" lines
   measure from that player, marked "(P2)". The forecast check (`logCheckStep`) still follows
   player 1 only.
5-7. **Drift after ship teleport / size / gravity portals, robot releases, wave portals.** Not
   reproducible from the logs alone. Two changes: `copyState` now copies 33 more physics fields
   the ghost kept stale from its previous forecast (`m_hasStartedFalling`, `m_statePreJump`,
   `m_decreaseBoostSlide`, `m_touchingGround`, `m_gameModeChangedTime`, `m_landedSinceFlip`,
   `m_reverseCooldown`, ...; each only if the bindings have it, via `requires`), and a
   "forecast was off" check line now ends with "there: you y vy mode / forecast y vy mode",
   plus "(mode/size/gravity differ)" when they do (`LogCheck::notes`, recorded per tick
   alongside the path). The next logs should say which of these it is.
8. **Contradictory lines** ("crash in 0t | forecast: fine whole look-ahead (t0)"). A run that
   stopped before its look-ahead (a search's shorter target, out of time) was reported as safe
   reason 0; it's now -3, printed "alive at tN, not followed further". A base run that ran out
   of time says "alive at Nt, out of time before the end", not "crash in Nt". Also fixed: the
   held-back kind read `logPending` after it was moved.
9. **Performance.** Only the robot hold branching was changed (at most the 4 holds nearest the
   player's usual hold; Shardscapes spent 1,200-1,600 forecast ticks per click there). Hit
   checks (70-85% of slow clicks) are GD's own collision checks in each forecast tick, and the
   moved-object injection is what keeps forecasts right with moving objects; cutting either
   would trade accuracy for time, so they were left alone.

## Suspects for "v4.12 sucks" (most likely first, written before the v4.12 logs)

These are behaviors the player had **never experienced** before 4.12:

1. **Rescue auto clicks, and the 30-tick swallow.** Rescue now clicks for them for the first
   time. After an auto click, any press of theirs within 30 ticks (125 ms at 240 TPS) is ignored
   (`decision.inc`: `if (buf.autoClicked && steersP1 ...) return true;`, ended in `deliverPending`
   after `st(30)`). If an auto click fires at the wrong moment, or they need a second jump soon
   after, their own click is eaten: exactly "it just blocks my click". Auto clicks also rely on
   forecasts that are wrong more often in moving-object levels. Quick test: turn **Rescue inputs**
   off.
2. **Longer wave holds.** The wave plan moves saves up to 8 ticks past the first working timing
   (wave holds up to 16 ticks = 4 frames). Even if each pick is "safer" in the forecast, turns now
   land later than the player clicked more often, which can feel like lag or a different route.
   Quick test: turn **Plan ahead** off (also turns off all other Plan ahead features).
3. **Ship assistance.** Ship inputs can now be held up to 4 ticks. In fast feathering this may
   feel unresponsive. Quick test: turn **Ship assistance** off in the Geode settings.
4. **No-hitch resumes.** In moving-heavy levels many clicks hit the budget (Fiberglass: 68 clicks
   over 3 ms). Each such click now waits at least a tick and may be held further. Before, it went
   through at once. No setting; profile flag `no-hitch-searches` in `src/main.cpp`.
5. **Landing settle and portal settle** change which cube/robot/ball timings count (4.11 makes
   saves stricter after landings, 4.12 makes runs through mode portals count). No setting;
   constants `LANDING_SETTLE`, `PORTAL_SETTLE` in `state.inc`.

Builds of 4.9.1, 4.10.0, 4.11.0 and 4.12.0 exist, so the player can compare. The full log
(`logs/full/`) of a v4.12 session would show "AUTO click", "wave plan:" and ship lines.

## Things never confirmed in the game

- GD's step order for moved objects vs the player (first-tick grace exists because of it).
- Whether holding the button activates an orb on entry.
- How GD's collision sections handle objects the forecast moves (`injectMoved` adds them).
- CBF sub-tick parity of the forecast's first step (`buf.firstStep`).
- That a P2-side input in a one-player level is equivalent to P1 for every path in the mod.

## Useful places in the code

| What | Where |
|---|---|
| Click decision | `src/parts/decision.inc` `intercept()` |
| Forecast | `src/parts/ghost_sim.inc` `simulateOnce()`, wrapper `simulate()` |
| Scorers, searches, `decided()`, `waveTurnWindow()` | `src/parts/search.inc` |
| Rescue, wave rescue, resume, per-tick delivery | `src/parts/rescue_tick.inc` |
| Trust check, save watch, distrusted spots | `src/parts/trust_memory.inc` |
| Full log | `src/parts/full_log.inc` |
| Fixed profile of old settings | `src/main.cpp` `cbfprofile` |
| Settings read | `src/parts/settings.inc` `readSettings()` |
| Button hook (per-click setup, 4 ms deadline) | `src/parts/hooks_base_layer.inc` |
