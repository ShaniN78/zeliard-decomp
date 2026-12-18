# Tactical monsters, elemental statuses, and remake difficulty

Three independent switches in `zeliard.ini`. Each one defaults to **off**. With all three off, cave fights, damage, boss HP, drops and the 256-byte `NAME.USR` save are the original game. A headless run (`--screenshot`, `--trace`, `--frame-selftest`) stays off unless the matching command-line flag is passed, so the logic hash does not move.

```
extra_monsters=on
elemental_status=on
remake_difficulty=on
```

`on` / `off` (also `1` / `0`, `yes` / `no`) are accepted. A missing line means off. The command line wins: `--extra-monsters on`, `--elemental-status on`, `--remake-difficulty on`.

The rules live in `port/monsters_ext.c`. The original enemy update, sword, and boss code only call into it. While a switch is off, that call returns without changing HP, position, RNG or the framebuffer.

## Archetypes (`extra_monsters`)

On each map load, and again when an enemy respawns, a stable mix of its cavern, class and home cell picks a role. The same creature is the same role every visit. About 40% of eligible foes stay on their original AI. The rest are upgraded in place. Icicles and falling rocks are left alone, and the lower half of a tall sprite is not a second creature. A tall upper body can be a shielded guard; it does not take a mover role, because that AI is written for one record.

| Role | What it does |
|---|---|
| Shielded guard | A horizontal slash from the front clinks and does not connect. A down-thrust, an upward slash, any spell, and a hit from behind all land. The outline is steel-blue. |
| Ranged caster | Stands off, flashes a telegraph, then fires an elemental bolt toward Garland. The bolt uses the cavern's element. |
| Lunging charger | Walks, flashes, then dashes along the floor until a wall or the dash runs out. |
| Splitting slime | On death, becomes two smaller children that step toward Garland every frame. Children do not split. |
| Roaming elite | Can be any of the above, or a plain foe. Gold aura, corner badge and a 10-pixel HP bar. HP is doubled (tripled if remake difficulty is also on). The kill pays bonus EXP, gold and almas on top of the original drop. |

Elites are a separate roll: 12% of eligible foes, or 28% with remake difficulty.

### Pictures

The port tints and outlines the original sprite. It does not replace the indexed framebuffer, so `make verify` is unchanged while the switches are off. With them on, the cues are drawn after parallax and clipped to the zoom=1 crop (`present_cue_rect` in `port/present.c`), which is the playfield plus the HUD panel and not the stone frame.

Optional HD art, dropped in `hd/` or `mods/` like every other replacement:

| File | Replaces |
|---|---|
| `monster/arch/1.png` | shielded guard, 16 px |
| `monster/arch/2.png` | caster |
| `monster/arch/3.png` | charger |
| `monster/arch/4.png` | splitting slime |
| `monster/arch/5.png` | split child |
| `monster/elite/0.png` | elite overlay, 16 px |
| `monster/status/1.png` .. `4.png` | burn, freeze, shock, poison icon |
| `monster/bolt/1.png` .. `5.png` | fire, ice, lightning, poison, water bolt |

A missing file keeps the procedural outline, aura and badge. Transparent texels leave the original sprite.

## Elemental statuses (`elemental_status`)

Four statuses. A connecting hit of the matching element applies one. Damage-over-time numbers below are per tick, not per frame.

| Status | From | On a foe | On Garland |
|---|---|---|---|
| Burn | Fire (Fuego, Orbe, Dawn Brand) | 2 damage every 8 frames of the timer | 2 damage every 10 |
| Freeze | Ice or water (Agua) | skips movement and attacks on odd timer ticks, pale blue tint | skips movement and swings on odd frames |
| Shock | Lightning (Saeta, Guerra, Cadena, Tempest Sword) | a short stun, and hits that land during it deal ×1.5 | the same bonus on the next hits, and no move or swing while it lasts |
| Poison | Rascar, and poison bolts | 1 damage every 12 frames | 2 damage every 12. Cleared by Ken'ko Potion, Juu-en Potion, or Cura |

Ken'ko and Juu-en are the antidote draughts: the original game has no poison item, and those two are the healing potions. Cura (and any other extra spell whose behavior is `heal`) clears every status on Garland.

### Chart

A weakness doubles the hit. A resistance halves it. If a foe is both, the weakness wins. Water counts as ice as well as water, so an ice-weak foe is weak to Agua.

| Cavern | Weak | Resists |
|---|---|---|
| 1 open | Lightning | — |
| 2 growth | Fire | — |
| 3 burrow | Ice | — |
| 4 ice | Fire | Ice, water |
| 5 water | Lightning | Ice, water |
| 6 ghosts | Fire | Poison |
| 7 heat | Ice, water | Fire |
| 8 depths | Lightning | — |

Shielded guards and the armored originals (ice shell, cavern-3 beetle, cavern-8 gunner) are also weak to lightning. Slimes are weak to fire.

Bosses use the same elements when this switch is on. The crab, tako, lega, akma and mao2 are weak to lightning. Zela, the dragon and zel2 are weak to ice and water and resist fire. The dragon's fire resistance is the one the chart is easiest to see: Fuego hits for half, Agua for double, and a sword with no element is unchanged.

The first time a weakness or a resistance actually changes a number, it is written to `zeliard-bestiary.dat` beside `zeliard.ini`. That file is not `NAME.USR` and not the RPG side file. The original save page is never touched.

Spell and weapon elements:

| Source | Element |
|---|---|
| Saeta, Guerra, Cadena (extra 8) | Lightning, shock |
| Fuego, Orbe (extra 9), Dawn Brand (sword 9) | Fire, burn |
| Agua | Water, freeze |
| Rascar | Poison |
| Tempest Sword (sword 8) | Lightning, shock |
| Other swords and Espada, Lanzar | None |

## Remake difficulty (`remake_difficulty`)

Garland with the extra swords still meets a fight.

- Contact damage is ×1.5. In a boss room that rises again at phase 2 and again at phase 3.
- Foes that kept their original AI take an extra step toward Garland every third frame, once they have landed.
- Casters and chargers telegraph for 3 frames instead of 6, casters loose every 18 frames instead of 32, and a dash covers 10 cells instead of 7.
- Elite chance is 28%, and elite HP is ×3 rather than ×2. Bonus drops are doubled.
- Boss HP is ×1.5, applied when the boss is created, so the HP bar's full value matches.
- Phase 2 starts under half HP, phase 3 under a quarter. Each phase fires an extra elemental bolt on a shorter cadence (80, then 48, then 28 frames). The bolt's element is the one that boss is weak to.

Remake difficulty does not change the original AI tables. It only adds the step, the bolt and the multipliers above, and only while the switch is on.
