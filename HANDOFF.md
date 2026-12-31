# Handoff brief: Click Before Frames (BASU), v4.31.0

This is for another model (or person) picking up the mod. Read it first, then
`PROJECT_OVERVIEW.md` (how the mod works), then `RECENT_CHANGES.md` (every change since
4.9.1 and the evidence behind it). Sections 0-6 were written on Dec 17-18 2026 for v4.15 and are kept
for their findings; section "NOW" is the current state and wins where they differ.

## NOW (Dec 31 2026, v4.31.0)

**State:** v4.31.0, not played yet. The player on v4.30.0: "feels like so much marginally worse", "the buffer feels relatively
similar but the wave trail genuinely got worse and i feel like predictions got worse". Both came from v4.30.0's wave changes; they
are undone, and the trail is drawn a third way that a test checks. See RECENT_CHANGES.md, v4.31.0.
**Check first in the next logs:** late wave clicks: at most 8t and 30 units. What he says about the trail: no log shows it.
**Lesson:** he feels wave changes at once. Longer windows there cost more (visible moves, late deaths) than they save.
**Biggest gap left:** dual. Late clicks are off there since the v4.26.0 crash (cause not proven).
**Still open, needs his yes:** the wave's corner rule for the ship.

## Before that (Dec 30 2026, v4.30.0)

**State:** v4.30.0, not played yet. The player on v4.29.0: "the mod feels super good already", but the wave trail bends or
flashes somewhere else, "some of the wave releases don't feel that good yet", and he wants longer windows: "the most and
best assistance possible". See RECENT_CHANGES.md, v4.30.0.
**Check first in the next logs:** `LATE CLICK: counted ... Nt earlier` with N over 8 / 12: how many of those lived on; new
`FORECAST WRONG` at Kyouki 19%, 89.6%, 90.9% (rotation centers); `check:` lines now say what you really used and `(P2)`.
**Biggest gap left:** dual. Late clicks are off there since the v4.26.0 crash (cause not proven).
**Still open, needs his yes:** the wave's corner rule for the ship.

## Before that (Dec 29 2026, v4.29.0)

**State:** v4.29.0, not played yet. The player on v4.28.0: "the mod feels really good where it is but i think it can be
better"; many clicks at the end of Kyouki aren't buffered, late clicks take orbs in the ship that are meant to be skipped.
Most causes were in what the forecast sees. See RECENT_CHANGES.md, v4.29.0.
**Check first in the next logs:** the death line now says what killed you looks like (`it: WxH, radius, groups, moved Nt
ago, last time x,y from here`) and the summary has an `obstacles:` line. If `FORECAST WRONG` on a hazard is still common,
those say why.
**Still open, needs his yes:** the wave's corner rule for the ship ("next input late / too late", 212 ship deaths in these
logs). He was asked on Dec 28 and hasn't answered. Late clicks in dual stay off (v4.26.0 crash, cause not proven).

## Before that (Dec 28 2026, v4.28.0)

**State:** v4.28.0, not played yet. The player on v4.27.0: many Defeated Circles deaths, "the buffer clearly isn't doing
enough". The forecast now matches; the decisions were too easily satisfied. See RECENT_CHANGES.md, v4.28.0. The same rule
fits the ship's logs too, but the ship was left alone on purpose (he likes how it plays): ask first.

## Before that (Dec 27 2026, v4.27.0)

**State:** v4.27.0, not played yet. The player on v4.26.2: no more crashes, but "some of the clicks in Kyouki still do not
feel good whatsoever", read every log fully, keep fixes holistic. The logs showed clicks that were right and a forecast
that was wrong. See RECENT_CHANGES.md, v4.27.0. Reconstructed game code that explains most of the physics:
github.com/StarryDawn72/open-source-gd-project (checked by hand, 2.2091) and iArtie/GD-2.2081-Decompiled (rougher).

## Before that (Dec 26 2026, v4.26.2)

**State:** v4.26.2, not played yet. v4.26.1 crashed in `latePlay > simulateOnce > lateSink > copyState(nullptr)` (traced in
the shipped DLL): the layer was single, the replay went through a dual portal (`ghostDualPortal` sets `simSecond`), and
`lateSnaps2` is empty since v4.26.1. The drawing crash of v4.26.0 (below) is a different one and still not explained.

