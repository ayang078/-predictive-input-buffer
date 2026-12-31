# v4.31.0

v4.30.0 made the wave worse. From your Dec 30 and 31 logs (4 logs, 459 deaths):

- **The wave trail is drawn a new way.** When a late click counts, the corner slides back along the line you already drew and the rest moves with it. Every line stays at the wave's normal angle the whole time, and the trail always ends at your icon.
- **Wave late clicks are back to how they were in v4.29.0:** 2 frames and 1 block at most. The bigger moves mostly died anyway.
- **Wave clicks wait 4 frames at most again** (it was 6).
- **A crash waits 1 frame for your click again** (it was 2, so every death came late).
- Kept from v4.30.0: longer late clicks outside the wave, and spinning saws in the right place.

# v4.30.0

From your Dec 29 and 30 logs (10 logs, 881 deaths):

- **The wave trail stays put.** A late click used to move a corner you had already drawn and swing the line after it, and a turn right after that put its corner next to your icon instead of at it. Now nothing that's drawn changes: the line goes on from your icon, a little steeper for a moment, until it's where you are.
- **Late clicks reach further back:** 5 frames (was 3), and 4 frames in wave and ship (was 2). They can move you up to 2 blocks (1.6 in wave).
- **A crash waits 2 frames for your click** (was 1).
- **Early clicks can wait longer** when nothing sooner works and you aren't tapping: 6 frames in wave (was 4), 2 in ship (was 1).
- **Late clicks in a row.** After one was counted, the ones right after it had nearly nothing to go back to. Now they do. Mostly for fast wave parts.
- **Spinning saws are in the right place.** The forecast swung some of them around a far away point, so it flew through the real ones (Kyouki 19%, 89.6%, 90.9%).

# v4.29.0

From your Dec 28 and 29 logs (15 logs, 1,711 deaths). Most of this was the forecast not seeing what's there:

- **Spikes, saws and blocks that switch on just before you reach them count now.** The forecast knew they'd switch on, but nothing it switched on could ever hit it, since v2.85.
- **What kills you is remembered.** If the forecast flies through something that really killed you there, it crashes there too from then on.
- **You can click past an orb now.** The forecast never let go of an orb it had touched, so every later click still "used" it. Those clicks couldn't be buffered (Kyouki 72.5%).
- **It learns which orbs are decoys.** An orb that only ever killed you, and that you lived past by skipping, isn't clicked for you any more.
- **Ship and wave: a late click or a held click doesn't pick up an orb you didn't click**, unless that orb has worked for you before. If you press inside an orb that kills you, the press waits until you're past it.
- **Dual: when one of you flips gravity, so does the other one.** The forecast flipped only one.
- **Teleports come out in the right place.**
- **An object that jumps once isn't sent flying** by the forecast.
- **Early clicks that do nothing yet** wait for the orb that's coming, further ahead than before (Kyouki 76%).

The feel of the ship and the wave rules from v4.28 are unchanged.

# v4.28.0

From your Dec 28 logs. The forecast was right nearly every time; what it did with it wasn't good enough:

- **Wave: turns that clip a corner get corrected.** A turn used to count as safe if you *could* turn again in time, even with 13 ticks to do it. Now a turn that lasts that short waits a few ticks for a timing that lasts much longer, or counts a little earlier. Not while you tap faster than that. The waiting part works in dual too.
- **Wave: it learns how long you hold each turn**, and doesn't trust one that lasts less than you hold there.
- **Ship: corrections are much harder to see.** The nose no longer jumps, it eases into the new line. The ship's corrections themselves are the same.
- **Robot: late clicks try more jump lengths**, not only your usual one.
- **Late clicks no longer give up** when no earlier moment is perfect but one lives much longer. Not in the ship.

# v4.27.0

From your Dec 27 logs (12 logs, 1,458 deaths). All of this is in the forecast itself, so it counts for every level:

- **Slopes, bounces and gravity flips are timed right.** The forecast's clock stood still, so it got the push off a slope wrong, and it could hit its head for free after a flip. This is Kyouki 66.9%: the ball bounced there, the forecast said it didn't.
- **Slanted portals aren't taken too early**, and switched off portals aren't taken at all. Wave clicks before a size portal were judged about 10 units off.
- **Moving saws and blocks count.** Ones that were still far away when you clicked could never hit the forecast.
- **It remembers where moving things were.** After you've passed a spot once, the forecast uses the real places.
- **Force blocks** push the forecast too.
- The gravity effect no longer shows up early, from a forecast.

# v4.26.2

- **Fixes the v4.26.1 crash at dual portals.** Replaying a late click across a dual portal used a copy of player 2 that v4.26.1 no longer makes. Clicks aren't replayed across a dual portal any more.

# v4.26.1

- **For the crash in dual.** v4.26.0 kept hidden copies of player 2 and could move both icons. Dual doesn't do either any more, so Late clicks is off there again, as in v4.25. Ball and spider clicks in dual are still aimed at the middle of the timings that work.
- In dual, a click waits 1 tick at most when the search needs more time (4 in v4.25).

# v4.26.0

From your Dec 26 logs on v4.25:

- **Late clicks don't snap you any more.** Your icon glides to where the click puts you, and the corner in the wave trail goes where the turn counts from. A late wave click can move you at most 1 block (it was 1.5).
- **Clicks aren't left late for nothing.** v4.25 held a click up to 4 ticks while it looked for a timing, and when it found none the click went in late. That click now counts from when you made it, and most clicks wait 1 tick at most.
- **Dual:** Late clicks works with two of you. For ball and spider, a timing that lands safely but leaves no next click is skipped when a slightly later one does lead on.
- **Spider:** a click is only held for a timing that makes it all the way, or one that lives clearly longer.
- **Respawn:** in practice, the time the game spends loading your checkpoint isn't played all at once on the first frame.
- **Trouble spots in the log.** The full log ends with a list of where things went wrong, with percentages. Press **0** when something feels off and that spot goes to the top.
- A spot is left alone after two deaths there, not one.

# v4.25.0

From your two Dec 25 Kyouki logs on v4.24. Nothing here is specific to Kyouki:

