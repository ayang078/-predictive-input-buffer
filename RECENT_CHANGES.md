# Recent changes (v4.9.1 → v4.31.0) and a brief for diagnosing them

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

## v4.31.0 (Dec 30 / 31: 4 logs on v4.30.0, 459 deaths, 3,789 inputs; compared with 881 deaths on v4.29.0)

### Findings
- **The forecast is as good as before.** Checks more than 8 units off: 22 of 3,842 (v4.29.0), 11 of 1,973 (v4.30.0). `FORECAST WRONG`: 9.5% of
  deaths, then 8.3%. Kyouki alone 9.0%, then 8.6%; by its spinning saws 8 of 469, then 1 of 152 (`tryGetMainObject` stays).
- **What the wave was allowed to do got worse.** Late wave clicks that moved him over 30 units: 12 of 16 died within 60 ticks. 9-12 ticks
  back: 4 of 5. Held 17-24 ticks: 2 of 2. Counted 3-8 ticks after the crash: 10 of 15 (0-2 ticks: 8 of 38). `OUT OF TIME` went from 2.5% to 3.5%
  of deaths: the wave search had 24 timings to go through, not 16.
- **Every death came up to 8 ticks later** (`LATE_GRACE`), with him flying on through what killed him.
- **The trail.** v4.30.0 left the corner and drew the line on from the icon at another angle for up to 0.3 s, over bigger moves than before
  and at 720 fps. In `tests/trail_glide_test.cpp` both older ways draw lines up to 63 degrees off; v4.29.0's also jumps when a click is counted.

### What to suspect
- The trail: `glideWave` (which corners it takes out), `latePath` (corners from floors and ceilings), `HardStreak::updateStroke` in
  hooks_level.inc (points are moved for the drawing and put back).
- The icon is off the hitbox for 0.11 s after a late click, as since v4.26.

### Not fixed
- Dual, as before.
- Not a bug, it seems: 13 `UNASSISTED` ship deaths at Bloodlust 59-64%. For a run of attempts no ship click was judged while other modes
  were, then they were again: that's what Ship assistance off looks like. The log doesn't write down when it's switched.
- 44% of deaths are "next input late", 25% "too late": nothing is ever clicked for him.

## v4.30.0 (Dec 29 / 30: 10 logs on v4.29.0, 881 deaths, 7,422 inputs)

### Findings
- **Correction to v4.29.0:** the six Kyouki hazards are not switched on by a trigger. The new death lines say they stand still,
  are always on, and spin. The switched-on fix was a real bug but stopped only 3 forecasts in these logs; the remembered
  obstacles (`KillSpot`) stopped 242.
- **Rotation centers.** Where the forecast had the saw at 36837,1006 after 1, 3 and 4 ticks: 14, 43 and 56 units too high, along its own
  axis: it was swung around something far away. `fillMove` took the first object of the center group. The game uses
  `tryGetMainObject`: the group's parent, or its only object, else no center (everything turns in place).
- **The wave trail.** `glideCorner` moved a drawn corner back and the last line swung to the icon while it glided (a bend). A turn
  during the glide put its corner at the hitbox, up to 30 units from the icon and the trail's end (a flash). 191 late wave
  clicks in these logs.
- **Late clicks hit the limit.** 299 "not fixable" had tried all 8 moments (wave, ship), 52 all 12.
- **Clicks after the crash:** 58, 37, 33, 30 came 1, 2, 3, 4 ticks after it, then the wait was over.
- **Wave releases** are what he dies after most (204 deaths, 121 after presses). Held ones die 2-11%; late ones 22% (presses 12%), mostly
  because the next turn was needed within 12-17 ticks; ones nothing could be done about 51%.
- 80 wave and 149 ship clicks had a crash well past the longest wait and no timing within it.

