# Action combat and movement

An opt-in layer on Garland's cavern fighting.  With every switch left at its
default, the port plays the original game: the same steps, the same sword,
the same damage, the same pictures.  Headless runs (`--screenshot`, `--trace`,
the frame selftest) ignore the switches even when `zeliard.ini` has them on,
so those hashes do not move.

Nothing here is written into the 256-byte `NAME.USR` save.  Stamina, the combo
count and the parry timer live only in memory.

## Switches

All of them default to off.  `on` / `off` / `yes` / `no` / `1` / `0` are accepted.

| Key | Meaning |
|---|---|
| `action_combat` | Master switch.  `on` enables every system below. |
| `stamina` | The stamina bar, and the costs and refunds that use it.  Unset follows the master switch. |
| `dodge_roll` | The dodge roll.  Unset follows the master switch. |
| `shield_parry` | The parry button.  Unset follows the master switch. |
| `attack_styles` | Upward thrust, plunge, charge slash and the 3-hit combo.  Unset follows the master switch. |
| `crouch_upgrade` | Crouch-guard, the slow crawl and crouch-to-roll.  Unset follows the master switch. |

An individual key that is set wins over the master.  `action_combat=on` together
with `dodge_roll=off` enables everything except the roll.  `action_combat=off`
together with `shield_parry=on` enables only the parry.

```
action_combat=on
dodge_roll=off
key.roll=V
key.parry=Q
pad.roll=Left Stick
pad.parry=Right Stick
```

## Controls

The new buttons use the same `key.<action>` / `pad.<action>` lines as the rest
of the port.  They are read only while the matching system is on, so the
default keys do nothing until then.

| Action | Default key | Default pad | What it does |
|---|---|---|---|
| `roll` | Left Shift, and V | Left stick click | Dodge roll.  V also cycles the display filter; rebind one of them if that gets in the way.  Left Shift still fast-forwards while it is held. |
| `parry` | Q | Right stick click | Active shield parry.  Q quits only from the pause screen. |

A roll also starts on a double-tap of Left or Right (release and press the
same direction again within about half a second).

Attack styles do not add buttons.  They read the direction held with Attack
(Space, X or Ctrl, the existing sword keys):

| Input | Result |
|---|---|
| Attack, tapped | Ground combo slash.  Three taps inside the chain window.  The third hit knocks the foe back and adds a little damage. |
| Attack, held and released | Charge slash, once the hold passes a short threshold (five logic ticks, a bit under half a second at the default speed).  A heavy cleave plus a short wave in front of the blade.  Bonus damage, a stronger knockback, and a stamina cost.  A short hold that never reaches the threshold is a normal combo tap. |
| Up + Attack | Upward thrust, the swing that reaches bats and ledges.  It starts on the press. |
| Down + Attack, in the air | Downward plunge.  It strikes below Garland and, when it hits a foe, bounces him upward. |

## Dodge roll

Five logic ticks at the game's step rate (about 11.8 Hz at speed 5), of which
four move him one tile each.  He is invulnerable for those ticks: enemy
contact and enemy shots do not hurt him, and solid enemies do not stop the
roll, so he passes through them.  A wall, a hazard tile or a ledge stops the
roll on the last safe tile.  It spends stamina and then waits out a short
cooldown.

Starting the roll while crouched, or while Down is held, keeps the short
hitbox for the whole roll, so the same low passage a crawl fits through can
be rolled through.  That is the crouch-to-roll.

## Crouch

Holding Down still crouches, and the body is still two tiles tall instead of
three.  With the crouch upgrade:

* **Crawl.** Left or Right while crouched walks at half speed, one tile every
  other tick, under a ceiling a standing Garland cannot enter.
* **Crouch-guard.** While he is crouched on the ground, an enemy touch (and a
  shot that gets past the shield) is reduced.  A shield takes half off; bare
  arms take a quarter.  The brace spends a little stamina.  With no stamina
  left the hit is full.
* **Crouch-to-roll.** A roll from that stance keeps the short body, as above.

## Stamina

The bar holds 100.  A roll costs 34, a parry costs 16, a charge slash costs
40, and a crouch-guard costs 6.  If there is not enough for the action, the
action does not start (a charge that cannot be paid becomes an ordinary
combo tap; a guard that cannot be paid does not reduce the hit).

Regen waits eight logic ticks after the last spend, then restores 8 a tick
until the bar is full.  It pauses while a roll, a parry window or a charge
hold is in progress.

A successful parry refunds 24 stamina (the 16 it cost, plus a little) and one
charge of the spell Garland has selected, up to that spell's maximum.  There
is no separate magic pool in the original; spell charges are the magic he
carries.

## Parry

Pressing the parry button opens a three-tick window, then a six-tick recovery
during which another parry will not start.  An enemy touch or an enemy shot
that lands inside the window:

* deals no damage,
* knocks a touching foe back two tiles,
* sends a horizontal or diagonal shot back the way it came, and cancels a
  shot that was flying straight up or down,
* plays the shield-block sound and flashes the bar,
* refunds stamina and one spell charge, as above.

The same window does not cover hazard tiles.  Those still hurt.

## Where the bar is drawn

The stamina bar is not part of the engine framebuffer.  After the picture has
been composited (HD art, the upscaler, then parallax), `present.c` draws the
bar into the rectangle the window is actually showing.  When zoom is on, that
rectangle is the crop of the stone border (`present.h`: x 48, y 14, 224×182
of a 320×200 picture).  The bar is placed inside that crop, so parallax cannot
cover it and zoom cannot clip it.  Three small pips to its right show the
combo step.  The bar turns gold when stamina is low, white while a charge is
held past the threshold, and cyan for a moment after a parry.

With `stamina` off, nothing is drawn and the picture pointer the rest of the
port uses is left alone.