- **Late orb clicks are corrected now.** Late clicks skipped every click that landed in an orb. That was about half of your late clicks in those logs. Now the orb is played again with your click, a little earlier, and only a moment that uses the same orb counts.
- **Late clicks reaches 3 frames back** (12 ticks, was 8) for everything except wave and ship, which stay at 2.
- **Early clicks wait for the right moment.** When a click crashed within 20 ticks and the search ran out of time, it gave up. Now it checks how long you live without clicking and keeps looking for up to 4 ticks, in every mode except wave and ship.
- **A later click has to use the same orb.** Falling past the orb and living doesn't count as a save.
- **Portals and pads you've already used aren't used again by the forecast.** This is what was wrong at Kyouki 9%: a blue orb sits on a gravity portal, and the forecast flipped you back.
- **One wrong forecast no longer switches a spot off for the session.** It takes two.

Not covered yet: late clicks while there are two of you (dual).

# v4.24.0

From your four Dec 25 logs on v4.23 (Kyouki, Shadow KOCMOC, Slaughterhouse, Verdant Landscape) and the cube clicks you named:

- **Jumps that crash into the block they land on are buffered now.** At Slaughterhouse 19.6% (two-block pillar, over three spikes, onto the next one) your three presses were 1-3 ticks early and hit the side of the second pillar. The mod took that for the next obstacle's crash and tried no other timing. Same at Shadow KOCMOC 85%.
- **A search that runs out of time goes on where it stopped.** If the time ran out in the middle of a timing, the search gave up as if nothing had worked. That's what happened at KOCMOC 69.4% and 75.9%, and in one try at Slaughterhouse 20.4%. The next tick also no longer repeats work, so it gets further.
- **Presses found that way are moved to the middle of the timings that work**, like the others already were.
- **Late clicks works on long jumps.** A jump that crashed more than 30-55 ticks after your click was never looked at (Slaughterhouse 20.5%: pressed a few ticks late, onto the second spike 65 ticks later).
- **Waves sliding along blocks are forecast right.** The forecast ignored the D blocks that let a wave slide, so at KOCMOC 27-28% it saw a crash on turn after turn while you slid through. J, S, H and F blocks count now too.
- **Faster forecasts in levels full of decoration:** each list of nearby objects is sorted out once per click instead of on every step.

# v4.23.0

From your two Dec 25 logs on v4.22 (Verdant Landscape, Defeated Circles) and what you said about them:

- **Late rescue is gone. It never clicks for you any more.** It had clicked 297 times in those two runs. 128 times you never clicked at all, and 90 of those ended in a death within 60 ticks. But when your own click came within a tick of it, only 2 of 45 did. Your clicks were right, just late.
- **New: Late clicks** (same switch and key, **9**). When your own click crashes and waiting can't save it, the mod checks whether the same click up to 2 frames earlier would have made it. If so, you go on from there as if you'd clicked on time. You may see a small jump of your icon. No click from you means nothing happens, and a click that makes it by itself is never touched.
- **A crash waits up to 17 ms for your click.** 28 of your 169 late clicks came at the crash or within 4 ticks after it. If none comes, or it wouldn't have helped, you die as always.
- **Straight fly is removed.** It was off for you, so your ship plays as it did.
- **New menu:** about half the size, a cleaner look that texture packs don't change, and the max delay on the front page. Full log, Route preview and the pause icon moved to Tools.

# v4.22.0

From your Dec 25 logs, and what you said about respawns:

- **New: Late rescue** (off until you turn it on: key **9**, or the menu). The mod could only ever hold a click back, so a late one couldn't be helped. In your Dec 24 and 25 logs that was about 1,970 deaths, 1,389 of them in the wave and the ship. With this on, the mod looks at what happens if you do nothing. If that crashes, it finds the last moment a click still makes it, and clicks there only if you haven't by then. Your own click a few ticks later is skipped, so nothing happens twice. It works in every mode. It isn't an autoplayer: if your click never comes, it won't make a second one until you do something yourself.
- It replaces the old Rescue (cube, ball, robot and spider only) and Wave rescue, so there's one switch.
- **Dying no longer waits for the disk.** The log was saved on the game's own thread every time you died, right before the respawn. It has its own thread now.
- **A respawn starts clean.** After a death the forecast still believed the moving parts of the attempt you died in were running, and saw everything that jumped back to the checkpoint as moving at huge speed. A checkpoint now remembers what was moving when you placed it.
- **Less work in the middle of play in big levels:** placing a checkpoint no longer makes the mod go through every object in the level again (221,205 in Kyouki), and a trigger that moves a huge group no longer has all of it checked at once.
- **The log now shows respawns and stutters in real time:** how long each respawn took, how much of it was the game and how much this mod, and any frame over 25 ms.
- **Typing an 8 or 9 in a search box no longer switches anything.** Key 8 used to turn all assistance off even while you typed a level ID.

# v4.21.0

From your Dec 24 and 25 logs (Defeated Circles, Kyouki, Acheron, Zodiac, Fiberglass and more):

- **The first Defeated Circles jump can be saved now.** It only works if you press inside less than half of one game tick (about 2 ms). The mod could only release a held click at the start of a tick, so for that jump every timing it could pick crashed, and it never held any of your 45 clicks there. Held cube and ball jumps can now land between ticks, and the mod aims for the middle of the timings that work.
- **Orb clicks are forecast exactly when you click.** The game uses an orb the moment you press inside it. The forecast used it a step later, so it was up to 4 units off after every orb click. It now starts out touching the same orbs you are.
- **More search time for ground jumps.** When a cube or ball jump ran out of time to search, your click just went through. If the crash is 20 or more ticks away, it now keeps searching for up to 2 more ticks.

# v4.20.0

From your Dec 23 Shardscapes and Fiberglass logs (orb clicks that feel bad):