### What to suspect
- Moved too far, or onto another way: `LATE_MAX_SHIFT`, `LATE_MAX_SHIFT_WAVE`, `LATE_MAX_CLICK` (late_click.hpp).
- A death feels late: `LATE_GRACE`.
- Something wrong right after two late clicks: `lateKeepSink` (the noted ticks are the replay's, not the real ones).
- Icon a little off from the hitbox for up to 0.3 s after a late wave click: that's the glide (`glideWaveSpeed`).
- Rotating blocks predicted worse on some level: `tryGetMainObject`.

### Not fixed
- Dual (Kyouki 45%, 58%, 72.5-76%): Late clicks are off there. The gravity pad at 72.7% still flips the wrong one in the forecast.
- Nearly half the deaths (421 of 881) are "next input late" or no click at all: nothing is ever clicked for him.

## v4.29.0 (Dec 28 / 29: 15 logs, 1,711 deaths, 12,990 inputs; 9 logs on v4.28.0, 6 on v4.27.0)

### Findings
- **Hazards that switch on ahead of you never hit the forecast.** `GJBaseGameLayer::collisionCheckObjects` only files solids
  and hazards; `checkCollisions` tests them after all lists and skips any with `m_isGroupDisabled` (reference code, lines
  1493 / 1520). The mod switched a predicted object on around `collisionCheckObjects` only, so it was off again by then.
  Orbs and pads are handled inside that call and did work. In the logs: 48 Kyouki deaths on six hazards (x 7667, 7813, 8133, 9355,
  36837, 37359), every one with the path right and the hazard never in the forecast. That these six are switched on by a
  trigger is likely, not proven: the logs didn't say (they do now).
- **Orbs were never let go of.** The game calls `resetTouchedRings(false)` every tick before the collision check; the hidden
  players didn't. So a press after an orb still used it: Kyouki 72.5%, all of +1..+16 "crash in 3t", 33 deaths there.
- **Decoy orbs.** Kyouki 86.3-87.4%, ship, pink orbs: 8 uses, 8 deaths, 3 of them from a press the mod held 2-4t into one.
  Over all logs a ship press held into an orb lived 12 times and died 10 times, so no flat ban.
- **Dual gravity.** `flipGravity` in the game turns the other player as well; the forecast's didn't. Every check at Kyouki 56.1%
  and 72.7% was off because of it, and 72.7% was then left alone.
- **Teleport pairs (747)**: 21 checks in 6 levels 10 units behind (7 small) and at the wrong height.
- **Spider "first tick" excuse**: 8 of 8 excused flips died within 14 ticks.
- **"Same crash" stop**: Kyouki 76.0-76.2%, an early press does nothing until you reach an orb at +9t; the search stopped at +3.
- v4.28's wave hold rule: 218 of 247 held turns lived.

### Changes
- `wakeNear` / `sleepAgain`: on for the whole check, handed over once with the moved objects.
- `simToggle`: only what you can touch (the limits of 2000 / 256 filled up with decoration), and an earlier attempt's state
  (`seenState`) goes before the trigger's. Not for toggle orbs. The same for moves: tracked places go before scripted ones.
- `KillSpot`: a hazard that really killed you stops a forecast that goes through the same place. Forgotten once you live 3
  ticks inside it. A death on something that wasn't known yet no longer switches the spot off.
- `OrbMemory`, `lostOrb`, `shipAt`, `lateFits`, `resetTouchedRings`, linked gravity, `ghostTeleport`, `idleActAt`.
- `collectMovers`: over 8 units in one tick counts as a speed only if the tick before went the same way.
- Log: what the killer looks like and how it moved; `obstacles:` in the summary; deaths past the look-ahead are no longer
  called `FORECAST WRONG` (30 of 110 were).

### What to suspect
- Clicks held for something that isn't there: a toggle predicted wrongly now really blocks. `simToggle`, `seenState`.
- An orb you do want isn't clicked: `orbMemory.decoy` (needs: died every time used, and lived past it once).
- A press held past an orb you wanted at a new spot: `lostOrb` (only where that press outlives not pressing).

### Not fixed
- Kyouki 73.3-73.5% (34 deaths) and Shadow defeated circ 77% (18), dual wave: the turns come too late, and Late clicks are off in
  dual since the v4.26.0 crash.
- Ship "next input late / too late": 212 deaths. Not touched without his yes.
- Spider mismatches at Kyouki 4.5% and 67.7%, the pink pad at 29.5%.
- The first time at a new spot, nothing is remembered yet.

## v4.28.0 (Dec 28: 10 logs on v4.27.0, 1,170 deaths)

### Findings
- Forecast checks: 1-2% more than 8 units off. The forecast isn't the main problem any more.
- 1,508 wave turns: lasting 16 ticks or less without another turn, and not tapping (last gap longer than that): 214 of 253 ended
  in a crash. Up to 24 ticks with a turn within 8 ticks of it that lasted much longer: 59 of 60. Same spot, other lives: Sonic
  Wave Infinity 38.25% x 21688-21691 13-15t, x 21696 53t; 54.73% x 30903 14t, x 30890 47t; Shadow 53.9% x 12239-12259 12-16t,
  x 12246 / 12250 42t.
- Holds, one session at a time: where all his last (up to 3) holds within 24 x 40 units were longer than the limit, 84 of 119
  went wrong; where one was shorter, 20 of 148.
- Ship nose: `lateMove` copied the hidden player's angle, worked out from an `m_lastPlayerPos` it never got; the real one stayed
  behind. Read from the code, not seen in a log.
- Robot late clicks were judged with one hold length only.

### What to suspect
- A wave turn held back or moved where he meant to turn quickly: `clipsCorner` (gap), `turnMemory.wanted`.
- Late clicks that keep you alive but on the wrong way: `lateAsk.best`, log line `no moment made it all the way`.

### Not fixed
- Shadow 45.1% (x 9733): right after a respawn the forecast's x falls behind (10 units by t10), cause unknown.
- Shadow 57.2% cube: blocks moved by several triggers.
- Wave in dual: only waiting, no Late clicks there (v4.26.1's crash).
- Late clicks right after a respawn: there are no earlier moments to go back to.
- Ship "next input late": the ship's decisions weren't touched.

## v4.27.0 (Dec 27: 12 logs on v4.26.2, 1,458 deaths)

### Findings
- Kyouki 66.9% (x 27493): 40 deaths, 10+ presses at a moment that worked on another attempt were "no timing". The ball rides under a
  slope from x 27345 to 27374. `getModifiedSlopeYVel` scales the push by the time on it (`m_totalTime - m_slopeStartTime`); the
  ghost's `m_totalTime` never moved. `isSafeFlip`, `isSafeMode` and `isSafeHeadTest` use it too.
- 97 forecast checks off without a death: in 37 of them the ghost took a size or mode portal early. The game tests turned
  objects with `m_shouldUseOuterOb` box against box, the hook only used the upright box.
- 27 of 178 "FORECAST WRONG" deaths by obj 187 (a saw), at two fixed spots. `injectMoved` ran in `postCollision`, after the game
  had gone through its solid and hazard lists.
- "Too late" clicks were 6 ticks late in the middle (cube-like modes) and 2 (wave / ship): reach isn't the problem.

### What to suspect
- Forecasts that now crash on moving blocks they used to pass (`+N added`): position of a mover carried on wrongly.
- `tracks.inc`: an object placed from an old attempt after the level did something else (`slack`, `strikes`).
- `ghostSpent` for portals: relies on `canBeActivatedByPlayer` being called for them.

## v4.26.2 (Dec 26: crash log from v4.26.1)

Null `lateSnaps2` when a single-player replay turned dual. See HANDOFF.md, "NOW".

## v4.26.1 (Dec 26: crash log from v4.26.0, only in dual)

See HANDOFF.md, "NOW". Suspects taken out of duals; if it still crashes there, look at `aimRoute` in duals, `spawnFrame`
and the `HardStreak::updateStroke` hook, which are what's left of v4.26.0.

## v4.26.0 (Dec 26: 24 logs on v4.25, about 2,970 deaths)

### Findings
- **Regression from v4.25:** `pressResume` sent 355 presses up to 4 ticks late after finding nothing (Climax 87, BEING HOME 60,
  Shardscapes 42).
- 205 late wave clicks moved the player: 13 units in the middle, up to 44. All in one tick, icon and trail with it.
- The worst spots are duals, where Late clicks did nothing: Climax 58% and 41%, Wavterminal 52.5%, BEING HOME 36%.
- Wavterminal 52.5% (ball + spider): the first timing that lands (x 23942) leaves no second press; from x 23948 on there is one.
- 212 spider holds only had to live 12 ticks longer: 32% dead within 60 ticks, 16% for full saves.
- 67 spots switched off after one death.
- A restart takes 60-130 ms, all of it the game's. Whether the next frame plays that time at once isn't known: it's logged now.

### Changes
See PROJECT_OVERVIEW.md, 4.26.0.

### What to suspect
- Icon off its hitbox after a glide: `glideClear` puts `m_mainLayer` back only if nothing else moved it.
- Song and level apart after a practice respawn: `spawnFrame`.
- Spider or ball presses held a little when they were fine: `routeDead` calls it a dead end when two quick presses are needed.

## v4.25.0 (Dec 25: 2 Kyouki logs on v4.24, 585 deaths)

### Findings (presses outside wave / ship that crashed, against the nearest press of another attempt that worked)
- 81 late presses; 39 of them in an orb, 35 of those without a `LATE CLICK` line: `lateFix` left when `realOrbs` had grown since the click.
- The other silent late ones: dual (not supported), or made right at the respawn.
- 63 early presses. 34 out of time (the search only went on for crashes 20+ ticks off), 12 "too late" / "same crash",
  8 at spots left alone, 7 without a search line.
- 21 of 83 failed forecast checks began with the ghost taking a gravity portal or pad at t0-1 that the player had just been
  through. `canBeActivatedByPlayer` said yes to everything for the ghost.
- 36 spots were left alone for the session, 34 deaths there.
- 28 deaths at 9% have the assistance switched off by the player.
- **Wrong in v4.24:** `NearCache` was meant to skip decoration. The lists hold none (`17345 objects, 17345 that matter`), so it
  gains next to nothing. Time goes into the game checking thousands of real objects (14-20 us a tick in Kyouki).

### Changes
See PROJECT_OVERVIEW.md, 4.25.0.

### What to suspect
- Orbs fixed late: ring flags are cleared for the replay and put back (`latePlay`); visuals of the orb aren't repeated.
- Clicks held longer than before where the forecast is wrong (`without it you live Nt` in the no save line).

## v4.24.0 (Dec 25: 4 logs on v4.23: Kyouki, Shadow KOCMOC, Slaughterhouse, Verdant Landscape)

The player: some cube clicks in Slaughterhouse and KOCMOC can't be buffered or are corrected inaccurately. Named: the
jump from one two-block pillar over three spikes onto another (19.6%), and the one near the end of the cube through a
gap between two spikes to a lower surface (taken to be 20.4%).

### Findings
- Slaughterhouse 19.6%: presses at x 5506 / 5508 / 5510 crash at t118 / 117 / 115 into the side of the next pillar (y 345,
  no object), x 5512 lands at t112. 3 forecasts each, no search: the late crash rule passed them (crash >= 90t and
  `baseTouchedDown`). Since the landing settle (v4.11) that rule could only fire on crashes right at a landing.
  KOCMOC 84.97% (t124, 6 forecasts) is the same.
- The base run alone cost 3.4 ms there: a crash at a landing runs the plain forecast, a re-jump, and the plain one again.
- `best +1t -> 0t` (13 presses in the four logs): the 4 ms limit hit inside a timing, `StopSearch` ended the search with
  `budgetCutK` = 0, so it neither went on nor said it was out of time. Causes read NO TIMING WORKED.
- Slaughterhouse 20.41%: the search went on once, spent it on the base run again, was cut off at +9 and gave up; the
  same press 9 units later was saved with +2. 20.48%: too late by a few ticks, same crash (t65) at every timing, never given
  to Late clicks (limit 30t for such crashes).
- KOCMOC 27-28%: the wave slides along blocks (vy 0) and 86 of its 105 "crash" verdicts on a surface were wrong
  (Slaughterhouse 30 of 42), nearly all "crushed" by no object. The game's `Special` objects (type 40: letter blocks) were
  filtered out of the ghost's hit checks.
- Late clicks: 109 counted; 34 of those were followed by a death within 60t.
- **Open:** Kyouki 9.3%: robot, blue orb (obj 84 at 3825,891): in 9 of 23 presses the forecast's gravity flips back within 8-9
  ticks and yours doesn't. 5.0% and 22% look the same. The cause isn't known; the check line now lists what the forecast used.

### Changes
See PROJECT_OVERVIEW.md, 4.24.0. Tests: `tests/cube_search_test.cpp` runs the real `searchDelay` and `NearCache`.

### What to suspect
- `forecast lists: one changed during a tick`: the assumption behind `NearCache` is wrong somewhere; it switches itself off.
- Waves held where they weren't before: the D block forecasts.

## v4.23.0 (Dec 25: 2 logs on v4.22, Verdant Landscape and Defeated Circles)

The player on v4.22's Late rescue: "it intrudes way too much on my normal gameplay. it also often takes the wrong
route [...] clicks at the wrong time half the time". Also: remove Straight fly, the ship "feels really good" with
the current settings, make the menu smaller and better looking.

### Findings
- 297 rescues. The player's own click followed 169 of them, never came after 128.
- Deaths within 60 ticks: 90 of 128 where no click came; 2 of 45 where it came within a tick; 18 of 64 where it came
  7+ ticks later. So acting without the player is what fails, not the timing.
- The 169 own clicks against the crash "doing nothing" predicted: 110 before it, 28 at it or up to 4 ticks after,
  9 at 5-6 ticks, 22 later.
- Respawns, now measured: a restart took 26-136 ms, and the time outside the game's own `resetLevel` was 0-0.2 ms.
  (Hooks that run inside `resetLevel`, from this mod or others, count as the game's time there.)

### Changes
1. `late_rescue.hpp`, `lateRescueTick` and everything around them are removed. Nothing is clicked for the player.
2. **Late clicks** (`src/late_click.hpp`, `lateNote` / `lateFix` in `rescue_tick.inc`, setting `rescue-inputs`, key 9).
   - `lateNote`: at the start of each tick your state goes into a ring of hidden players (`lateSnaps`, 16).
   - A click that ends in "no save" sets `lateAsk` (base within 55 ticks, 30 when it's the same crash at any timing).
   - `lateFix`, a tick later: the ticks since are played again (`latePlay`, moving objects frozen where they are now)
     with that click 1..8 ticks earlier. The first state that then lives the whole look-ahead (`lateScore`, the same
     scoring as clicks) is put on the player by `lateApply`: `copyMotion`, y, rotation, gravity, plain orbs used. x stays.
   - It never goes back past another input, a portal, a speed change, a used orb, a dash or a respawn, and moves you at
     most 45 units.
   - `lateHoldDeath`: a death waits `LATE_GRACE` = 4 ticks for a click. A click then is judged from before the crash.
     `lateLag` keeps the log and the trust checks counting from the crash itself.
   - Two deaths right after one at a spot switch it off there for the session (`lateBad`).
   - Single player only, no dual, no platformer. Ship only with Ship assistance on.
3. **Straight fly removed** (setting, code, menu).
4. **New menu** (`menu.inc`): 224 x 240 (was 400 x 280), Exo 2 font, all drawn in code; the Timing page is gone.
5. `copyState` split: `copyMotion` is the physics state alone.

### What to check in the next log
- `LATE CLICK: counted` lines and what follows them, `not fixable`, and the summary's `late clicks:` line.
- Any odd look after one (rotation, trail, gravity): it writes the real player's state, which nothing before v4.23 did.

## v4.22.0 (Dec 25: 13 logs, v4.20 and v4.21)

The player: "can you figure out a way to fix the late clicks? [...] maybe with a rescue or something?
something i can turn on and off?" and "when i have this mod turned on, it makes the respawn times in
practice mode inconsistent, also with huge frame drops when i die multiple times in a row at the same
checkpoint".

### Findings

**Late inputs, Dec 24 + 25 logs together (33 logs, 3,584 deaths):**

| Cause | Deaths | wave | ship | cube | other |
|---|---|---|---|---|---|
| TOO LATE | 940 | 311 | 327 | 175 | 127 |
| NEXT INPUT LATE | 1,030 | 460 | 291 | 160 | 119 |

70% are wave and ship, which the old Rescue never touched. All 33 logs had Rescue off.

**v4.21 confirmed in play:**
- Orb clicks: 15 of 23 measured forecasts exact (v4.20: 1 of 10).
- Between-tick presses: 2 made (Shadow defeated circ's first jump, x 143-151); both cleared it. The
  working window was 0.31 of a tick (1.3 ms). 14 other tries found nothing between the ticks.

**Respawns.** The logs up to v4.21 only have tick counts, so no log shows a stutter directly. What the
code did wrong at a death or respawn:
- `fullDeath` wrote and flushed the log file on the game's thread at every death. (v4.14 moved writes out
  of clicks after one click with a write took 98.5 ms.)
- `resetLevel` kept `firedMoves`, `triggerFires`, `pendingSpawns` and `watched` from the attempt you died
  in. Moves that hadn't fired yet after the respawn counted as running, and every watched object that
  jumped back looked like it moved hundreds of units a tick.
- `scanMoveTriggers` went through every object again (221,205 in Kyouki) whenever the object count changed.
- `startTriggerCheck` could go through a whole group (thousands of objects) when a trigger fired.
- Ruled out: forecast cost doesn't grow with repeated deaths at one checkpoint (median 6.6 us a tick for
  the first five attempts, 9.1, 8.4, 5.1, 4.2 after), and clicks stay under their 4 ms limit (one of
  about 15,600 reached 10.4 ms).

### Changes
1. Late rescue (see PROJECT_OVERVIEW.md, "Late rescue"). `tests/late_rescue_test.cpp` plays the planner in
   toy wave / ship / cube levels: a player 2-10 ticks late finishes 0 of 60 runs without it and 60 of 60
   with it, a player on time triggers it 0 times, and with no input at all it acts once. That tests the
   rules with perfect forecasts, not the game.
2. The log has its own writing thread (`LogWriter`).
3. `forgetRunning`, `saveRunning`, `restoreRunning` (attempts and checkpoints).
4. `scanMoveTriggers` only looks at added objects; `startTriggerCheck` stops after 300.
5. Log: `respawn:` and `slow frame:` lines in real time.
6. `wave-rescue` is gone from the settings and the menu. `rescue-inputs` now defaults to off.
7. Keys 8 (assistance) and 9 (Late rescue) no longer act while a text box is focused. With
   `allow-in-text-inputs` on, typing an 8 into the level search switched all assistance off, and that is
   remembered. No log shows it happening; it was found by reading the code and Geode's source. 7 and F8
   still work in text boxes, as v3.7.2 meant them to.

### What to check in the next log
- `respawn:` lines. If "the game" has nearly all of the restart time, the stutter is the level's own reload
  (or another mod), not this one. If "this mod" is more than 1-2 ms, look there.
- `LATE RESCUE: made` followed by `yours came Nt after it` is the intended case. Many "your own never came"
  lines mean it acts where the player didn't mean to click.
- Deaths marked `Nt after a LATE RESCUE`.

## v4.21.0 (Dec 24 / 25: 20 logs on v4.20, 12 levels)

### Findings

**Defeated Circles, first jump (mini cube, 0.5x, double spike at x 165 / 197): 45 presses, 0 held.**
- 25 crashed at t65-66 (landed on the second spike), 19 ran into the first, 1 cleared.
- Same tick, different part of it: @0.14 / @0.15 landed on the second spike, @0.63 and later hit the
  first, one press in between cleared. The window is under half of one 240 Hz tick.
- Held presses were always delivered at a tick start, so no delay could work ("NO TIMING WORKED").
- 3 of the 25 were already in the last tick before the window: those still can't be moved.

**Orb clicks: the forecast was never exact.**
- Clicks that used an orb on the press: 0 of 14 measured forecasts matched exactly (0.2-4.0 units off).
  Every other press: 337 of 360 matched to 0.0.
- "orb used" is logged at the press position (890 of 1014): the game uses a touched orb inside
  `pushButton`. `copyState` cleared the ghost's `m_touchingRings`, so the ghost used it one step late.
  On the ground it jumped first (Fiberglass 59.2%, robot into a dash orb).

**v4.20 checked:** releases where only the forecast flipped gravity went from 40 of 57 check failures to 0
in these logs.

**OUT OF TIME:** 230 of about 2,030 deaths, 56 of them cube / ball ground presses.

### Changes
1. Between-tick presses: `subK` in `searchDelay`, `refineSubTick`, `pressFrac`, `slideAlong`, `subCut`.
2. `copyState` copies `m_touchingRings`.
3. `groundResume`: up to 2 more ticks of searching for ground presses with base >= 20t.

### Not fixed
- Crushed deaths the ghost doesn't see right after a practice respawn (Cosmic Cyclone 79.4%).
- Clicks already too late (TOO LATE / NEXT INPUT LATE: about 1,120 deaths).

## v4.20.0 (Dec 23: Shardscapes x2, Fiberglass, v4.18)

The player: robot clicks with red orbs, double blue orbs, double green orbs and a triple green
orb "all feel bad".

| Log | Attempts | Deaths | LEFT ALONE | Check failures |
|---|---|---|---|---|
| Shardscapes 12-07 (all robot) | 122 | 112 | 37 | 34 |
| Shardscapes 12-10 | 62 | 61 | 9 | 23 |
| Fiberglass 12-03 | 86 | 85 | 7 | 20 |

### Findings

**The ghost re-used orbs you had already used.**
- In a forecast, `canBeActivatedByPlayer` let the ghost use any orb it hadn't used in that run
  (`orbsUsed`, cleared per run). The game doesn't let you use an orb twice (unless it's set to
  multi activate). Every forecast made while you were still inside an orb you'd just clicked could
  click it again: on a release by the "assume you click orbs" auto click, on a press as the orb
  the press went to.
- Shardscapes: 40 of 57 check failures were a release where the forecast changed gravity at
  t2-t4 and you kept yours (30 green-orb jumps, 10 blue-orb flips). Examples:
  - Green orbs, 69% (x 15440-15480), 81% (x 18100-18135), 89% (x 19950): "you robot vy 7.8 /
    forecast robot upside down vy -10.79" at t2.
  - Blue orbs, mini robot at 0.5x, 22% (x 4856, 5098): the forecast flipped back at t4.
- Each one switched the spot off: 46 LEFT ALONE deaths in the two Shardscapes logs.
- Presses on the second orb of a pair sometimes forecast no orb jump at all while you got one
  (#374 at x 15462, #279 at x 12550): consistent with the press going to the used orb.

**The check counted a release's forecast orb click as "your click used the orb".**
- The check limit took any orb use within 2 ticks of the input as the input's own, so a release
  whose forecast auto-clicked an orb at t1-t2 was compared through that click.

**"ORB timing" moved orb clicks you'd already landed.**
- `alignOrb` with Plan ahead tried other timings whenever pressing now used the orb but crashed
  anywhere in the look-ahead (through later orbs it clicks by itself), then took the middle of the
  safe timings. That gave moves of 3-12 ticks:
  - Shardscapes 68%: 5 of 11 tries.
  - Shardscapes 70.7%: 4 of 12 tries.
  - Shardscapes 69.26% (#310, x 15455, the second green orb): +6t.
  - Fiberglass 56.6% (cube, 4x): 5 of 5 tries, +5 to +12t. You died in the robot part after the
    portal each time.

**Not changed: most NO TIMING WORKED deaths had forecasts that matched to 0.0 units.** The click
needed to be earlier, which a delay-only buffer can't do.

### Changes
1. `buf.realOrbs[2]`: orbs the real P1 / P2 used this attempt.
   - Filled by the real `ringJump` (motion, gravity, dash or position changed) and `startDashing`.
   - Multi-activate orbs are excepted.
   - Cleared in `resetLevel`, `init` and `onQuit`.
   - The ghost's `canBeActivatedByPlayer`, `ringJump` and `playerTouchedRing` treat them as used:
     no auto click, not "your next orb", not `firstOrbTick`.
   - Route forecasts from a saved state (`simFrom`) keep the old rule.
2. `orbCheckLimit` (forecast check and trust check):
   - Only a press's own orb use extends the check to the next orb.
   - A use after the forecast's auto click (`autoOrbTick`) doesn't count as the press's own.
   - No check goes past the forecast's first auto orb click.
3. `alignOrb`, when pressing now already uses the orb:
   - If `nextClickAt` finds a later click that makes it, the press is left alone (the v2.83 rule,
     which only applied when no timing was fully safe).
   - Otherwise the pick stays within 3 ticks of the first safe timing, not the middle.
4. Full log: "orb used at x, y (obj id), you at x, y" for each real orb use.

## v4.19.0 (Dec 23: Kyouki x2, Cosmic Cyclone, v4.18)

Kyouki 11-55 (281 attempts, 1 completion) death causes:

| Cause | Deaths |
|---|---|
| NEXT INPUT LATE | 75 |
| TOO LATE | 69 |
| FORECAST WRONG | 42 |
| NO TIMING WORKED | 29 |
| LEFT ALONE | 28 |
| NO INPUT | 21 |
| OUT OF TIME | 15 |
| YOUR HOLD | 1 |

**v4.18 in use**
- 17 aims across the three logs. None was followed by a death from that press (the deaths
  that came after were 53-110t later).
- 7 holds excused ("spot kept").
- 2 left-alone retries.

**Distrust**
- 64 events. 43 were from checks.
- Of the 25 checks that could be matched to an input, 20 were 8-12 units off with mode / size /
  gravity differing: wave 8, robot release 6 (gravity, at t2-4), ship 4, cube 1, ball 1.

**FORECAST WRONG with "matched within 0.0 units"** (about 15)
- A hazard the ghost didn't hit while its path matched exactly. Examples:
  - 91.66% obj 678, 4 deaths.
  - 35.8% obj 218.
  - 69.08% obj 177.
- Likely moving or rotating hazards. `predict-moving-objects` is off by profile.

**Change:** `logCheckStep` sets `wrongAt` only for err > 12. The `differs` (mode / size / gravity)
case alone no longer counts. The `offAt` (8 units) reporting is unchanged.

**Logging:**
- `deliverPending` notes a scheduler timeScale change ("game speed now").
- Attempt lines add "at N.NNx speed" when not 1x.

## v4.18.0 (Dec 21 full logs: Shadow KOCMOC, KOCMOC, Fiberglass; Kyouki console)

### Findings

**Shadow KOCMOC mini double spikes (0.5x, x ~760 and ~1065)**
- **The forecast is a tick or two generous at both ends of a narrow window.** KOCMOC: 764 and 768
  were judged safe and died; 767 lived. Shadow: the +5t save from 760 (to ~765) died; 766 lived.
- **The search returns the smallest working delay.** v2.28 robust and v4.4 wider only run with
  time left, and these clicks took 3.3 ms (237 movers).
- **The second spot was distrusted** by a check that went off at t21. You held 45t, so the cube
  re-jumped on landing while the forecast had let go at its tap. That left 4 LEFT ALONE deaths.
- **1.2%: "NO TIMING WORKED" from x 268.** `sameCrash` stopped after delays +1..+4 all crashed at
  t15-16. Not pressing lived to t28, and pressing 17t later lived.

**Fiberglass 45-46% (UFO mini into wave mini): about 70 deaths, 43 of them LEFT ALONE**
- **Distrust came from:**
  - checks on UFO presses held 16t into the wave portal (you vy +9.6, forecast -9.6, at t14);
  - one gravity mismatch at x 15918;
  - one save-death.
- **#595 (x 15697)** was "fine until t47" and died at t17, 6 times. Not explained.

**Kyouki (console):** 25 spots distrusted in one session. Over all logs, holds longer than the tap
explain 2 of 2 KOCMOC, 4 of 7 Shadow and 11 of 36 Dec 20 Kyouki check distrusts (including 72%).

### Changes

1. **Hold excuse.**
   - **Where:** `LogCheck.releaseAt` (delay + releaseAfter, for presses) and `Trust.tapEnd`.
   - **Rule:** once the game still holds past it, a gap over 8 units ends the check, and no
     distrust follows. It's reported as "then you were still holding after its tap".
   - **Death cause:** YOUR HOLD.
   - The existing robot `trust.release` rule is unchanged.
2. **Aim.**
   - **Which presses:** cube / ball saves from `searchDelay` (`groundPress`), not dual, not from
     memory, not resumed, with `saved - early >= 2`. These get `QueuedInput.aim*`.
   - **When:** `deliverPending` runs `aimHeldPress` once, a tick after the click, with a 3 ms
     deadline.
   - **What it tries:** `simulateOrbs` at delays ticksLeft+0..+8 from the current state.
   - **Pick:** a + min((b-a)/2, 4), where [a, b] is the first working run. Every queued input
     and `buf.shift` move by the pick.
   - **The click's checks after a move:** trust and logCheck are turned off. saveWatch and the
     click's save mark are extended.
3. **Too-late probe.**
   - **When:** `sameCrash` stops `searchDelay` on a press with k < base - 1.
   - **Probe:** `noPressLivesPast` runs a skipPress forecast to base+3.
   - **If it lives:** the search continues from base - 2 (`pressCausedCrash`).
   - No-hitch is off since v4.14; its gate also accepts this case if it's ever turned back on.
4. **Left-alone retry.** `leftAloneDeath(x)`, from `destroyPlayer`, runs when the last click was
   left alone within 90t.
   - After 3 deaths within 30 units, it clears `untrusted` / `verifiedFor` within ±60 units.
   - It logs "trying again at this spot".

### Not changed

- **Portal / gravity timing mismatches.** Many Kyouki distrusts are 8-10 units with mode / size /
  gravity differing at t2-t20. Calibration was part of the rejected v5.
- **Fiberglass #595.**
- **OUT OF TIME on very mover-heavy levels.** KOCMOC: 16 deaths, 1000+ movers, 18 us per tick.

## v4.17.0 (Dec 21 console exports: Fiberglass, Kyouki, Cosmic Cyclone, v4.16)

The player: "that dash orb was literally impossible with the buffer on … so i turned it on and off to
click it." These logs are console exports (no input or death lines). The Dec 15 Fiberglass full log
has the same spot: input #220, ball on ground at x 6665, speed 4x.
- "as you did it: crash in 40t (obj 218)", then "SAVED press +16t 39->120".
- The player let go 13t after the press.
- DEATH 21t after the click: crushed, "FORECAST WRONG (after a save)".
- Dec 21: the same +15..18t save, death 4-5t after it fired, 5 attempts in a row. Then
  killswitch off at 6001 and on at 6585.

Findings:
1. **The forecast never lets go of a dash.** `ghost_sim.inc` v2.16 extends `releaseAfter` while the
   ghost is dashing, so the as-is press dashed until it hit a spike, and the search held the press
   instead.
2. **The save-death checks never ran.** `destroyPlayer` called `saveWatch.active = false`,
   `autoWatch.active = false` and `clearSaveMarks()` before `trustDeath()`, which is where
   `saveWatchDeath` and `saveMarkDeath` judge them.
   - None of their messages appears in any log since v4.13.
   - Replaying the rule over the old full logs: 85 deaths with no press after a held click, inside
     its vouched window (non-wave / ship).
3. **False distrust on the first tick.** Fiberglass "the forecast was 174 / 71 / 49 units off 0t
   after a click" (ship). `logCheckStep`'s teleport test needs a previous tick, so the first tick
   always counted as wrong.

Changes:
1. **Save-death checks run.** In `hooks_level.inc` the clears now come after `trustDeath()`.
   - In `saveMarkDeath`, steered (wave / ship) marks no longer collect "followed" strikes. Only a
     death with no input after the save counts for them; 53 such cases in old logs would otherwise
     have struck wave spots.
2. **Dash let-go test.**
   - **Recording:** `buf.dashLetGo` makes the ghost let go at that tick if still dashing. Each
     forecast records `ghostDashStart`, and `noteDashCrash` sets `dashCrashSeen` /
     `dashCrashStart` when it dies dashing.
   - **In `decision.inc`, after runBase:** for a non-wave, non-ship press whose as-is crash came
     mid-dash, let-go points from dash start +3t to the crash -2t are tried in 3t steps (at most 12),
     with `simulateOrbs` to min(horizon, crash + 40).
   - **Result:** if one lives, base = horizon (no hold). Logged as "dash: holding the dash crashes
     at tN, letting go of it at tM makes it …".
3. **First-tick guard.** In `logCheckStep` and `trustStep`, an error > `TELEPORT_CALM` (30) before
   any matched tick ends the check as a teleport, with no distrust.

Not changed, noted:
- Kyouki dual UFO + ship (P2): about 45 deaths with "SAVED press +4t 5->48 [max 4]" at each
  respawn, then a release "too late". There's no evidence the hold caused them, and it needs a full
  log to judge.
- Fiberglass dual ball + spider: P2 spider forecast teleports into a spike at t0, giving partial
  "+6..9t 0->12 (wider)" saves. v4.6's first-tick rule excludes dual.

## v4.16.0 (Kyouki_2026-12-20_12-46-08, v4.15)

Findings (2353 inputs, 583 deaths, completed in practice):
- **Cube presses:** after a save, 1% died within 60t (75 saves); passed, 43% (162); no save,
  66% (47).
- **71 spots were distrusted** (v4.14 `distrustAround` and the trust check), about 15% of the
  level.
- **Kyouki 72% (151 deaths):** the forecast matched for 16-29t after a jump, then went 11-14
  units off, so the spot was distrusted. Then:
  - Early ground jumps (x 29780-29810, as made: obj 177 in 4t, which the forecast had right)
    were left alone and died.
  - The jumps that got through were made at x 29811-29828.
  - Across the level, 42 cube deaths came right after a press "left alone" (24 logged, 18 with
    the note throttled) that crashed within 2-7t.
- **Death causes for those read "TOO LATE: no later timing dodges it"**, but no timing was
  searched.
- **Not fixed:**
  - 48 ship deaths "FORECAST WRONG: you died at tN before the t(N+5..15) crash, matched within
    0.0 units". The forecast is in the same place but doesn't hit the spike; most likely moving
    hazards a few ticks off.
  - 54 forecast checks show the forecast in another size, mode or gravity than the player.

Changes:
1. **`verifiedFor`** (`trust_memory.inc`): per untrusted slice, the shortest time a forecast
   matched before it went wrong.
   - It comes from `logCheck.wrongAt` (`checkDistrustStep`) and `trust.index` (`distrust`).
   - Where that isn't known (`saveMarkDeath`, `saveWatchDeath`), it's 0.
   - `verifiedNear(slice)` gives the minimum over slice ±1.
2. **`decision.inc`, distrusted block:**
   - **When:** a non-wave, non-ship, non-robot press whose as-made crash `base` is under
     `verified - 2` (and that window is at least 8t).
   - **What:** it searches delays 1..maxDelay with that short window as the horizon.
   - **Pick:** the middle of the first run of delays that get through (capped at the first + 8).
   - Logged as "SAVED ... [forecast here was right for Nt ...]".
   - A death after such a save goes through `saveMarkDeath` (matched 0), which leaves the spot
     fully alone from then on.
3. **"LEFT ALONE" death cause** (`buf.leftAlone`, `fullLog.lastLeftAlone`).

## v5.0.0: rejected and reverted (Dec 20)

v5.0.0 ("the pilot": a background route planner that held each input until the planned one,
with all settings removed) was played and rejected: "actually horrific, remove all those
changes and never do that again". It has been fully reverted; the code is v4.15.0 again. Do not
reintroduce it. HANDOFF.md section 00 has the details.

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