## Before that (Dec 26 2026, v4.26.1)

**State:** v4.26.1, not played yet. v4.26.0 crashed the player's game "sometimes", only in dual:
`CCSpriteBatchNode::visit > sortAllChildren > swap`, new index -1 (a child of a batch that isn't in its atlas), while
drawing. New in dual in v4.26.0: 17 copies of player 2 (`copyState` every tick), `lateMove` on both players (also
`GJBaseGameLayer::flipGravity`, which may flip the other player along), a held death, the glide. All off in duals now.
**The cause isn't proven.** Don't turn Late clicks on in duals again without finding it.

## Before that (Dec 26 2026, v4.26.0)

**State:** v4.26.0, not played yet. The player on v4.25: "feels really good overall", but late clicks visibly move the
icon (wave trail snaps), some clicks are "genuinely impossible" with the buffer, dual needs work, and respawns are
sometimes awkward. They don't know percentages: the log lists trouble spots now, and key 0 marks one.
See RECENT_CHANGES.md, v4.26.0.

## Before that (Dec 25 2026, v4.25.0)

**State:** v4.25.0, not played yet. The player on v4.24: "as long as i am clicking anywhere near the right time [...] it
should be the right one", "don't change the buffer too much", and not specific to Kyouki. See RECENT_CHANGES.md, v4.25.0.
Open: late clicks in dual, and cube clicks while the other half of a dual is a ship (max 4 ticks).

## Before that (Dec 25 2026, v4.24.0)

**State:** v4.24.0, not played yet. It answers four logs on v4.23 and "I don't understand how I literally can't
just buffer those" about cube clicks in Slaughterhouse and Shadow KOCMOC. See RECENT_CHANGES.md, v4.24.0. The player
said nothing about Late clicks or the new menu yet.

## Before that (Dec 25 2026, v4.23.0)

**State:** v4.23.0, not played yet. The player rejected v4.22's Late rescue (it clicked for them): never click for
the player again. Late clicks replaced it: only their own late click, counted up to 8 ticks earlier. Straight fly
is removed. They like how the ship plays with Ship assist on: don't change it. See RECENT_CHANGES.md, v4.23.0.
Where the sections below mention Late rescue or Straight fly, this one wins.

## Before that (Dec 25 2026, v4.22.0)

**State:** v4.22.0 is built by CI and passes the package check. **Nobody has played it yet.** Nothing in
this project can run Geometry Dash; every behavior claim comes from the player's logs.

**What the player asked for last (Dec 25):**
1. A way to fix late clicks, "maybe with a rescue", that they can turn on and off. Done as **Late rescue**
   (off by default, key 9). Unplayed.
2. Respawns in practice feel inconsistent, with huge frame drops when dying repeatedly at one checkpoint.
   Several real problems fixed (see RECENT_CHANGES.md, v4.22.0). **The cause isn't proven**: older logs have
   no real-time data. v4.22 logs `respawn:` and `slow frame:` lines with the mod's share, so the next
   log settles it.

**Earlier December feedback still in force:** fixes must be general, never tuned to one level; "assist more
than it doesn't, only the right direction"; "don't break anything"; never bring back the v5 pilot; deliver
the built `.geode` with every change; full logs are what to ask for (Tools > Logs folder > `full`).

**Open, in order of deaths (Dec 24 + 25 logs, 3,584 deaths):**
1. Late inputs: 1,970 (Late rescue targets these; unproven in play).
2. NO TIMING WORKED 427, OUT OF TIME 315 (cube 130, wave 66), NO INPUT 272.
3. FORECAST WRONG: about 300. In the Dec 24 logs most say "it said you'd be fine until tN": the forecast
   clicks later orbs by itself on their first tick and the player didn't, or something the ghost can't
   see killed them.
4. Portal, size and gravity changes a few ticks early in the forecast at high speed. Fixing portal timing
   was part of the rejected v5: ask the player first.
5. Moving / rotating hazards the ghost misses (Kyouki 91.66% object 678; Cosmic Cyclone 79.4%, crushed 4-6
   ticks after a press from a checkpoint). v4.22's checkpoint state may fix some of the second kind.
6. Late rescue and orb timing work in whole ticks; only held cube / ball presses can land between ticks.

**Ideas not tried:** rewinding a late click (keep the last ~10 ticks of player state, and if your press
would have made it N ticks ago, put you where that press would have you now). It needs writing the real
player's state, so it's riskier than Late rescue.

## 00. READ FIRST: what the player actually wants (Dec 18, 13:38, after playing v4.15)

The player's own words (lightly cut): *"what I'm looking for isn't that you are changing the
'Ship buffer' thing. I need you to change the entire ship mechanic to include that naturally.
It shouldn't be something I should be flipping on and off. [...] As long as I click, either on
time or early, the click should be the right click. No matter the mode. Obviously ship and wave
have holding, and robot too, but it should be the same situation. As long as the click is made,
it should be the right click. [...] I shouldn't even need the option to be changing 8F 12F or
lookahead or anything along those lines whatsoever. [...] Also this click should take me to the
right route. It should be the only right route based on the level, never taking the wrong
route."*

What that means as a spec:

1. **One behavior for every mode, no switches** (no stage / max-delay, no look-ahead setting, no
   per-mode toggles). At most an on/off switch and the log.
2. **Any click made on time or early becomes the correct click**: the input is applied at the
   timing that works. Press and release both (ship, wave, robot holds).
3. **The correct route**: where a level offers several ways, the click follows the one way
   through (the one the level intends), never a dead end.
4. **Late clicks are out of scope.** The player said "on time or early". The mod is delay-only:
   it can't apply a click before it was made.

Why v4.x can't do it, from `Cosmic_Cyclone_2026-12-18_13-32-02` (v4.15, 969 inputs, 133
deaths):