- **The forecast no longer clicks an orb you already used.** The game only lets you use an orb once, but the forecast could use it again. Right after you clicked an orb, every forecast made while you were still inside it could click that orb a second time. In your two Shardscapes runs, 40 of 57 failed forecast checks were this: you let go just after a green or blue orb, and within 4 ticks the forecast flipped gravity while you didn't. Each one switched that spot off, and 46 deaths came with your clicks left alone there. It also made the second click of a double orb look like a crash. Now an orb you used is used for the forecast too.
- **Orb clicks you've already landed are left alone.** When your press already used the orb but the forecast crashed somewhere later, the mod moved your click 3 to 12 ticks later. It did that at the same orbs on try after try: Shardscapes 68% on 5 of 11 tries, Fiberglass 56.6% on 5 of 5. Now, if a click of yours after it makes it, your orb click goes through as you made it. If it still needs moving, it moves at most 3 ticks past the first timing that works.
- **Forecast checks stop where the forecast guessed an orb click for you.** A check could run through an orb click the forecast made by itself and call the difference "the forecast is wrong here".
- **The full log shows each orb you use** (where it is and which kind), so double and triple orb parts can be read exactly next time.

# v4.19.0

From your Dec 23 Kyouki and Cosmic Cyclone logs:

- **Fewer spots switched off.** In your long Kyouki run, 20 of the 25 checks that switched a spot off were only 8-12 units off. In each, the forecast changed your mode or gravity a tick or two before or after the game did. That counted as "the forecast is wrong here", the spot was left alone, and 28 deaths came with nothing held back. Now only a check more than 12 units off switches a spot off. A held click you die right after still does.
- **Speedhack shows in the log.** The mod counts everything in game ticks, not real time, so a speedhack doesn't change what it decides. The log only wrote the speed you started at, though, and every log today says 1.00x. Now a change of speed gets its own line, and attempt lines show the speed when it isn't 1x.

# v4.18.0

From your Shadow KOCMOC, KOCMOC, Fiberglass and Kyouki logs (Dec 21):

- **Spots switched off for good now get another try.** When a forecast missed somewhere, that spot was left alone for the rest of the session. In Fiberglass, 4 misses switched off the UFO-to-wave part at 45-46%, and you died there about 55 more times with nothing held back. Your Kyouki session switched off 25 spots. Now, after 3 deaths at a spot with your clicks left alone, the mod tries again there. If the forecast misses again, it switches off again.
- **Holding longer than a tap no longer counts as a wrong forecast.** The forecast assumes you tap. If you keep holding, a cube jumps again when it lands, and a UFO press you hold into a wave portal makes the wave go up. Both used to be counted as the forecast being wrong, and switched the spot off. That's what happened at the Fiberglass UFO-to-wave portal and at the second mini double spikes in Shadow KOCMOC. It was also behind 11 of the 36 spots switched off in your Dec 20 Kyouki log, including 72%. Now a gap that only opens while you're holding past the tap isn't counted.
- **A held click aims for the middle of the timings that work.** It used to take the first one, right on the edge. On the mini double spikes at 0.5x, only about 3 units of timing work: x 764 and 768 died, 767 cleared. The forecast was a tick or two generous at both ends, so your press held to x 765 still landed on the second spike, while 766 cleared. Now, a tick after you click, the held press checks the timings just after it and moves to the middle of the ones that work, at most 4 ticks (1 frame) later. Your release moves with it. This is for cube and ball.
- **An early click before a spike you jump into isn't called too late anymore.** Shadow KOCMOC 1.2%: you pressed 17 ticks before the jump, with a spike right in front that the jump itself would hit. The mod saw every wait crash at the same moment and stopped looking ("NO TIMING WORKED"). Now it first checks whether not pressing gets past that spike, and if so it keeps looking for a press after it. That's how you cleared it on the next attempts.

# v4.17.0

From your Fiberglass, Kyouki and Cosmic Cyclone logs (Dec 21):

- **The dash orb.** When you pressed in the dash orb, the forecast kept dashing until it hit a spike 40 ticks later. In the game, you end a dash by letting go, and you did. So it held your press 15-18 ticks (4 frames), and held that late you died 5 ticks after the press went in. That happened 5 times in a row, until you turned the buffer off.
  - **Now:** when the forecast only crashes because it's still holding a dash, it tries letting go of the dash. If letting go at some point makes it, your press goes through exactly as you made it.
- **"Leave this spot alone after a held click killed me" never actually ran.** Since v4.13 the mod was supposed to stop holding clicks at a spot once you died right after one of its held clicks, inside the time its forecast said was safe. That check was wiped a few lines before it ran, so it never fired once in any of your logs. That's why the same bad hold could repeat attempt after attempt.
  - **Now it runs.** If you died with no click of yours in between, the spot is left alone after that one death. If you clicked again before dying, it takes two deaths near each other.
  - **Wave and ship:** only a death with no input of yours after the held one counts, since your own inputs steer those.
- **Fewer spots switched off by mistake.** A forecast check that was 49-174 units off on its very first tick (Fiberglass ship part, 3 times) used to switch the spot off for the session. One tick can't open a gap that big, so it was a teleport or a respawn, not a wrong forecast. Those no longer count.

# v4.16.0

From your Kyouki log (583 deaths, 151 of them at 72%):

- **Early clicks at "untrusted" spots get fixed again.** When the forecast goes wrong somewhere, that spot gets left alone for the rest of the session. In Kyouki that happened at 71 spots, about 15% of the level, including 72%. There, the forecast was right for the first 16-29 ticks after a jump and only wrong after that. But your early jumps, which hit the first spike 4 ticks later (and the forecast had that part right), went through untouched, and you died again and again. Your jumps that worked there came 3-14 ticks later than the ones that died.
  - **Now:** at such a spot, if your click would crash inside the stretch the forecast got right, it's still held back. The timing it's moved to is the middle of the timings that get through that stretch, not the edge of them, because past that stretch the forecast can't be trusted. Anything else there is still left alone.
  - **This covers** cube, ball, UFO, spider and swing presses. Wave, ship and robot are unchanged.
- **The death line tells the truth about these.** A click that was left alone used to say "TOO LATE: no later timing dodges it", even though no other timing was ever tried. Now it says "LEFT ALONE".

# v4.15.0

From your Dec 17-18 logs and what you said about v4.14:

