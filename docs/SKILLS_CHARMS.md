# Skills, attributes, and charms

Opt-in build progression for the SDL2 port. It sits on the Phase 1 character
page (`docs/RPG_PLAN.md`). Both toggles default **off**. A headless run
(`--screenshot`, `--trace`, `--frame-selftest`) never reads them, so the
original hit formulas, the RNG, and the selftest hash stay put.

Nothing here writes the 256-byte `NAME.USR` record. Points, learned skills,
charm slots, and monster materials live in `zeliard-rpg.dat` beside
`zeliard.ini`. A Phase 1 file (header `ZELRPG1`, kill lines, play time) still
loads. Once any of this data is non-zero the same file gains a `build 2` line
and the new keys. Older readers ignore those lines.

Turning `rpg_skills` or `rpg_charms` on also opens the Tab character page, so
the new sub-tabs have somewhere to live. `character_page` itself is unchanged
when both new toggles are off: no tab strip, no points, no drops.

## zeliard.ini

```
rpg_skills=off
rpg_charms=off
```

| Key | Default | Effect |
|---|---|---|
| `rpg_skills` | off | Attributes, skill points, and the Skills tab |
| `rpg_charms` | off | Three charm slots, monster materials, and the Charms tab |
| `character_page` | off | The original overview. Left on by either toggle above |

On the page, Left/Right or 1/2/3 switch Overview, Skills, and Charms. Up/Down
move the cursor. Enter spends a point, crafts, or equips. `U` upgrades the
highlighted charm. `R` respecs in town. A pad uses the d-pad, A, X, and Y for
the same four jobs.

The panels are drawn after parallax, in source pixels, inside the `zoom=1`
crop (x 48, y 14, 224×182 of a 320×200 picture).

## Attributes

A sage visit that raises `[8D]` grants **1 attribute point** and **1 skill
point**. The first time skills are enabled, points are granted for every level
already earned (`banked` starts at 0, so a level-5 save receives 5 and 5).
The grant only moves forward. Each attribute ranks from 0 to 12.

| Attribute | Each point |
|---|---|
| Vitality | +6 max LIFE. On the natural 16-frame tick, +1 LIFE per 2 points |
| Strength | Melee damage gains `damage × Strength / 8`, and at least +Strength |
| Arcana | Spell damage gains `damage × Arcana / 5`. Arcana 1–2 refunds every 4th cast, 3–5 every 3rd, 6+ every 2nd |
| Agility | +4 crit chance per point (cap 75 with other bonuses). At 2+ the hero sometimes takes a second step (`Agility/2` frames out of 4). At 4+ the sword swing advances an extra step |

Crits are not a `krn_random` draw. The roll is
`(frame × 31 + hero column × 17 + foe column × 13) mod 100`, so coin drops
keep the original sequence.

## Skills

Fourteen skills. Costs add up to more than a full sage career, so a build
leaves some of them unlearned. A sword hit is source 1 (the original slash).

| Skill | Cost | Effect |
|---|---|---|
| Spellblade | 2 | The next sword hit after a cast deals +6 + 2×Arcana |
| Flank | 1 | A sword hit from behind the foe's facing deals half again |
| Riposte | 2 | The next sword hit after a blocked blow deals half again, plus 4 |
| Second Wind | 3 | Once per cave (`cur_map`), a killing blow leaves 1 LIFE, or 8 if Vitality is 6+ |
| Almas Magnet | 1 | Pickups connect two cells further out |
| Arcane Conduit | 2 | A sword kill restores one charge of the selected spell |
| Treasure Hunter | 2 | Monster coin tables prefer their even (usually best) entry. Almas and chest gold pay half again. Material drops hit on 70 instead of 40 |
| Iron Skin | 2 | Incoming damage of 4 or more loses a quarter |
| Swift Feet | 1 | A ground walk takes a second step, and the swing hastens |
| Focused Strike | 2 | +20 crit chance. A crit doubles the sword hit |
| Battle Medic | 2 | A sword kill restores 6 + 2×Vitality LIFE |
| Executioner | 2 | A foe on 12 LIFE or less takes double |
| Bulwark | 1 | The shield loses half as much durability. LIFE damage of that hit is unchanged |
| Blood Thief | 2 | A sword hit restores 1 LIFE per 8 damage |

