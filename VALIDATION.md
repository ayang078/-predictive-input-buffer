# Validation for BASU 4.0.3 Legacy

All files in `src/` and `resources/` are byte-for-byte identical to the
shipped 4.0.0 Legacy ZIP. The manifest is identical aside from the version
and description. The existing portable tests exercise the timing policy;
they do not run Geometry Dash or verify Windows loading.

| Case | Expected result |
|---|---|
| Sonic Wave Infinity opening cube/orb click, with the same settings and checkpoint in 4.0.0 and 4.0.3 | Both builds use the same input and forecast rules. With orb retiming off, a press the orb aligner already sees activate a ring is not delayed by that aligner. |
| Same practice checkpoint, Up Arrow, Wide on and off | Native jump works in both cases. If the game reports the key as its alternate route, it still gets both edges. |
| Straight-fly guard has changed the simulated button state; press and release Up | The physical edge reaches the game with its original route and immediately ends the override. |
| A narrow headhitter with Wide on; same row with Wide off | With Wide on, a two-to-five-tick cube hop can qualify after clearing the specific obstacle. The regular buffer keeps its old landing rule. |
| Rapid opposing wave edges after a corrected input | Each edge reaches a separate physics step. An already longer gap stays unchanged. |
| Bounded wave corridor, then a free-mode wave section | A delayed path cannot cross the known native floor or ceiling to take a shortcut. In free mode, the mod does not invent a route or a wall. |
| Press 8 twice during a live attempt | Green light appears only while assistance is off. No overlay or sound is added. |

Test the same inputs and start position with and without Click Between
Frames. The alternate-route fix applies to native jump events that reach
BASU. A missing event upstream, or a custom Jump/Player 2 binding, needs
to be checked in GD or the keybind mod.