- **Straight fly.** At Slaughterhouse 13.2-13.7% (the ship right after the part you described) you died 6 times in a row between spikes about 20 units above and below you, and every one of your ship clicks there was judged "safe" and passed. The old ship check only asked whether you could still steer out, which in a corridor is almost always yes. Now the forecast decides whether you're in a corridor (holding and letting go would both crash within 40 ticks). There, each ship click is played with your next click coming at your own feathering rhythm, and it's held back (at most half your gap and at most 4 ticks) only when that keeps the ship clearly further from the spikes, or when yours as made would crash. Switch: Straight fly (on). It works whether Ship assist is on or off.
- **Route preview (test, off by default).** This is the "why can't the look-ahead just play the level" idea. The route planner autoplay uses plans the level ahead of you in the background, about 0.6 ms a frame, and starts over from you after each click. It changes none of your clicks. With it on, the full log notes for each click which timings the planner found working there and where yours fell. Turn it on for a few runs (menu, Route preview) and send me the logs: that tells us whether it's good enough to judge clicks with. Turn it off if you see any stutter.
- **A teleport no longer takes a spot's saves away.** At Slaughterhouse 13% a held-back orb click's forecast matched you for 45 ticks, then you were teleported 390 units in one tick, which the forecast didn't know about, and the mod stopped helping there for the session. Now a sudden teleport just ends the check.
- **Wave wall rescue works again.** After it turned once in one level, the mod thought every later moment was "just after a rescue" and never turned again (your Tidal log: 0 turns, and every death "-31720t after a WAVE RESCUE"). Fixed. You had it on, so you may now see WAVE RESCUE turns.
- **Fewer settings.** Gone: Wide clicks, Straight-fly guard (both were off for you; Straight fly replaces the guard), the four compatibility keys, and the Playback and Run check buttons. I told you before that Wide clicks and the guard did nothing; that was wrong, they worked, you just had them off.
- **The 12.0-13.1% cube part:** the deaths there weren't caused by the buffer. One was a missing click, one a forecast miss after a passed mid-air press (most likely a moving object). The pass that made it got a 10-tick hold on the 2-block and a 7-tick orb hold. I didn't change the cube there; tell me if it feels different with the teleport fix.

# v4.14.0

From your seven v4.13 logs (New Record, Zodiac, Acu, EKO, Fiberglass, Tidal Wave, Cosmic Cyclone):

- **It stops holding back clicks where its forecast has been wrong.** Acu 62%: 13 deaths in a row, every one right after the buffer held your click back (often by 11-14 ticks); with assistance off you made it the first time. Now, if you die while a held-back click's forecast still said you'd be fine, or its search ran out of time, clicks around that spot are left alone for the rest of the session. The same happens wherever any click's forecast goes clearly wrong within half a second (more than 12 units off, or a different mode, size or gravity than you). In your logs that's about 3-5% of each level. It works in wave too, and Rescue doesn't auto-click there either.
- **No more waiting a tick when a search runs out of time.** A slow search used to hold your click a tick and keep going. That added a tick to 111 of your clicks, mostly for nothing, and the saves it did find died 27% of the time. Now your click goes through when you made it.
- **Wave turns that are already safe are never held back.** 275 safe wave turns in these logs were held back (most by 6 ticks) "to give your next turn more time". That broke your rhythm, worst on the first taps after a respawn. And while you're tapping fast, a turn that does need a save is held back at most half your last gap, so it can't run into your next tap.
- **Ship assistance is off again** (Ship assist in the menu turns it back on).
- **New menu look:** one dark panel, a master switch, real on/off sliders in two columns, a footer bar.
- **No stutter from the log:** the full log is now written to disk at your deaths, not in the middle of a click (one click took 98 ms, almost all of it outside the forecasts).

# v4.13.0

From another model's review of your v4.12 logs (Fiberglass, Verdant Landscape, Shardscapes, Cosmic Cyclone):

- **Rescue stops taking over your clicks.** In v4.12 it clicked for you and then ignored every press of yours for 30 ticks; in Fiberglass 45% (UFO) that killed you 8 times in a row, and in Verdant the same happened in cube, ball and UFO. Now it never clicks in UFO or swing (every press there is its own flap), only clicks when the crash is at most 16 ticks away, and only your press within 6 ticks of it counts as your late copy of it. That copy now holds it for as long as you hold (before, it let go under your finger, so holding into a landing never jumped again). A later press is your own click, judged as usual. A spot where you died right after an auto click gets no more auto clicks this session.
- **A search that runs out of time goes on 1 tick at most** (it was up to 4), and only while there's still room before the crash. In your logs every one that found a save found it on that first tick; the others only made your click late. When it finds nothing the log now says so ("search went on Nt and found no save"), and that death no longer shows as FORECAST WRONG after a save.
- **A save isn't blamed for a death after its forecast ended.** Shardscapes: "fine until t125", you died at t126, and the spot lost its saves. Now only a death at or before the forecast's end counts.
- **Forecasts start from more of your real state.** 33 more of the game's player values are copied into the forecast (it kept some from its previous run). This may help the drift after robot releases and mode / size / gravity portals; it isn't confirmed.
- **Full log:** when a forecast goes off, the check line says where you and the forecast were and in what mode, size and gravity, so the next logs show what's drifting. Forecasts that stopped early no longer say "fine whole look-ahead". In dual, the "ghost killed" lines compare the ghost that died with its own player.
- **Faster robot clicks:** at most 4 other hold lengths are tried (the ones nearest how you hold).

# v4.12.0

From your Fiberglass, Shadow KOCMOC, Tidal Wave and Cosmic Cyclone logs:

