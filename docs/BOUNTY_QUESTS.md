# Town bounty board and side quests

Opt-in work for the SDL2 port. Towns post contracts tied to the cavern next door, and the same key opens a read-only quest log in a cavern or over the pause screen. Nothing here is on unless `zeliard.ini` says so, and nothing here is written into the 256-byte `NAME.USR` record.

Headless runs (`--screenshot`, `--trace`, `--script`, the frame selftest) ignore the switch, so those pictures and the hash stay on the original game.

## Switch and keys

In `zeliard.ini`, next to the other settings:

```
town_bounties=on
key.bounty=B
```

`town_bounties` defaults to off. Any other word than `on` / `off` (and the usual `1` / `0`, `yes` / `no`, `true` / `false`) is ignored and the board stays off.

`key.bounty` is the ordinary binding. The default is `B` in town and in a cavern. `pad.bounty` is accepted the same way as the other actions; there is no default controller button.

`B` opens the board. In a town it is interactive: Up and Down move the cursor, Enter accepts an offer or turns in a finished contract, `B` or Esc closes it and the game resumes. In a cavern the same key opens a read-only quest log. Enter there only reminds you to turn the contract in at a town. Opening it from the pause menu hides that menu; closing the log returns to the menu.

While the board is closed in town, a one-line prompt sits in the playfield (`B  Bounty Board`, or whatever `key.bounty` is bound to). A short toast appears when a contract advances, finishes, or is paid. Both are drawn after the parallax layers and inside the rectangle `zoom=1` keeps (the playfield plus the HUD, not the stone border), so they stay visible with `zoom=1` and `parallax=on`.

The pause menu's key list gains a Bounty board row only while the switch is on.

## What you can carry

Three contracts at once. A finished contract still occupies a slot until you turn it in. A fourth accept is refused. You may turn a finished contract in at any town's board, not only the town that posted it. Offers themselves are the town's own list.

Rewards are one of:

| Pay | What you receive |
|---|---|
| gold | added to the purse |
| almas | added to the almas count |
| potion | the first drug-shop draught, in the first empty potion slot. If the bag is full the contract still closes and the toast says so |
| might | for 480 logic frames the sword's damage term is one higher. The bonus is not written into the player page |
| regen | for 480 logic frames, one HP every 16 frames, up to the maximum |

Dying fails an open relic and an open no-death streak. A contract that already reads ready is kept. Leaving the cavern ends a relic run: an unfinished relic goes back to zero, a finished one stays ready to turn in.

Progress is saved in `zeliard-bounties.dat` beside `zeliard.ini` (the same folder `zeliard-rpg.dat` uses). The file starts with `ZELBTY1`. It is not a save and it is not read by the original game. A relic's in-progress count is for the current visit; a restart begins that run over. Hunts, elites, finished contracts and a blessing's remaining frames are kept.

## Story on the board

The top of the board reads the live player page. It does not store a second copy.

| Line | Source |
|---|---|
| Sages n/8 | bits of page `[E5]`, high bit first: Marid, Yasmin, Hajjar, Chiriga, Hisham, Maryam, Saied, Indihar |
| Tears n/9 | page `[A0]`, the Tears of Esmesanti, clamped at 9 |
| Bosses n/9 | a non-zero byte at the nine boss-defeated addresses in `docs/STATE_PAGE.md`, in that order: `[00]` Cangrejo, `[08]` Pulpo, `[10]` Pollo, `[18]` Agar, `[20]` Vista, `[28]` Tarso, `[30]` Paguro, `[32]` Dragon, `[47]` Alguien |

The names follow that address order. A byte counts when it is not zero.

## The eight boards

Castle shows Muralla's list. Esco shows Pureza's. Every other town shows the cavern it stands beside.

| Town | Cavern | Hunt | Elite | Relic (one visit) | Survival | Rewards, in that order |
|---|---|---|---|---|---|---|
| Muralla | 1 Malicia | 6 frogs (class 2) | Cangrejo | 30 gold | 8 kills without dying | 150 gold, 40 almas, a potion, might |
| Satono | 2 Peligro | 5 blue slimes (class 2) | Pulpo | reach column 40 | enter the cavern | 250 gold, 80 almas, a potion, regen |
| Bosque | 3 Madera | 10 of any monster | Pollo | 15 almas | 12 kills without dying | 400 gold, 150 almas, 400 gold, might |
| Helada | 4 | 4 shell crawlers (class 0) | Agar | reach column 50 | enter the cavern | 500 gold, 200 almas, a potion, regen |
| Tumba | 5 | 8 of any monster | Vista | 80 gold | 10 kills without dying | 700 gold, 300 almas, a potion, might |
| Dorado | 6 | 4 flying fish (class 2) | Tarso | 25 almas | enter the cavern | 900 gold, 400 almas, 900 gold, regen |
| Llama | 7 | 6 of any monster | Dragon | reach column 30 | 8 kills without dying | 1200 gold, 600 almas, a potion, might |
| Pureza | 8 | 5 of any monster | Alguien | 40 almas | enter the cavern | 1600 gold, 800 almas, a potion, regen |

A hunt counts the killing blow on that cavern's foe. The lower half of a tall sprite is not a second kill. An elite counts when that boss's overlay reports the kill (`boss_defeated`), matched by the overlay index: Cangrejo, Pulpo, Pollo, Agar, Vista, Tarso, Dragon, Alguien. Gold and almas relics count what you gain after you enter the cavern, until you leave or die. A column relic counts the hero's map column. "Enter the cavern" finishes when you walk in with the contract already active, so take it in town and then go inside.

## Code

`port/bounty.c` and `port/bounty.h` hold the catalogue, the side file, the story readout and the overlay. The game calls in through `bounty_hook_town` (from `town.c`), `bounty_hook_kill` and `bounty_hook_might` (from `enemy.c`), and `bounty_observe_cave` from the windowed cavern frame. `present_overlay_safe` in `present.h` is the zoom crop, and `present_zoom_rect` uses it, so the board and the toast cannot be drawn outside the rectangle `zoom=1` samples. The picture is composited in `main.c` after `parallax_composite`.

`port/test_bounty.c` covers the catalogue, the three-slot cap, hunts, elites, relics, streaks, the story bytes, the side file, the crop, and the ini switch. Its summary line is `bounty: N passed`.