- **Deaths by mode:** wave 96, cube 32, ball 5.
- **73 deaths are NEXT INPUT LATE** (66 of them in wave). The click being judged was fine; the
  player's following click came too late.
- **The reason:** v4.x judges each click alone, by a forecast that assumes no further input ever.
  It never plans the clicks after the one it's judging, so it can't place a click where the
  *route* needs it. The player's following click lands wherever they put it.
- **12 NO TIMING WORKED and 18 TOO LATE.**
- **Size and mode portals in the forecast** (52% x20 deaths, also 36%, 39%, 54%, 75%, 84%): 16
  check lines show the forecast in a different size or mode than the player, at the same x, about
  10 units apart. Example: "you wave upside down / forecast wave mini upside down".
  - In every case the forecast took the portal **a few ticks before the player did**. At 4x speed
    that's about 4 ticks, or 10 units of x. This happens with both mini and normal size portals.
  - At 52% this made the spot "distrusted" (left alone), and the player died there 20 times.
- **Cube 8.0% (11 deaths):** the forecast said "fine (t140)" while the player died at t95. The
  forecast holds the press forever, so the cube re-jumps on landing. The player let go after
  ~17t and needed a second click. The forecast's hold assumption makes "safe" mean something the
  player didn't do.

**Tried and rejected: v5.0.0 "the pilot" (Dec 18). Do not bring it back.**

- **What it was.** Autoplay's route planner (`route.inc` / `pathfinder.inc`) ran in the
  background from the player's real state, about 2.5 s ahead. Each real input was held until
  the plan's next input of the same direction (up to 12f), or went in at once inside the
  plan's window. The v4.x judging was only a fallback.
- **What else v5 changed.** All settings were removed except Full log (12f and look-ahead 180
  fixed; Rescue and Wave rescue off). Portals were calibrated from where the player took them.
- **The player's verdict after playing it (Dec 20):** "actually horrific, remove all those
  changes and never do that again".
- **Now:** fully reverted. The code went back to v4.15.0 exactly (commit `bdc5f29`), and the spec
  above still stands. Any new approach must be something other than that pilot design.
