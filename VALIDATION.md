# What to check in play for v4.31.0

| Try | Expected | Log line |
|---|---|---|
| Wave, click late on purpose | The corner slides back a little (0.1 s); every line stays at the wave's angle | `LATE CLICK: counted ... wave` |
| Fast wave part, turning again right after a late click | The same, no flash | several `LATE CLICK: counted` |
| Wave, mini and at 4x speed | The same | |
| Dying in wave | At once, or 1 frame later | |
| Everything else | As v4.30.0 | |

# What to check in play for v4.30.0

| Try | Expected | Log line |
|---|---|---|
| Wave, click late on purpose | No bend in what's drawn, no flash; the line gets a bit steeper, then goes on | `LATE CLICK: counted ... wave` |
| Fast wave part, late several times | The second and third late click are fixed too | several `LATE CLICK: counted` in a row |
| Any mode, 4-5 frames late | Still counts | `counted your press 13-20t earlier` |
| Click just after hitting something | Still counts, up to 2 frames after | `as you made it you had just crashed` |
| Kyouki 19%, 89.6%, 90.9% (saws) | Seen the first time | no `FORECAST WRONG` there |
| Ship | Feels as before; at most 2 frames of wait where 1 didn't help | `SAVED ... +5..8t` |

# What to check in play for v4.29.0

| Try | Expected | Log line |
|---|---|---|
| Kyouki 18.6-19.8%, 89.6%, 90.9% (saws) | The forecast sees them, clicks get moved | summary: `obstacles: N forecasts stopped by ...` |
| Kyouki 72.5% (dash orb to skip) | A press a bit early waits until past the orb | `SAVED press` with +1..+16t |
| Kyouki 86-87% (ship, pink orbs) | No press held into an orb | `orb: it crashes you here` or nothing |
| Kyouki 72.7%, 74-76% (dual) | Fewer forecasts off there | no `check: ... forecast was off` |
| An orb you're meant to click | Still clicked, early and late | `ORB timing`, `LATE CLICK: ... with the orb` |
| Parts with blocks or spikes that switch on | No clicks held for something that isn't there | `ghost killed` while you live on |

# What to check in play for v4.28.0

| Try | Expected | Log line |
|---|---|---|
| Defeated Circles 53.9%, Sonic Wave Infinity 38.25%, 24.5% | Presses near the right time make it, also the first time | `wave: it lasted` |
| Fast wave tapping | Feels as before | no `wave: it lasted` where you tap |
| Ship, a late click counted | The nose doesn't jump | `LATE CLICK: counted ... ship` |
| Robot, clicks a little late | More of them counted | `LATE CLICK: counted your press ... robot` |
| Cube, ball, UFO, spider | A late click that can't be perfect still keeps you alive | `no moment made it all the way` |

# What to check in play for v4.27.0

| Try | Expected | Log line |
|---|---|---|
| Kyouki 66.4-66.9%, ball | The first flip is held to one that doesn't bounce, or your click still counts | fewer `NO TIMING WORKED` at x 27493 |
| Kyouki 19%, ship | Second attempt on, the saws are where the forecast has them | `(remembered)`, fewer `it said you'd be fine` |
| Slanted size portals, wave | Forecast matches | no `forecast y ... wave mini` against `you ... wave` |
| Any level | A sane clock (about 4.17 ms at 1x) | `player clock:` in the summary |
| Heavy levels | No slower clicks | `slow click`, `setup` |

# What to check in play for v4.26.2

Late clicks right before, in and after dual and solo portals: no crash.

# What to check in play for v4.26.1

Long duals in every mode, with deaths and late clicks: no crash. No `LATE CLICK` line in a dual.

# What to check in play for v4.26.0

| Try | Expected | Log line |
|---|---|---|
| Turn late in wave | Icon and trail ease over, no vertical piece in the trail | `LATE CLICK: counted` |
| Late click in every other mode, upside down and mini too | Icon ends exactly on the hitbox after 0.1 s | same |
| Late click in a dual | Both go on | `both of you` |
| A robot or UFO click nothing can save | Not later than you clicked | `counts from when you made it again` |
| Wavterminal 52.5%, ball + spider | First press leaves room for the second | `aim: ... lead into a dead end`, `no next click gets through` |
| Die in practice | Starts right at the checkpoint, song still lines up | `first frames: X ms, played as Y ms (N ticks)` |
| Press 0 in a level, then leave | Listed first | `MARK #`, `trouble spots` |

# What to check in play for v4.25.0

