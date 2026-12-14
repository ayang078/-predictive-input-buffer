# Recent changes (v4.9.1 → v4.12.0) and a brief for diagnosing them

Read `PROJECT_OVERVIEW.md` first for how the mod works. This file covers what changed since
v4.9.1, what each change was based on, and what to suspect now that the player says v4.12 feels
worse. Nothing here was tested in the game: CI only compiles and checks the package. Every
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

## Suspects for "v4.12 sucks" (most likely first)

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