- **Since then (on top of v4.15, no pilot):**
  - **v4.16.0:** short saves at distrusted spots, inside the stretch the forecast got right.
  - **v4.17.0:** a dash orb press is no longer held because the forecast never lets go of the
    dash. The v4.13 / v4.14 save-death checks finally run (they were cleared before being judged).
    A first-tick teleport no longer switches a spot off.
  - **v4.18.0:** a hold longer than the forecast's tap no longer counts as a wrong forecast.
    Held cube / ball presses aim for the middle of the working timings. Early presses before a
    spike the jump would hit are searched past it. A switched-off spot gets another try after
    3 deaths there.
  - **v4.19.0:** a mode or gravity change a tick off (8-12 units) no longer switches a spot off.
    Speed changes are logged.
  - **v4.20.0:** the forecast can no longer use an orb you already used (it re-clicked it while
    you were still inside it). Forecast checks stop at the forecast's own orb clicks. An orb click
    you already landed is left alone when your next click handles what follows, and any move stays
    small.
  - **v4.21.0:** held cube / ball presses can land between two ticks (Defeated Circles' first jump
    only works there). The forecast starts out touching the orbs you're touching, so an orb click is
    used at the moment you press, as in the game. Ground presses that run out of search time go on
    for up to 2 ticks.
  - **v4.22.0:** Late rescue, clean state per attempt / checkpoint, the log on its own thread,
    respawn timing in the log.
  - See RECENT_CHANGES.md.

## 0. What changed in v4.15.0 (Dec 18), and a correction

Built and package-checked; not yet played. Details in `RECENT_CHANGES.md` ("v4.15.0").

- **Correction:** the v4.14 version of this brief said Fly guard (`ship-release-help`) and Wide
  clicks (`wide-window`) did nothing. Wrong: both are implemented in `src/wide.inc`, which
  `main.cpp` includes outside `src/parts`. Both were off for the player. v4.15 removes both
  switches (the code stays, switched off).
- **Straight fly** (new, on): ship clicks in a tight corridor (holding and letting go both crash
  within 40 ticks) are judged with the player's next click planned at their rhythm, scored by
  clearance from hazards; held back at most min(4t, half the gap) and only for a clear gain.
- **Route preview** (new, off, test): the route planner runs between clicks and the full log
  compares each click with the timings it found working. Changes no inputs. This is the first
  step toward the "background planner" idea in sections 5 and 6.
- **Fixes:** an unmodeled teleport no longer marks a spot as untrusted; the wave rescue clock no
  longer carries over between levels (it blocked Wave rescue, which the player has on, and made
  every death read "-31720t after a WAVE RESCUE").
- **Removed:** Wide clicks, Fly guard, the four compatibility keybinds, Playback and Run check.

## 1. What this is

A Geode mod for Geometry Dash 2.2091 (Geode 6.0.0, Windows x64), mod id `basu.input-buffer`,
a personal-use fork with no license. It is a **delay-only input buffer**. When the player
clicks, it runs a forecast: a hidden "ghost" PlayerObject stepped with the game's own physics
and collisions. If the click as made would crash and a slightly later moment would not, the
click is held back that many physics ticks (240 per second). It never makes a click earlier.

Other parts:

- Late rescue (v4.22, off by default): makes a late click for you at the last moment that works.
- Spot memory / trust checks: stop assisting where the forecast proved wrong.
- A full-log diagnostic system: `logs/full/*.txt`. The player's logs are these files.
- A menu.
- Legacy extras: macro guide, autoplay / route planner / beam search / pathfinder, online
  macros with a Discord link.

## 2. The player and their setup (from the latest log headers)

| Setting | Value |
|---|---|
| Max delay | 12f (48 ticks); wave capped at 4f (16 ticks) |
| Look-ahead | 180 ticks (the maximum) |
| Game speed | 1.0x in the logs; they also practice at 0.7-0.85x |
| FPS cap | 720 |
| Click Between Frames | loaded |