- **Rescue now works with the key you play with.** Your clicks come in on the alternate (player 2 side) jump key, and Rescue (clicking for you at the last moment when you're late) only armed on the player 1 key, so it never ran for you. In a one-player level both keys are now yours. It's for cube, ball, UFO, robot, spider and swing (not wave or ship), only after your first press of the attempt, and your own late press right after it is skipped so you don't jump twice. It also stays out of a spot where a forecast was already wrong this session, and when the crash is 0-1 ticks away. Each one is an "AUTO click" line in the log. Turn off Rescue inputs if you don't want it. The same fix applies to Wave wall rescue (still off by default).
- **Wave saves give your next turn more time.** In these logs, a wave save that needed your next turn within 9-14 ticks of the held turn died before your next input 21 times out of 38, against 4 of 39 with 15-24 ticks. The v4.10 fix for this never ran: its switch is never on for the wave. Now, of the timings up to 8 ticks later that also work, the one that needs your next turn latest is used (at least 4 ticks later, and its window not much narrower). Logged as "wave plan: ...".
- **No more spam saves that bet on your rhythm.** The spam rule held turns 12-15 ticks so that your next turn, at exactly your rhythm, would save you. At Tidal Wave 36.4% that died 4 times in a row (5 of 7 such saves in that log). Now a spam save also has to last 4 ticks past where your rhythm puts your next turn. If none does, the normal wave search decides. The rhythm also starts over each attempt (it was measured across restarts).
- **Ship assistance (new setting, on).** Ship inputs were never touched (165 of them in Fiberglass, with 15 deaths). They're now buffered with at most 4 ticks (1 frame at 60 fps) of delay, and only when your input crashes even if you steer again in time while a slightly later one is safe. Off in the mod's settings ("Fine ticks & keys" in the menu) gives the 4.0.3 behavior back.
- **Jumps into a mode portal can be saved.** A forecast never steers the new mode, so every timing that took the portal crashed somewhere after it and none counted (Fiberglass 22%: "best +6t -> 99t", no save). Living 20 ticks in the new mode now counts, like a landing.
- **Searches that run out of time go on next tick** instead of giving up (11 OUT OF TIME deaths in Fiberglass, 10 in Shadow KOCMOC). The timings tried so far all crashed, so waiting a tick costs nothing, and the continued search keeps the 4 ms limit.
- **Full log:** wave inputs judged by the spam rule no longer show as "not judged" (those deaths were called UNASSISTED).

# v4.11.0

From your Shadow defeated circ log (the jump at 61.99%) and the Tidal Wave / Shardscapes logs:

- **A landing right in front of a wall no longer counts as safe.** A cube / robot / ball / UFO forecast used to call a jump safe 2 ticks after it landed. At 61.99% the held-back jumps landed about 6 units before the block that kills you there, so the forecast said "fine until it lands" and you died 2 ticks later, 12 times in a row. Now a landing only counts if the next 6 ticks after it are survived too. If they aren't, it tries once more with a jump again right at the landing (what holding into a landing does), so back-to-back jumps and one-tick platforms still count. The same "died 1-4 ticks after the forecast's safe end" showed up on robot in Shardscapes and on cube in Tidal Wave.
- **A save that fails is not repeated at that spot.** After a save, the trust check compares its forecast with what happens, and a spot where it was wrong gets no more saves. But clicks that took over 2.4 ms skipped that check, and every click at 61.99% did (129 moving objects), so the same bad save kept coming. Now a save without that check is still watched: dying before its forecast's safe end (plus the 6 ticks), with no new press since, takes the spot off saves for the session.
- **Full log:** an input whose path there wasn't time to record still says until when its forecast vouched for you, so a death after that isn't called FORECAST WRONG. The forecast check count only counts inputs that were really compared.

# v4.10.0

Reviewed against your v4.9.1 Cosmic Cyclone full logs, with a second opinion from another model.

- **Wave: room for your next turn.** When a wave turn is held back, the first timing that works can leave the turn after it only a tick or two, and most wave deaths in your logs were that next turn coming a little late. Now the timings up to 3 ticks after it are compared by how wide the window for your next turn is (turns tried every 3 ticks before the wall; each has to survive 16 ticks), and a clearly wider one is used. Ties go to the one passing walls wider. It only runs when the click has time to spare. Log: "wave plan: +2t leaves your next turn a 3t window ... -> +4t".
- **Wave wall rescue (new switch, off by default).** Turns for you only at the very last moment: doing nothing hits something within 2 ticks, turning right now lives at least 16 ticks (or reaches a portal), and turning one tick later wouldn't make it any more. Your own matching turn right after it is skipped. Every one is a "WAVE RESCUE: turned for you" line in the full log with the object it dodged, and the summary counts them and any death within 30 ticks after one, so you can check it never fires in open space.
- **Truer death causes in the full log.** About 28 of the ~40 "FORECAST WRONG" deaths in those two logs weren't forecast errors:
  - cube / ball: the cause was counted from an unjudged release, so a death 75-119 ticks later looked like a wrong forecast. The cause is now judged from the last input that changed anything, and a death past the forecast's look-ahead with no input since is NEXT INPUT LATE;
  - wave saves: their forecast assumes your next turn ("its own forecast crashed too"). Each input now says where its forecast crashes without another input; dying there or later is NEXT INPUT LATE, dying before it is a real FORECAST WRONG;
  - a wave / ship / robot release now always ends the last press's forecast check (one that just followed its held press was being compared with a held-button forecast: "38 units off").
- **Forecast error histogram** in the summary (up to 2, 2-4, 4-8, over 8 units, wave / ship apart), so the trust check's 8-unit limit can be tightened from your data instead of guessed.
- **First-tick grace narrowed**: an object that hits the forecast on its very first tick is left out for 3 ticks (was 6), and only when the path then clearly goes on past that; "1t -> 2t" / "0t -> 6t" no longer count. Rejected ones are logged.
- **Safety**: everything a forecast moves in the level (movers, triggered objects, used orbs and pads) is put back on every way out of it.
- **Cleanup**: the unused web/ folder and old build workflows are gone, and the code is split into focused files (no behavior change).

# v4.9.1

- **No mod icon on your screens**: the button on the main menu and on the level page is gone, and the pause menu icon is off unless you turn it on (Tools > Pause icon). The menu key (7 by default) opens and closes the menu on any screen.
- **New menu look**: a dark panel with a colored header and frame, the version and a big ON / OFF pill for assistance at the top, switches as rows with a colored side bar and an ON / OFF pill, blue page buttons, and timing presets as chips (the active one green).

# v4.9.0

The full log, rebuilt around what's needed to improve the buffer: telling apart *why* each death happened.

- **Every death gets a cause:**
  - TOO LATE: your click came when the crash was 12 ticks or less away; no later timing dodges it.
  - NO TIMING WORKED: as you did it crashes, and so does every timing the buffer could wait for.
  - OUT OF TIME: the search ran out of time before finding a timing.
  - NEXT INPUT LATE: your click was fine, but it only got you to a landing / your next orb / a wave turn deadline, and your next input came too late.
  - FORECAST WRONG: the buffer said you'd be fine and you weren't (with how far off its forecast was, and when).
  - UNASSISTED / NO INPUT.
- **Every judged input's forecast is checked against what really happens** until your next input. A forecast more than 8 units off gets its own "check:" line, so prediction errors (moving objects, triggers) show up even when you survive.
- **Each input says how long its forecast vouches for you**: the whole look-ahead, until it lands, until your next orb, or until a portal.
- **More context**: speed (0.5x-4x) and mini on every input and death, whether the search ran out of time or the look-ahead was cut, and the game speed (speedhack), fps cap and practice / normal at the top.
- **The summary** counts deaths by cause, with where each cause happens (by %), and how many forecasts were off.

# v4.8.0

From your full logs (New Record, Cosmic Cyclone x4, Aerial Gleam x2, Tidal Wave, Sonic Wave, Slaughterhouse):

- **Moving-heavy levels: forecasts are faster.** A forecast step cost 20-70 microseconds in New Record's moving parts (2-3 in Sonic Wave), so a click ran out of time after 2-6 forecasts: 157 clicks hit the 4 ms limit there, and 75 searches were cut off after one timing ("best +1t -> 0t"). Now:
  - each move trigger's progress is worked out once per step, not once per object it moves (a big moving structure is hundreds of objects sharing a few moves);
  - the moving objects are worked out once per real tick and shared by that click's forecasts, not again for every forecast;
  - the collision check only does its extra work for objects that can matter (not decoration), and moving objects are noted every 4th step instead of every step.
- **When steps are still slow, the look-ahead is shortened** (to no less than 60 ticks) so a search fits in the click's time. Before, the forecast of your click as-is used the whole 4 ms and nothing else was tried.
- **Wave: more time for your next turn.** Most wave deaths in these logs came after a turn the buffer judged fine as long as your next turn came in time, and that next turn came a little too late. The buffer can't move a click earlier. Now, if waiting 1-6 ticks with a turn pushes the deadline for the next one at least 4 ticks later (or removes the need for it), the turn waits. Log: "SAVED release +3t ... wave: your next turn was needed by t18, now by t27".
- **Menu anywhere:** the menu key (7) opens the mod menu on any screen, not just in a level or on the main menu. The level page has the menu button too.
- **Full log:** an input that was only safe if your next one came in time says so ("safe if your next input comes within 18t"), and a death after it says whether that next input came. "Slow click" lines show where the time went (moving objects, hit checks, physics, setup) and when the look-ahead was cut. The level's object count and length are written at the first attempt (they read 0 before).

# v4.7.0

- **Full log, always on** (setting "Full log", on by default): every level you open gets its own file in the mod's `logs/full` folder, written as you play. It has the settings on top, then every input (where you were in %, x / y, mode, on the ground or not, what was done with it, what it would have done as you did it and what crashed it, how long the decision took and how many forecasts and moving objects it used), every SAVED / no save line, every attempt, every death (where, what killed you, what your last input was and what was done with it), and a summary when you leave (inputs, saves, slow clicks, deaths by %). One file per level visit, the newest 40 kept, up to 16 MB each. The console export (F8 / leaving a level) still only keeps its last 400 lines; this keeps everything.
- **Tools > Logs folder** opens the logs folder (full logs are in `full`).

# v4.6.0

From your Cosmic Cyclone log:

- **Moving blocks are seen where they move to.** GD looks up which objects to check against by the area each one was filed under, and the forecast moved objects without refiling them. A spike on a big block that moved a long way was never checked where the forecast put it, so the ghost went straight through it. Moved objects near the ghost that GD didn't hand over are now checked too.
- **Forecasts in moving-heavy parts are much cheaper.** Every forecast step moved every moving object fully (sprites and all). In Cosmic Cyclone that made a step take up to 37 microseconds instead of the usual 2-4, so a click ran out of time after 2-6 forecasts and couldn't search at all ("dies in 24t, best +1t -> 0t", "slow click: 4.2 ms, 4 forecasts"). Now each step only moves the objects near the ghost, and only what the collision check reads.
- **A first-tick forecast error no longer blocks the click.** When the forecast says you crash on its very first tick (the ghost has barely moved) while you're fine, the forecast is wrong about that object right then (usually a moving one), and no timing could dodge a crash that early anyway. That object is now left out for the forecast's first 6 ticks and pressing now is judged again, so the rest of the jump still gets checked and saved. Before, the click went through with no help.
- **Safe but tight clicks get centered** (headhitters, tight gaps): when pressing now makes it but passes a hazard within 3 units, the input waits 1-3 ticks if that passes clearly wider (by 1.5 units or more). A real click is always a hair off the forecast, and the edge of the window is where that hurts. Log: "SAVED press +2t ... safe but tight: passes hazards by 0.6 -> 3.4 units".
- "slow click" lines also show how many moving objects the forecast followed and how many it had to add to the collision check.

# v4.5.0

From your Shardscapes log (the jumps into the green and red orbs around 70%):

- **A jump into an orb is judged with the orb** (Plan ahead): in 4.4 a jump's forecast stopped as soon as it reached your next orb alive, so the buffer never checked whether that orb could still be clicked after the jump. Now the forecast goes on through the orb without clicking it (to see how long you're inside it), then clicks it a quarter, half and three quarters of the way in. The jump only counts as safe if one of those makes it. If none does, the jump gets searched like any other crash ("next orb: no click inside it made it" in the log).
- **A safe jump into an orb can wait a tick or two** so the orb is easier: if one or two ticks later makes more of those three orb click times work, the jump waits ("SAVED press +2t ... next orb: 1/3 -> 3/3 click times make it").
- **Robot jumps into orbs:** the forecast held a robot jump for your usual hold even through your next orb, so it couldn't click that orb until the hold ended (often too late, and the jump looked like a crash). Now it lets go at the orb and clicks it, like you do.
- Orb clicks (the orb timing) get the same check for the orb after them, so an orb chain (green into red) is judged together.