| Try | Expected | Log line |
|---|---|---|
| Click an orb a little late, any level | You go on as if clicked in time | `LATE CLICK: counted ... with the orb` |
| The same orb, next jump and gravity after such a fix | Normal, orb not usable twice | none |
| Click up to 12 ticks early into a spike above | Held until it works | `SAVED`, `search went on Nt` |
| Kyouki 9.3%, robot blue orb | Forecast matches | no `gravity differ` check there |
| Gravity portal / pad, click right after it | Forecast matches | no `the forecast used: t0 obj 10 / 11 / 67` |
| Late click the mod can't help | You die as always | `LATE CLICK: not looked at (why)` |

# What to check in play for v4.24.0

| Try | Expected | Log line |
|---|---|---|
| Slaughterhouse 19.6%, pressed 1-6 ticks early | Held onto the second pillar | `SAVED press +Nt ... 118->` |
| Slaughterhouse 20.4%, early / a little late | Held to land in the gap / counted earlier | `SAVED`, `aim:` / `LATE CLICK: counted` |
| Shadow KOCMOC 27-28%, wave sliding on blocks | Turns go through, no crash predicted | `safe` instead of `crash in 11t` |
| Shadow KOCMOC cube (69-86%) | No `best +1t -> 0t` with nothing after it | `search went on` |
| Any level with much decoration | Lower us/tick than before (was 7-12) | `slow click: ... lists: N objects, M that matter` |
| Waves in tight parts without D blocks | Same as v4.23 | none |

# What to check in play for v4.23.0

Nothing here has been run in Geometry Dash yet. `python3 tests/run.py` covers the rules on toy levels only.

| Try | Expected | Log line |
|---|---|---|
| Late clicks on, click on time | Nothing extra | no `LATE CLICK` lines |
| Late clicks on, no input at all | You die as always (4 ticks later) | none |
| Late clicks on, click a little late (cube, wave, ship, orb) | You go on as if you'd clicked earlier; a small jump at most | `LATE CLICK: counted your press Nt earlier` |
| Much too late | You die | `LATE CLICK: not fixable` or `came Nt after you crashed` |
| After a counted click: icon rotation, trail, gravity, next jump | All normal | none |
| Another mod's noclip on | Works as before | none |
| Ship with your usual settings | Same as v4.22 with Straight fly off | none |
| Press 7 | New menu, every switch and delay works, Tools and Back work | none |

---

# Validation for BASU 4.2.0

4.2.0 is 4.0.3 Legacy plus Plan ahead, the 10f / 12f presets and the macro
guide. With Plan ahead and Macro guide off it plays exactly like 4.0.3. The
portable tests exercise the timing policy and the guide's timing lookup; they
do not run Geometry Dash.

| Case | Expected result |
|---|---|
| Sonic Wave Infinity opening cube/orb click, with the same settings and checkpoint in 4.0.0 and 4.0.3 | Both builds use the same input and forecast rules. With orb retiming off, a press the orb aligner already sees activate a ring is not delayed by that aligner. |
| Same practice checkpoint, Up Arrow, Wide on and off | Native jump works in both cases. If the game reports the key as its alternate route, it still gets both edges. |
| Straight-fly guard has changed the simulated button state; press and release Up | The physical edge reaches the game with its original route and immediately ends the override. |
| A narrow headhitter with Wide on; same row with Wide off | With Wide on, a two-to-five-tick cube hop can qualify after clearing the specific obstacle. The regular buffer keeps its old landing rule. |
| Rapid opposing wave edges after a corrected input | Each edge reaches a separate physics step. An already longer gap stays unchanged. |
| Bounded wave corridor, then a free-mode wave section | A delayed path cannot cross the known native floor or ceiling to take a shortcut. In free mode, the mod does not invent a route or a wall. |
| Press 8 twice during a live attempt | Green light appears only while assistance is off. No overlay or sound is added. |
| Headhitter or orb chain, Plan ahead on, then off | On: `PLAN press` / `SAVED ... (plan ahead)` lines where a landing would leave no next click. Off: none of those lines. |
| Macro guide on with a GDR macro of the level, from the level start and from a checkpoint | `macro guide: <file>` at the start; `MACRO press +Nt bot +Mt` where your click came a little early. Nothing from a start position. |

Test the same inputs and start position with and without Click Between
Frames. The alternate-route fix applies to native jump events that reach
BASU. A missing event upstream, or a custom Jump/Player 2 binding, needs
to be checked in GD or the keybind mod.
