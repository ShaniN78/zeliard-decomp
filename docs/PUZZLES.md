# Cave puzzles and secret shrines

Optional full-screen puzzles in the caverns. **Off unless** `zeliard.ini` says `cave_puzzles=on`. With the toggle off, nothing in this system runs: the cavern plays as before, headless screenshots and traces are unchanged, and no `zeliard-puzzles.dat` is written.

Shrines sit on open floor at landmarks. They do not edit the collision map, doors, or enemy tables, so they cannot softlock a route. Esc always leaves a seal unsolved.

## Controls

| Key | Gamepad | Action |
|---|---|---|
| `E` (`key.interact`) | Right Stick (`pad.interact`) | Examine a shrine Garland is standing on or beside |
| Arrows | D-pad | Move the cursor, or slide a block |
| Enter, Space, or `E` | A, or the interact button | Toggle, rotate, confirm, strike |
| `R` | Y or the right shoulder | Reset the puzzle, or the guardian fight |
| Esc | B, Back, or Start | Close the overlay. A fight in progress is abandoned |

Rebind either control the same way as the other actions:

```
cave_puzzles=on
key.interact=E
pad.interact=Right Stick
```

`on` / `off` / `1` / `0` / `yes` / `no` all work. A missing line means off. While the overlay is up the cavern does not step: enemies, timers, and hazards wait.

Standing within one cell of a shrine shows `[E] Examine` (or whatever `key.interact` is). A glowing rune marks a shrine within eight cells. Both are drawn after the parallax layers, inside the rectangle `zoom=1` keeps on screen, so the crop does not slice them off.

## Puzzle types

1. **Rune Lights.** A 3×3 or 4×4 of seals. Pressing one toggles it and the four orthogonal neighbours. Light every seal.
2. **Crystal Circuit.** Carved conduits. Each press rotates a stone a quarter turn. Connect the bright source to every gold socket. Empty cells do not turn.
3. **Elemental Sequence.** The shrine plays Fire, Ice, Wind, Earth. Repeat the pattern. A wrong rune plays it again. Enter skips a replay.
4. **Sliding Seal.** A 3×3 of numbered blocks with one gap. Arrows move the gap. The seal opens at `1 2 3 / 4 5 6 / 7 8` with the gap at the bottom right.
5. **Weighted Dials.** Three or four dials, values 0–3. Turning one also turns its neighbours. All of them must read 0.

High-tier seals add a **shrine guardian** after the board is solved. The guardian telegraphs STRIKE, REST, or SLAM, then you choose:

- **Strike** deals 3, or 6 if Focus is armed. You take the full hit.
- **Guard** takes 1 from a hit and 0 from a rest. An armed Focus stays armed.
- **Focus** arms the next Strike and takes the full hit.

A fall stands you back up inside the same fight; the seal is not lost. Reset restarts the fight. Esc abandons it and the board must be solved again. Winning pays the relic and the rest of the reward. Losing the fight never touches Garland's real LIFE.

## Shrines

Two per cavern, on cells the routes already walk. Columns and rows are map cells.

| Cave | Map | Cell | Shrine | Puzzle | Reward |
|---|---|---|---|---|---|
| 1 | MP10 | 66, 7 | Muralla Shelf | Rune Lights 3×3 | 250 gold, an 80-HP potion |
| 1 | MP10 | 100, 7 | East Shelf | Sequence of 4 | full heal, 5 almas |
| 2 | MP20 | 89, 44 | First Key Alcove | Crystal Circuit 3×3 | 400 gold, a full-heal potion |
| 2 | MP20 | 149, 44 | Second Key Alcove | Weighted Dials ×3 | 10 almas, every spell refilled |
| 3 | MP30 | 70, 7 | Gallery Seal | Rune Lights 4×4 | 600 gold |
| 3 | MP30 | 140, 42 | Row Shelf | Sliding Seal | 15 almas, an all-spells potion |
| 4 | MP40 | 105, 27 | Ice Wait | Crystal Circuit 4×4 | 800 gold, full heal |
| 4 | MP40 | 86, 22 | Helada Mouth | Sequence of 5, then a guardian | Seal of Embers, +10 max LIFE, full heal, 1000 gold |
| 5 | MP50 | 94, 11 | Tumba West | Sliding Seal | 20 almas, Sabre Oil |
| 5 | MP50 | 131, 10 | Tumba East | Rune Lights 3×3 | 1200 gold, every spell refilled |
| 6 | MP60 | 315, 49 | Dorado Mouth | Weighted Dials ×4, then a guardian | Seal of Frost, +10 max LIFE, full heal, 30 almas |
| 6 | MP61 | 31, 6 | Dorado Deep | Crystal Circuit 3×3 | 1500 gold, a full-heal potion |
| 7 | MP70 | 1, 22 | Caliente Ledge | Sequence of 6 | 2000 gold, full heal, every spell refilled |
| 7 | MP70 | 152, 7 | Spitter Rope | Sliding Seal, then a guardian | Seal of Gale, +10 max LIFE, 40 almas |
| 8 | MP80 | 111, 21 | Pureza Mouth | Rune Lights 4×4 | 3000 gold, an all-spells potion |
| 8 | MP81 | 123, 6 | Alguien Gate | Crystal Circuit 4×4, then a guardian | Seal of Stone, +20 max LIFE, full heal, 50 almas, 2500 gold |

Gold is capped at the 24-bit counter. Almas cap at 65535. A potion goes in the first empty `[A6]` slot (drug id + 1, the same bytes the status screen already uses). If all five slots are full, the shrine pays 150 gold instead. No shrine grants the Kioku Feather.

The relic is recorded in the side file and the max-LIFE bonus is applied once, to the live character, when the guardian falls.

## Side file

`zeliard-puzzles.dat` sits next to `zeliard.ini` (the same folder `zeliard-rpg.dat` uses). It is a text file:

```
ZELPUZ1
s 0
s 7
relic 1
```

`s` is a claimed shrine index from the table above, top to bottom starting at 0. The file is not a `NAME.USR` record, and saving it does not rewrite `zeliard-rpg.dat` or `zeliard-bounties.dat`. Gold, almas, potions, and the max-LIFE bonus live in the normal player fields, so they go into a save when the game next writes one. The solved bits themselves never enter the 256-byte record.

## Code

`port/puzzle.c` and `port/puzzle.h` hold the boards, the solvers, the side file, and the pixel overlay. `port/config.c`, `port/input.c`, `port/present.c`, `port/main.c`, and `port/Makefile` only gain the toggle, the interact action, the crop rectangle, and the frame hook. `present_overlay_rect` is the zoom crop; the overlay is painted into that rectangle after `parallax_composite`.

`port/test_puzzle.c` covers every solver, reset, the guardian's win and loss, reward application (including a full potion bag), the side file, and that a `NAME.USR` written beside it does not change. Its summary line is `puzzle: N passed`, so the counted assertion totals stay on the original binaries.