# v4.4.0

From your 4.3.0 logs and the Tidal Wave screenshot:

- **Moving objects** (Plan ahead): the forecast used to see the level frozen except for the move and rotate triggers it could follow, so it timed clicks for where things used to be (like the moving triangle in Tidal Wave). Every 6 ticks a short look ahead now notes what's moving and how fast, whatever moves it. Spikes, blocks, orbs and pads that are moving at your click are put where they'll be during the forecast (straight, curving, speeding up or slowing down). Moves the forecast already follows exactly are left to that.
- **Tight gaps** (Plan ahead): the first timing that makes it only just makes it (one tick sooner crashes). A save now takes the timing one or two ticks later if it passes the spikes clearly wider. At orbs (like the Shardscapes red orb into the gap between a spike and a block), it takes the timing that passes widest instead of the middle one.
- **Fewer wrong assists in a row:** the forecast-vs-reality check now also covers orb clicks (until the next orb). It no longer gives up when you hold a cube jump. Your 62% spot (the same +8 to +14 tick save, then a death, every attempt) would be stopped after the first one.
- **Reading ahead stops at your next orb** (Plan ahead): a click's forecast used to go on through the next orb with the orb clicked on its first tick. When that guessed orb click failed (the Shardscapes robot part: "dies in 100t+" over and over), the click you just made got the blame, the search burned its time, or a strange save was picked to make the guessed orb click work. Now a forecast that reaches a new orb alive (and lives 3 ticks in it) counts as made: that orb is your next click, and it gets its own check when you click it.
- Later-orb timing variants now only run while there's time to spare: in orb-heavy parts they used all the time and the search only got to try one timing ("budget hit at +1").
- A click that uses up most of its time logs what it cost ("slow click: ..."), so slow spots show up in your logs.