**Respec**, in town only (`cur_map` has the town bit): 100 almas, or 500 gold
if the purse is short. Every spent attribute and skill point returns. Nothing
is charged when nothing was spent.

## Monster materials

A kill rolls `(frame × 17 + cavern × 13 + class × 7 + EXP) mod 100`. Under 40
(under 70 with Treasure Hunter or a Miser Ring) the foe leaves one material in
the side file. The original four-entry coin table is not redrawn. Bosses, when
charms are on, also leave one Boss Heart and one Demon Fang.

| Cavern | What falls |
|---|---|
| 1 | Bat Wing, Silk Thread, Slime Core, Stone Shard |
| 2 | Scale, Slime Core, Bat Wing (both birds) |
| 3 | Silk Thread, Demon Fang, Stone Shard |
| 4 | Stone Shard, Slime Core, Frost Crystal, Stone Shard |
| 5 | Spirit Core, Slime Core, Demon Fang, Frost Crystal |
| 6 | Spirit Core, Scale, Demon Fang, Stone Shard |
| 7 | Demon Fang, Ember Heart |
| 8 | Demon Fang, Stone Shard, Bat Wing |
| Boss | Boss Heart and Demon Fang |

## Charms

Three slots, beside the original worn item (the boots and capes in `[9E]` /
`[A1]`). A charm is crafted in town from almas and materials, then equipped.
Enter on a charm you own equips it in the first free slot, or unequips it.
`U` upgrades rank 1 to rank 2 for the same materials again and 1.5× the almas.

| Charm | Almas | Materials | Effect |
|---|---|---|---|
| Vampire Ring | 30 | 2 Demon Fang, 1 Boss Heart | Sword hits restore 15% LIFE, 30% when upgraded |
| Sage Loop | 40 | 2 Spirit Core, 1 Frost Crystal | Every second cast is free (or better, if Arcana already is). One charge returns on the LIFE tick |
| Warding Band | 25 | 2 Stone Shard, 1 Silk Thread | Hazard damage is halved |
| Hawk Eye | 20 | 2 Bat Wing, 1 Demon Fang | +15 crit chance |
| Boss Cleaver | 80 | 1 Boss Heart, 2 Demon Fang | Hits on a boss map deal 40% more |
| Miser Ring | 20 | 3 Slime Core | Almas and gold pay +25%, or +50% when upgraded |
| Ember Signet | 40 | 2 Ember Heart, 1 Boss Heart | Cavern 7 damage is halved. Sword hits gain +3 |
| Frost Signet | 40 | 2 Frost Crystal, 1 Stone Shard | Damage taken drops by 2. Spells gain +3 |
| Runner Loop | 25 | 2 Bat Wing, 1 Silk Thread | The swing hastens. Every other step is doubled |
| Medic Charm | 30 | 2 Slime Core, 1 Spirit Core | The natural LIFE tick restores 4 more |
| Iron Band | 35 | 3 Stone Shard | Damage taken drops by 3 |
| Magnet Stone | 15 | 2 Stone Shard, 1 Bat Wing | Pickup reach grows by one cell |
| Execution Ring | 60 | 1 Demon Fang, 2 Boss Heart | A foe on 24 LIFE or less takes double |
| Conduit Band | 45 | 2 Spirit Core, 1 Ember Heart | A sword kill restores one magic charge |

Treasure Hunter and a Miser Ring stack: hunter's half-again is applied first,
then the ring. Almas Magnet and Magnet Stone add. Arcane Conduit and Conduit
Band each restore one charge.
