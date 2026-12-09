# Extra spells and weapons

The original game has seven spells (Espada, Saeta, Fuego, Lanzar, Rascar, Agua, Guerra) and six swords (Training through Enchantment), plus six shields. The port can add more without changing that set. With `extra_content=off`, or in any headless run that does not pass `--extra-content on`, the shops, the damage formulas and the 256-byte save are the original ones. `--frame-selftest` never loads the catalogue, so its logic hash does not move.

A window defaults to **on**. Put this in `zeliard.ini` to go back:

```
extra_content=off
```

`on` and `off` are the spellings the settings file accepts (also `1` and `0`). A missing line means on for a window. The command line wins: `--extra-content on` or `--extra-content off`.

## What was added

Damage for a sword is `base + level/2`, times one more for each point of Sabre Oil, doubled on a down-thrust, and never past 255. That is the original formula (fight.bin `98B8`). Spell damage is a flat number, the way `98BE` works, and does not grow with level. A new spell spends one charge of its own stock. Chikara Powder, an Elixir of Kashi while that spell is selected, and a level at the sage refill those charges. Holy Water of Acero also refills an extra shield, up to its own maximum.

Town ids are the shop's `[C006]`. Id 1 is Felishika's Castle and Muralla Town together. Later ids follow the road east (see docs/TOWN.md; the price table's row labels after Muralla are one town ahead of the id). A record is sold once the hero is in a town whose id is at least `town`.

### Spells

| Spell | id | What it does | Damage or effect | Charges | Price | Town id |
|---|---|---|---|---|---|---|
| Cadena | 8 | A Saeta bolt that also strikes the nearest other foe within 6 cells | 12 | 5 | 2400 | 3 |
| Orbe | 9 | A Fuego-coloured bolt that steps toward a foe ahead of it | 10 | 4 | 3200 | 4 |
| Cura | 10 | Restores life. No projectile | 40 life | 4 | 900 | 1 |
| Escudo | 11 | For 20 frames, a hit that gets through takes half | ward | 3 | 1600 | 5 |

They are bought in the weapon shop's weapon list, under their own names, and then chosen on the status screen like any other spell. Buying one you already know refills it once some charges are spent. The pictures are an existing spell's cells (Saeta, Fuego, Agua, Espada). A PNG can replace the icon or the projectile; see below.

Cadena and Orbe use hit source 10. Bosses that only flinch for Fuego, Lanzar or Guerra still ignore them, the same way they ignore Espada. The number they do take is the spell's own damage, then that boss's usual spell multiplier.

### Weapons

| Weapon | id | Base | Reach | Effect | Price | Town id |
|---|---|---|---|---|---|---|
| Hunter Blade | sword 7 | 6 | Training (section 0) | none | 7600 | 3 |
| Tempest Sword | sword 8 | 16 | Knight (section 1) | a spark rides each swing, for 4 damage | 18000 | 5 |
| Dawn Brand | sword 9 | 48 | Enchantment (section 2) | a connecting frame gives 1 life back | 46000 | 7 |
| Mirror Shield | shield 7 | 900 durability | one step past Titanium | Holy Water restores 140 | 32000 | 6 |

Hunter sits between the Spirit sword (4) and the Knight's sword (8), with the Spirit sword's reach. Tempest is the step before Illumination: less than Illumination's 32, plus a short bolt. Dawn is the step before the Enchantment sword, which is still found, not sold. Mirror has more durability than Titanium (600) and the original shield formula already sheds one more step of a blow at shield 7.

The weapon shop lists a sword or shield you are not already holding, and trades the old one in at half its price in that town. Original stock bits are not used for these, so a save the original game reads does not gain a phantom sword in the shop.

## Defining more

`port/extra.ini` is the catalogue. The same text is compiled in, so a build still has the starter set if the file is not next to the executable. On startup the port also reads, and lets them replace an id or add a new one:

* `extra.ini` in the working directory
* `extra.ini` next to the executable
* `mods/extra.ini` next to the executable
* `extra.ini` inside the folder named by `mods=` in `zeliard.ini`
* `mods/extra.ini` in the working directory

A record with an id that already exists replaces that record. Spell ids run from 8 to 31, sword ids from 7 to 22, shield ids from 7 to 14.

```
[spell]
id=12
name=Nova
behavior=bolt
damage=20
life=6
sprite=4
max=3
price=4000
town=6
pierce=0
blurb=A Lanzar bolt that dies on the first foe.

[sword]
id=10
name=Glass
line2=Fang
base=24
section=1
price=26000
town=6
effect=none
blurb=Between Tempest and Dawn.

[shield]
id=8
name=Onyx
line2=Shield
hp=1200
holy=160
price=48000
town=8
blurb=The last shield on the road.
```

`behavior` is one of:

| Name | Original it follows |
|---|---|
| `bolt` | Espada, Saeta, Lanzar. `pierce=0` dies on the first hit |
| `arc` | Fuego. Flies `fly` frames, then drops |
| `rain` | Rascar. Four sprites, two rows down a frame |
| `spread` | Agua. Three bolts, the outer two two rows off |
| `burst` | Guerra's idea, limited to foes near Garland |
| `chain` | a piercing bolt plus the nearest other foe inside `radius` |
| `homing` | a bolt that steps one row toward a foe ahead of it |
| `heal` | restores `heal` life |
| `ward` | for `ward` frames, remaining damage is halved |

`sprite` is 1 Espada through 7 Guerra, and only chooses which cells are drawn. `section` on a sword is 0, 1 or 2, the three shapes in `sword.grp`. `effect` is `none`, `spark` (the `spark=` damage rides the swing) or `leech`.

## Pictures

Drop PNGs in an `hd/` or `mods/` folder (the same folders the rest of the art uses):

| File | Replaces |
|---|---|
| `extra/spell/8.png` | Cadena's icon on the status screen and the HUD. 16 px, or a multiple |
| `extra/proj/8.png` | Cadena's projectile. 16 px |
| `extra/proj/0.png` | the Tempest spark |
| `extra/sword/7.png` | the Hunter blade while it is swung, and its inventory picture. 32 px |
| `extra/shield/7.png` | the Mirror shield's icon. 16 px |

The number is the id. Until a PNG is there, the game draws the original cells named above.

## Saves

`NAME.usr` stays a 256-byte original record. While an extra sword, shield or spell is equipped, the file stores the last original sword, shield and selected spell instead, and the extra id, charges and shield durability go in `NAME.usr.extra` beside it. The original game never reads that file. Loading with `extra_content=off` ignores it, so the hero has the original equipment the `.usr` names. Saving in that mode deletes the sidecar; the next time the feature is on, those extras are gone and the `.usr` is the whole save.