# v4.3.0

From your 4.2.0 logs (Shadow defeated circ, Slaughterhouse, Shardscapes, Nullscapes):

- **Saves were being thrown away.** Every click has a hard 4 ms limit. 4.2.0's extra checks after a save pushed many clicks past it, and a click over the limit had its save discarded ("time limit: press passed through"). That's why the Slaughterhouse column jumps and the Nullscapes robot jumps felt unassisted. Now a save that was finished in time is always kept. Every internal time limit stays under 4 ms, so searches end cleanly instead of being cut off mid-forecast ("dies in 0t", "quick pass only"). The 4.2.0 dead-end check is gone; it never found anything in your logs and only cost time.
- **Robot:** a forecast whose robot is already dead before two hold lengths would differ isn't run again for every hold (up to 7 runs saved per click). Presses right after a robot release (double clicks) use your double-click hold lengths. A save never counts on a hold shorter than you actually use.
- **Wave spam** (Plan ahead): in a fast zigzag every input used to "die" at your next one, so nothing was saved and every input cost a full search. With a steady rhythm (3 gaps of 6 to 24 ticks, all close to each other), the forecast turns where your next input comes. An input that crashes before then is held back the least it takes, and the rest pass at once.
- **No more repeating the same wrong assist** (Plan ahead): after each save, the forecast is compared with what really happens until your next input. If they part, or you die where it said you'd live, that spot gets no more saves for the rest of the session. This covers things the forecast can't predict, like some moving planets and changing orbs.
- **Rescue catches late clicks** (Rescue inputs on): it clicks for you at the last moment a click still makes it, if you haven't clicked yet. That covers jumps over spikes, late orbs and late flaps. It used to look only 2 to 6 ticks ahead, so a spike jump was never caught. Your own late press right after is ignored.
- **The log copies itself** when you leave a level (clipboard + console-export.txt), and every export is also kept in the mod's `logs` folder with the level and time in its name (the last 30).
- 4.2.0's Plan ahead parts that stay: robust saves (when there's time), orb timing, next-click checks at portals and orbs. Macro guide and the 10f / 12f presets are unchanged.

# v4.2.0

Built on 4.0.3 Legacy. Everything new is general (no level-specific rules), and wave and ship play exactly as in 4.0.3.

