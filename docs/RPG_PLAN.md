# RPG expansion plan

Phase 1 is in the port now. Later phases stay off until each one has its own
ini toggle, and none of them write the 256-byte `NAME.USR` record. New
numbers live in `zeliard-rpg.dat` beside `zeliard.ini`.

The original does not have attributes, skill points, or quests. Level (`[8D]`)
is only the strength term of the damage formulas, and only a sage writes it
(kenjpro `A306`). Experience (`[8E]`) is what that sage compares with
`EXP_NEXT` at kenjpro `A28C`:

    50 150 300 420 1000 1500 3000 5000 6000 8000 10000 15000 20000 40000 50000 60000

A sage refuses at or above the cap in `A2AC` (Marid 3, Yasmin 6, Hajjar 9,
Chiriga 11, Hisham 13, Maryam 15, Saied 18, Indihar no cap). One visit grants
one level. The HUD and the character page show that same threshold: current
EXP, the EXP the next successful sage visit spends, and the earliest sage
whose cap is still above the hero.

## Phase 1 — this change

- `hud_exp=on` draws a small chip on the presented picture: shown level
  (`[8D]+1`), current EXP, and the next sage threshold. It is painted after
  HD art and the upscaler, on the integer pixel grid of that picture.
- `character_page=on` opens a pause page on Tab (Left Shoulder on a pad).
  `key.character` / `pad.character` rebind it. C stays magic, which is why
  Tab is the default.
- The page shows level, EXP, the next sage, HP, gold, almas, sword, shield,
  magic, the worn item, the bag, potions, sword attack (fight.bin `9851`),
  the shield's touch divisor (fight.bin `75E2`), and play time.
- The one new element is a kill-count bestiary on that page. A kill is
  counted when `kill_with_exp` awards EXP. Counts and play time go to
  `zeliard-rpg.dat`. With the toggle off, nothing is counted and the file
  is not created.

Both toggles default off. Headless runs (`--screenshot`, `--trace`, the
selftest) ignore them, so the original framebuffer and the logic hash do
not move.

## Phase 2 — attributes

Keep `[8D]` as the sage's level. Add a side-file attribute block the page
can show: the attack already derived from sword base `98B8` + level/2, the
shield divisor, and the per-spell bases `98BE`. Do not feed those numbers
back into the hit formulas until a later toggle says so. The first step is
only a clearer breakdown than phase 1's two lines.

## Phase 3 — equipment effects

Swords, shields, and the five worn items already change play (damage,
durability, jump, hazards, conveyors, ice, heat). A later toggle can show
those effects on the page from the tables the port already uses, still
without inventing a new sword. New weapons, if they come from elsewhere,
should be a separate item id stored in the side file, never a new byte
inside the 256-byte save.

## Phase 4 — crafting and upgrades

An upgrade spends almas or a named drop and writes the result in the side
file (a plus on durability, a named kit). The sage level-up and the weapon
shop stay the original transactions. Nothing in this phase edits `[92]`,
`[93]`, or `[94]` unless the player bought that change from the real shop.

## Phase 5 — quests

A short log of flags the original already stores (`[E5]` sages met, boss
room flags, crests). The page lists what is done. New objectives, if any,
are side-file checkboxes completed by reading those same flags. They do
not add EXP and they do not call `kenj_level_up`.

## Phase 6 — skill points

A point pool in the side file, granted when a sage raises `[8D]`, spent on
the phase 2 attributes. Spending updates only the side file. The hit
formula keeps using `[8D]`, the sword, and `[E4]` until an explicit toggle
opts into the extra term, and that toggle stays off for the selftest.

## Rules for every phase

- Default off. Original behaviour is the build CI hashes.
- Side file only. `player_save_usr` remains a 256-byte image of `page[]`.
- Read the original tables instead of retyping them (`EXP_NEXT`,
  `SAGE_MAX_LEVEL`, `SWORD_NAME`, the AI class names in `docs/ENEMIES.md`).
- New code stays in `port/rpg.c` unless a hook really has to live next to
  the engine. One call from `kill_with_exp` is the only engine hook today.