Switches (Dec 25 log headers): Plan ahead **on**, Ship assist **on**, Full log **on**, Straight fly
**off**, Rescue **off** (from before v4.22; it's now the Late rescue switch).

They play with the alternate jump key, which shows as "(P2)" inputs in one-player levels.
Levels: Slaughterhouse (their main goal), Cosmic Cyclone, Tidal Wave, Fiberglass, Acu, EKO,
Zodiac, New Record, Verdant Landscape, Shardscapes.

They want help that "assists more than it doesn't, only in the right direction", fixes that
work everywhere rather than tuned to one level, and nothing broken. Each version is delivered
as a built `.geode` plus a source zip.

## 3. Their latest feedback (Dec 18), in their terms

1. v4.14 is "not that bad", but there are still many corrections to make.
2. **Too many settings.** Remove what's useless or doesn't work.
3. **Straight fly (ship) doesn't feel good.** They can't quite describe what they want. They
   think the look-ahead should decide whether a stretch is a straight-fly section.
4. **Look-ahead limits.** They don't understand why the look-ahead has any limits, and ask
   why it can't nearly play the level in its entirety.
5. **Slaughterhouse, the jump "around 14%"** (they're unsure of the exact %). The sequence:
   1. Come out of the dash orb and drop down.
   2. Get past a 3-spike.
   3. Right after it, jump onto an elevated 2-block.
   4. Jump between two elevated single-block platforms over a 3-spike gap.

   They say this "does not feel assisted or good at all". The log data is in section 5.
6. Holistically: orb timings, ships, waves and moving objects all need to work well.

Earlier complaints that v4.13-4.14 targeted:

- Clicks made "impossible" by the buffer: they could make them with assistance off.
- Mini-wave spam rhythm broken.
- Ship felt worse.
- Menu looked bad.

## 4. Settings inventory: what each one really does

Checked in the code on Dec 18.

| Setting (mod.json key) | In the code | Notes |
|---|---|---|
| `delay-ticks` (Max delay) | used | 0-48 ticks; the Timing page sets it |
| `lookahead-ticks` | used | 30-180 |
| `plan-ahead` | used | all the "smart" judging (movers, orb tries, wave rhythm, trust checks) |
| `ship-assist` | used | v4.14 key (was `ship-buffer`); ship inputs judged, max 4 ticks |
| `full-log` | used | writes `logs/full/*.txt` |
| `rescue-inputs` (Late rescue) | used (v4.22) | off by default; key 9 (`bind-rescue`) |
| `wave-rescue` | **removed in v4.22** | part of Late rescue now |
| `macro-guide`, `macro-guide-file` | used | nudges clicks toward a recorded macro's timings |
| `ship-release-help` ("Straight-fly guard") | **removed in v4.15** | it did work (correction: `wide::shipControl` in `src/wide.inc` pressed or let go for you at the last moment); the player had it off. Replaced by `straight-fly`. |
| `wide-window`, `wide-window-ms` ("Wide clicks") | **removed in v4.15** | it did work (`src/wide.inc`); the player had it off. |
| `straight-fly` | used (v4.15, on) | ship corridor help, see section 0 |
| `route-preview` | used (v4.15, off) | test, changes no inputs, see section 0 |
| `bind-stage`, `bind-console`, `bind-path`, `bind-forget` | **removed in v4.15** | compatibility keybinds, never used |
| Menu > Tools > Playback | **removed from the menu in v4.15** | autoplay of macros; needs a Discord link through `https://clickbeforeframes.j6m7hh99sg.workers.dev` (`online.inc`); unrelated to the buffer |

Inside the code (not in mod.json) there's a large profile of hidden switches in
`src/main.cpp` (`cbfprofile`, around lines 80-175). They're fixed on/off flags the player can't
change: `wave-v46`, `robot-smart`, `ufo-smart`, `predict-move-triggers`, `cbf-sync`, and others.

## 5. Findings from the Dec 17-18 logs

The log files, all v4.14.0:

| File | What it is |
|---|---|
| `Cosmic_Cyclone_2026-12-18_12-35-56` | full log, assisted: 107 attempts, 106 deaths, completed |
| `Cosmic_Cyclone_2026-12-18_12-40-28` | full log, **killswitch off (unassisted)**: 201 attempts, 200 deaths, completed |
| `Cosmic_Cyclone_2026-12-17_14-13-14` | full log, assisted (Rescue on), no summary |
| `Slaughterhouse_2026-12-18_12-46-08` | full log, assisted, practice: 79 attempts, 78 deaths |
| `Cosmic_Cyclone_2026-12-18_13-32-02` | v4.15 full log, practice: 136 attempts, 133 deaths (see section 00) |
| `Tidal_Wave_2026-12-17_01-54-55` | full log, assisted: 63 attempts |
| `*_console export` files | the in-game console for the same sessions (no new data) |

The Cosmic assisted vs. unassisted runs took 106 and 200 deaths to complete. They were played
back to back, so practice order may matter: treat this as a hint, not proof.

**After each kind of decision, how often the player died within 45 ticks** (v4.14 assisted
logs, judged inputs):

| Mode | Decision | Inputs | Died within 45t |
|---|---|---|---|
| cube | passed, forecast safe | 190 | 6% |
| cube | held back (crash save) | 38 | 3% |
| cube | orb-timing hold | 18 | 6% |
| cube | no save found (forecast says your click crashes, nothing helps) | 42 | 48% |
| wave | passed, forecast safe | 985 | 14% |
| wave | crash save | 206 | 18% |
| wave | no save | 164 | 60% |
| ship | passed | 282 | 12% |
| ship | no save | 24 | 96% |
| ball | passed | 68 | 1% |

**Forecast accuracy** (checks more than 8 units off): Slaughterhouse 10 of 504 (2%), Tidal 7 of
251, Cosmic 25 of 614. In the v4.13 logs it was 252 of 2905 (8.7%). The 33 extra player fields
copied into the ghost in v4.13 may have helped; not proven.

**Spot distrust** (v4.14 "clicks around here are left alone"): 10 times in one Cosmic session,
2 in Slaughterhouse, 3 in Tidal.

**Log bug:** the Tidal summary says "wave wall rescue: 0 turns made for you, 57 followed by a
death within 30t". With 0 rescues that count is impossible: the counter in `fullDeath`
(`logClock - buf.waveRescueClock <= st(30)`) misfires.

**Slaughterhouse 12.4%-13.0%** (x about 3470-3660, speed 0.5x, cube) is very likely the
"14%" jump. The ship portal follows at 13.2%. Full log lines 45-73:

- **Attempt 2:**
  - #19 press at 12.00%: a safe jump into the orb.
  - #21 press at 12.36%, mid-air while falling (vy -9.9). Verdict: "no save, dies in 87t,
    same crash at any timing (next obstacle)".
  - Died at 12.69%, crushed / out of bounds. Cause: NO TIMING WORKED.
- **Attempt 3:**
  - #26 press at 12.38%, mid-air while falling. Forecast: "fine until it lands (t91)".
  - Died 37 ticks later by obj 1734. Cause: **FORECAST WRONG**.
- **Attempt 4:**
  - #31 press at 12.39%, mid-air: safe.
  - #33 press on the ground at 12.78% (the 2-block?). Verdict: "as you did it: crash in 4t
    (obj 216)". **Held back 10 ticks (2.5 frames)**.
  - #35 press at 12.98%, mid-air. **ORB timing: held back 7 ticks**. Then: "the +7t save's
    forecast was off (390 units apart at t45)". The forecast went somewhere else entirely,
    probably at the ship portal.
  - Survived into the ship.
- **Reading:**
  - A press while falling after the dash orb looks like a buffered press for the landing.
    The forecast assumes a hold of the usual length, so if the player holds through the
    landing it may disagree with reality. That fits FORECAST WRONG in attempt 3.
  - The jumps off the platforms were moved by 10 and 7 ticks. At 0.5x that's small in
    distance but big in feel.

**Ship (Slaughterhouse 13%, 35-45%, 67-74%, 89-91%):** almost all ship inputs pass with
"safe (48t)", and deaths there are TOO LATE / NEXT INPUT LATE. The ship forecast assumes no
further input, so "crashes at tN without another input" is the normal state in straight fly.
There's no notion of "this is a straight-fly corridor, keep it level".

**Look-ahead mechanics** (for the player's question 4):

- **How a forecast works:** it steps the game's own physics and collisions tick by tick:
  - with **no further input from the player** after the click being judged;
  - ending at the look-ahead (180 ticks), or earlier at a landing (+6 settle ticks), the next
    orb, or a mode portal (+20 ticks in the new mode).
- **Cost per click:** each click tries up to 49 timings (12f), each its own forecast. That's
  about 300-1500 forecast ticks per click, at roughly 2-15 microseconds per tick (more with
  many moving objects).
- **Hard cap:** everything runs inside the click on the game thread, so there's a 4 ms limit
  per click (3.4 ms budget). The player plays at 480 fps (2 ms frames).
- **Why it can't "play the whole level":**
  - The forecast doesn't know the player's future clicks. "Will this click lead somewhere
    still playable" needs a planner that searches future inputs too.
  - That planner exists in the code but isn't connected to the buffer: `route.inc`,
    `beam.inc` and `pathfinder.inc` (v3.0 "tests" 27-82). It's used only by Autoplay to fill
    gaps in macros. `route.inc` plans up to 10 s ahead, a bit more every tick, with states
    saved every 0.2 s.
  - Using it for assistance is a real design option: plan ahead in the background between
    clicks, not inside them, and judge a click by whether it keeps a planned route alive.
    It's untested for that purpose.

## 6. Open problems, as I see them

1. ~~Dead switches~~: removed in v4.15 (and they weren't dead, see section 0).
2. **Straight fly** (v4.15 is a first version; check its "straight fly" log lines):
   - What's needed: recognize a straight-fly corridor from the forecast or level geometry
     (a tight corridor where only near-level flight survives), then help keep the ship level.
     For example, judge ship presses and releases against "still in the corridor after the
     next feather" instead of "survives 48 ticks with no further input".
   - The current ship judging can't tell a corridor apart from open flight.
3. **Buffered presses before a landing** (cube): check how GD 2.2 treats a press held
   through a landing, and whether the forecast's assumed hold matches.
4. **Large holds** (10 ticks for a ground jump, 7 for an orb) feel wrong even when they
   survive. Maybe prefer smaller holds, or cap holds on the ground at a few ticks unless the
   crash is certain.
5. **The forecast vs. the real player at portals / gravity / size changes:** the v4.13 logs
   had 98 of 202 off-checks there. Fewer in v4.14 logs, but not fixed at the root.
6. **Wave "no save" 60% / ship "no save" 96%:** where the player's click is wrong, the buffer
   can't help, because it never moves clicks earlier. That's by design.
7. **Background planning** instead of in-click forecasts, to lift the 4 ms cap (see 5). v4.15's
   Route preview measures whether the planner's working timings match the player's clicks.
8. ~~The log counter bug~~: fixed in v4.15.

## 7. How the code is laid out and built

- **Layout:**
  - `src/main.cpp` includes `src/parts/*.inc` in a fixed order (declaration order matters).
  - The parts in order: state, ghost_portals, settings, full_log, ghost_player, movers,
    move_triggers, trust_memory, ghost_sim, search, session, decision, online, macros,
    macro_guide, online_macros, brain, route, beam, pathfinder, autoplay, route_preview (v4.15),
    rescue_tick, menu, hooks_level, hooks_player, keybinds, hooks_base_layer.
  - `src/wide.inc` (Wide clicks and the old Straight-fly guard) is included by `main.cpp`
    between the parts, outside `src/parts`.
- **Key places:**
  - `decision.inc` `intercept()`: every click.
  - `ghost_sim.inc` `simulateOnce` / `simulate`: the forecast.
  - `search.inc` `decided()`, `recordLogCheck`: decisions and checks.
  - `trust_memory.inc`: spot distrust.
  - `rescue_tick.inc`: per-tick work: Late rescue (`lateRescueTick`), presses between ticks
    (`refineSubTick`), aiming, delivering held clicks. Rules: `src/late_rescue.hpp`.
  - `full_log.inc`: the log text.
  - `menu.inc`: the menu.
- **Build:** no local build. A GitHub Actions workflow (`.github/workflows/v4.yml`) builds on
  push and writes the `.geode` to the `ci-results` branch.
- **Verify:**
  - `python3 tests/verify_package.py <file.geode>`
  - `python3 tests/run.py`: portable text tests that reassemble the source.
  - Nothing here can run Geometry Dash; every behavior change is only verified by the
    player's logs.

## 8. Files in this package

See `START_HERE.md` in the zip.