- **Plan ahead** (on by default, a switch on the menu's first page; off = exactly 4.0.3):
  - A cube or ball jump that lands only counts if what comes next can still be made: from the landing the forecast goes on without clicking, and if it crashes soon, one more tap is tried at a few times before that crash. A click that lands into a dead end (a headhitter or orb chain where no next click gets through) is moved to a timing that leaves you a next click; if there's none, it goes through untouched. A save is checked the same way.
  - Saves must also work with you half a tick ahead or behind (robust saves), so an assisted click isn't left on the razor edge of its window.
  - Orbs: later orbs in the forecast are also tried 3 and 6 ticks in (you won't hit every one on its first tick), and a press already inside an orb that would die is moved to the middle of that orb's safe ticks. After a mode portal, or when nothing is fully safe at an orb, a timing your next click can finish counts.
- **10f and 12f** timing presets (Maximum input delay up to 48 ticks). Wave stays capped at 4f.
- **Macro guide** (off by default; experimental): pick a GDR macro of the level in the settings (or put `<level id>.gdr` in the Macros folder). When the bot's next click is up to the max delay after yours, your click is moved onto the bot's tick (or one next to it) if the forecast says it makes it. Clicks that are late against the bot, and bot timings the forecast doesn't trust, are left to the buffer. Timing comes from the level time; where the macro has the bot's positions and you aren't where the bot was, it isn't used. Not used from a start position.
- The log export shows Plan ahead and which guide macro is loaded. New log lines: `PLAN press +Nt` (a dead end avoided), `SAVED ... (plan ahead)`, `MACRO press +Nt bot +Mt`.

# v4.0.3 Legacy recovery

- Restores all 4.0.0 Legacy gameplay source and settings.
- Removes the 4.0.1 and 4.0.2 prediction and input changes.
- Keep the same settings when comparing with 4.0.0.

# v4.0.0 Legacy

- Based on the 3.7.8 predictor. Retains the original motion handling and 4 ms input forecast instead of using the later 4.x engine.
- Alternate jump input no longer gets stuck behind Wide in single-player; physical ship edges take over from the guard.
- Short, collision-checked Wide hops can count on headhitters. Rapid wave presses and releases already in the queue are applied on separate physics steps.
- Candidates that cross a known wave corridor boundary no longer count as safe by steering back from empty space.
- Compact menu, original timing presets, and the small green Off light.

# v3.7.8

- Wave engine back exactly as in v3.7.6 (the v3.7.7 wave changes are undone): the wave forecast dies on the corridor's floor and ceiling again, "no object" deaths count again, and there's no wave late-crash rule. The v3.7.7 Straight-fly changes (ship only) stay.
- Wave no longer takes a wrong path into empty space: Rescue never lets go of your wave hold for you. Its release needed a path that coasts the whole look-ahead with no input, which in tight wave parts is a path off the route. In your Shadow Solar Flare console it fired about 40 times at the same headhitters ("holding dies in 1t, letting go lives 50t"); every long held-back press in that console (7-15 ticks, "-> 50") came right after one of those releases, and the attempt ended soon after. Your own wave presses and releases are buffered exactly as before.

# v3.7.7

- Straight-fly guard only helps in tight spots now and stays out of the rest of your ship play:
  - it only steps in when the ship is walled in (switching would run into the other side soon too); with room to correct, your input is never touched;
  - only at the true last moment: your input crashes within 24 ticks and one tick later would be too late (it used to act up to 2 ticks early, and sometimes long before the crash);
  - it hands back once there are 30 ticks of room, so it can't hand back and grab again on the next tick (the pairs of "held for you" two ticks apart).
  A player flying a tight corridor cleanly is no longer touched at all (v3.7.6 grabbed the ship 38 times in that test).
- The console export shows whether Wide, the Straight-fly guard, Rescue and the killswitch are on.

# v3.7.6

- Killswitch: no sign on screen any more (it only notes the change in the log).
- Straight-fly guard, rebuilt for both ceilings and floors. Your input steers: holding hugs the ceiling, letting go hugs the floor. It steps in only at the last moment before your current input would crash, when switching still turns the ship around in time (and gets past the crash point without hitting the same side, e.g. a ceiling stepping down), and hands your input back as soon as there's room. In open air it never touches your flying. It only presses for you after you've pressed this attempt, and stays out near portals, in dual and 2-player. (The old guard only let go, and only when staying released for 48 ticks survived, which a straight-fly corridor never allows, so it almost never acted there.)
- Elevated columns and pits: Wide checks go on through a fall until the cube lands or crashes (up to 90 more ticks). A jump that falls short between elevated columns used to look survived because the crash came after the forecast ended, so early clicks went through unchanged and Rescue never noticed. A landing now counts once it's 6 ticks past the point where you'd have walked off the edge.
- Mode portals: a Wide check that reaches a mode portal alive, past the danger point, counts as a success (what happens after depends on your inputs in the new mode). Before, any portal ahead made Wide give up on the click.

# v3.7.5

- Killswitch key (default 8): turns the whole mod off or back on (buffer, Wide, Rescue, Straight-fly guard). Off means every click goes straight to the game. Shows Assist OFF / Assist ON and stays that way until you press it again.
- Spam and headhitters:
  - Rescue only treats a press as your late copy of its auto jump while that jump is still in the air. A press after you've landed is your next jump (it used to be swallowed when it came within Maximum input delay).
  - A press Rescue matched that you keep holding through the landing jumps again, like a held key in normal GD, when that jump is verified safe.
  - A click waiting behind one that was held back gets its lateness limit from its turn, not from your press, so it waits for the landing instead of firing mid-air where a tap does nothing.
  - While you click faster than about 5 times a second, early clicks get the earliest verified timing (as in v3.6.8). The middle-of-window timing from v3.7.4 stays for slower, isolated jumps like column gaps.

# v3.7.4

- Narrow jumps (column-to-column gaps, jumping between two spikes): an early click now goes to the middle of the verified timings (up to 2 ticks later) instead of the first one. The first verified timing is the jump that only just reaches the next column or only just clears the spike, so one tick of forecast error, or a moving block slightly off, killed you there. A click that's already safe still goes through untouched.
- Rescue on column gaps: when walking on means walking off an edge into a pit, Rescue now catches it (the fall used to take longer than Maximum input delay, so it only noticed after the last chance). Not when an orb is on the way down.
- Rescue timing: jumps one tick before the last chance instead of on the first tick that only just works, so your own click still counts until then.

# v3.7.3

- Cube with Wide: restores the v3.6.x landing rule that made Slaughterhouse cube clicks easy. Inside Wide's cube check, a jump counts once it lands past the danger point (after 6 airborne ticks), even on a one-tick platform. v3.7.0-v3.7.2 also demanded 4 ground ticks, so every tight jump looked like a crash at the NEXT obstacle and Wide gave no help.
- Straight-fly guard: when it lets go for you and you're still holding, your hold comes back as soon as pressing again isn't a crash within 12 ticks (before, the ship stayed released until you lifted the key). When it lets go is unchanged from v3.6.8.

# v3.7.2

- No labels in the bottom corners during a level (the "CBF | Buffer" text and the "AUTO INPUTS ON" tag), like v3.6.x.
- The menu's stage buttons (Off, 0.5f ... 8f) work again: picking one sets Maximum input delay, so the choice sticks and the Geode setting shows it.
- Options that v3.6.8 keeps fixed no longer pretend to switch; the menu says they stay as they are.
- Menu (7) and export (F8) keys also work while a text box is focused. GD 2.209's own key settings replace the Custom Keybinds mod.

# v3.7.1

- Fixes the startup crash in v3.7.0 (reading the Wide and Straight-fly settings looped until the game ran out of stack).

# v3.7.0 (Geode v6 / GD 2.2091)

The v3.6.8 mod rebuilt as source for Geode v6.0.0 and Geometry Dash 2.2091.

- Engine: the v3.2.0 prediction engine with the v3.6.x stable profile (4 ms per click, 1 ms background checks, orb try-both, full ghost state, one Maximum input delay for every mode) and v3.6.8's move-trigger prediction.
- 2.2091: predictions start from the new player state (rings used during the current press, force-trigger IDs, slope snapping, platform momentum).
- Wide: early-click matching for cube, ball, UFO, spider and swing, with the v3.6.6 fixes (no spacing carry-over, verified one-tick tap, never more than Maximum input delay late) and v3.6.5's re-check after a timeout and 48-tick UFO/swing checks.
- Rescue: grounded-cube jump rescue in Wide; wave auto-release and missed-click help elsewhere, after your first press each attempt.
- Straight-fly guard: lets go only for a crash within 12 ticks when letting go survives 48.
- Time limits: every forecast stops at its deadline; when time runs out your input goes through untouched.
- Respawn: a click held through a respawn counts, as in normal GD.
- Self-update is off (it would install the original author's build for older versions).

Not yet in this build: the v3.6.3 detailed diagnostic capture (F8 still exports the console).

