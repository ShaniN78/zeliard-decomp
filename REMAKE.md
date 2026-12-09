# Zeliard remake notes

This tree is a fork of [awkto/zeliard-decomp](https://github.com/awkto/zeliard-decomp)
(MIT). The engine, the SDL2 port, and the file formats are that project. This
document is the extra layer on top: where the original data lives, the
`zeliard.ini` keys added for a remake, and how replacement art is loaded.

The original game is copyright Game Arts / Sierra On-Line. It is not in this
repository. The port reads a copy you supply.

## Windows

`packaging/windows/build.sh` cross-compiles a 64-bit zip: `zeliard.exe`,
`SDL2.dll`, a commented `zeliard.ini`, and `README.txt`.  No game files are
put in the zip.  On Windows the program looks for `zeliard\`, `hd\` and
`mods\` next to `zeliard.exe`, and reads `zeliard.ini` from that same folder
when the file is there (otherwise it uses `%APPDATA%\awkto\zeliard`).

```sh
packaging/windows/build.sh remake-v0.1.0
```

A push to `main` builds the same zip and publishes it as a prerelease on the
fixed tag `latest`. The asset name does not change, so this URL always
downloads the newest build:

https://github.com/ShaniN78/zeliard-decomp/releases/download/latest/zeliard-remake-windows-x64.zip

Versioned `v*` tags still get their own release, with a versioned filename.
The Linux package workflow does not run on `main`.

## Build

The port is C11. SDL2 is optional: without the headers the same binary still
runs headless (`--screenshot`, `--script`).

```sh
sudo apt install build-essential libsdl2-dev python3-pil
cd port
make
make test          # the engine suite; needs zeliard/ for the full counts
```

`make` produces `port/zeliard`.

## Pointing it at the original data

The game folder is the directory that contains `ZELRES1.SAR`, `ZELRES2.SAR` and
`ZELRES3.SAR` (any mix of upper and lower case). This copy's loader is
`ZELIAD.EXE` (the DOS 8.3 name) and its banner is **Version 1.208**, which is
the version the decompilation describes. `RESOURCE.CFG` in the copy used here
selects `videoDrv:MCGA`.

Search order:

1. `--dir PATH`
2. `$ZELIARD_DATA`
3. `dir=` in `zeliard.ini`
4. `zeliard/`, `../zeliard/`, `./`

```sh
export ZELIARD_DATA=/path/to/the/files
port/zeliard --no-intro
# or
port/zeliard --dir /path/to/the/files --no-intro
```

Keep that folder outside git. `.gitignore` already ignores `/zeliard/`,
`/data/`, `/extracted/` and `/hd-export/`.

Unpack the archives locally (still not committed) with:

```sh
python3 tools/sarex.py extracted
python3 tools/sardec.py extracted
```

`sarex.py` accepts `zelres1.sar` or `ZELRES1.SAR` and writes
`extracted/ZELRES1/`.

## Video mode

The port's default driver is **MCGA**, 320×200. That is the richest original
gameplay picture. The cells are PC-88 pixel pairs, so the VGA DAC is filled
with **64 colours**, not 256. EGA is 640×200 and 16 colours; CGA, Tandy and
Hercules are the other original drivers (`--video mcga|cga|cga2|ega|hgc|tandy`).

Intro and ending art (`gd*.bin`) does use a 256-entry blend palette. That path
is unchanged.

A window is resizable and can be fullscreen (`fullscreen=1` or F11). The
picture keeps the driver's monitor aspect (4:3 unless `aspect=1:1`). `scale=`
is the initial window multiplier. `filter=` is how that picture is sampled
into the window:

| `filter` | what you get |
|---|---|
| `integer` | largest whole-pixel multiple that fits |
| `sharp` | integer pre-scale, then linear (the default) |
| `smooth` | linear only |
| `scanlines`, `soft-scanlines` | those, plus scanline bands |
| `crt`, `crt-curved` | bands, an aperture grille, and (curved) a barrel warp |

F3 / V cycles the filters. Game logic is not tied to the display refresh. The
simulation steps on the original clock: one logic frame is 4×FF33 ticks of the
236.7 Hz timer, **84.5 ms at the loader's speed 5 (about 11.8 fps)**. Drawing
the picture more often does not step the simulation, sample input, or advance
the RNG.

| `frame_rate` | what is drawn |
|---|---|
| `vsync` | once per monitor refresh (the windowed default) |
| a number, 15..360 | that many pictures a second (`60`, `120`, `144`) |
| `original` | one picture per logic step, which is how the port drew before this setting |

`interpolate=on` (the default, except with `frame_rate=original`) lerps the
previous logic step into the current one. The weight is the time since the
last step divided by the step length, clamped to 0..1, and it is thrown away
after the picture. `interpolate=off` still presents at the chosen rate, but
each picture is the settled step. `frame_rate=original` ignores `interpolate`
and reproduces the previous present loop.

What is interpolated, in source pixels: the cavern scroll, the town backdrop
strips (the far strip, the y142 strip at 8 px a step, the y150 strip at 16),
the hero, enemies, projectiles, spells, moving fixtures, and town NPCs. A
screen-shake offset is interpolated the same way if one is supplied. This port
does not have a camera shake; the "shake" in the autopilot is an input choice,
not a picture offset. Sprite frames stay on the current pose. A teleport, a
map or scene change, or a jump of more than three cells snaps to the new
position instead of sliding through the space between.

The indexed frame is still an 8×8 cell grid, so the blitter can only land a
cell on a whole source pixel. The fractional remainder (about half a pixel
either way) is applied when the picture has more than one output pixel per
source pixel:

| layer | movement |
|---|---|
| 1× indexed frame, no upscaler and no HD art | snapped to whole source pixels. An 8 px step becomes a 1 px step, which is as fine as 320×200 can show |
| HD PNG (`hd_note` / `hd_composite`) | the replacement is painted `fraction × hd scale` output pixels off the snapped cell, so a 4× sprite moves in quarter-pixel steps |
| integer upscaler (`scale2x`, `hq2x`, `xbr2`, …) | hero, enemy, shot and NPC sprites are slid on the upscaled grid by the same fraction. Tiles stay on the cell they were snapped to |

The trade-off is the tile scroll. The street and the cavern are one baked
picture of 8×8 cells, with sprites drawn on top, so a fractional scroll of the
tiles cannot be separated from the sprites after the fact. Tiles therefore
move in whole source pixels (or, when a tile PNG replaces them, the PNG is
shifted and a sliver of the snapped underlay can show on the trailing edge).
The y142 and y150 strips are the same kind of baked band: they slide in whole
source pixels, which turns their 8 px and 16 px jumps into 1 px steps. The
existing `smooth=` modes are a separate opt-in (camera, full, soft, hybrid)
and are left alone; `frame_rate` does not turn on `smooth_lock`, which is the
option that really does change the step length.

A headless run (`--screenshot`, `--script`, `make verify`) does not apply
`frame_rate` or `interpolate`, so the indexed framebuffer those checks diff
is unchanged. `--frame-selftest` prints the logic-versus-present rates for a
five-second replay and exits without game files. `--frame-log` prints the same
pair for a real session.

`upscale=` runs first, on the RGB picture, and does not change the simulation:

| `upscale` | scale |
|---|---|
| `none` | off (the default; byte-identical to the previous port) |
| `scale2x`, `scale3x` | AdvMAME Scale2x / Scale3x |
| `hq2x` | an HQ2x-style 2× blend (exact RGB match, 3:1 mixes) |
| `xbr2`, `xbr4` | an xBR-style diagonal rule, once or twice |

Combine them: `upscale=xbr2` and `filter=crt` is a filtered picture with
scanlines. `filter=sharp` or `smooth` fills the window; `filter=integer` snaps
to whole upscaled pixels and letterboxes when the window is not a multiple of
that larger grid.

Headless screenshots honour `--upscale` and `--hd`. `make verify` does not set
either, and the indexed framebuffer it diffs is not filtered.

## Parallax backgrounds

`parallax=on` (the default when the key is absent) draws layers from the HD
folder behind the town panorama and, in a cavern, through empty cells. `off`
keeps the original picture. No folder means nothing changes. The simulation
is not involved: `--frame-selftest` prints a `parallax-on` line with the same
logic hash as `vsync`.

```
hd/parallax/town/<id>/layers.ini
hd/parallax/cave/<id>/layers.ini
```

`<id>` is the map index (`0`..`9`), the file stem (`mrmp`), the place name
(`muralla`), or `default`. A specific folder wins over `default`. Do not use
the shop-table id: Felishika's Castle and Muralla Town are both shop id 1.
Cavern folders use the system-map name (`mp10`, any case). An example is
`docs/parallax/town/default/layers.ini`.

Layers are listed back to front, one `[layer]` each.

| key | meaning |
|---|---|
| `file` | PNG next to the ini. Any width. Drawn at `scale` source-pixels (default 4), so a 4× playfield is 896 px wide |
| `factor` | horizontal scroll relative to the ground. `0` is a fixed sky, `0.5` matches the old far strip (4 px per step), `1` moves with the ground |
| `factor_y` | the same for vertical camera movement. Towns do not scroll vertically |
| `y` | output-pixel offset of this layer inside the window |
| `repeat_x` | `on`/`1` (default) tiles the PNG horizontally. `off`/`0` draws it once |
| `autoscroll` | output pixels per second, added on top of the scroll. Wall-clock only |
| `alpha` | `0` or `1` (or any decimal `0`..`1`) is a fraction of full opacity, so `alpha=1` is fully opaque. Integers `2`..`255` are bytes |
| `blend` | `normal` (default) or `add` |
| `scale` | PNG pixels per source pixel. Default 4 |

A key the port does not know (`name=`, for example) is ignored, with a warning on stderr. A sheet that cannot be read is warned (`[parallax] town muralla: cannot load sky.png`) and left out. A set that loaded prints one line at startup, `[parallax] town muralla: 6 layers`.

The picture is painted at the present scale, which is the HD composite scale
times any integer upscaler. A 4× PNG lines up at HD scale 4. With no HD pack,
`upscale=scale2x` (or `hq2x`, `xbr2`, …) still draws the layers, sampling the
4× PNG at two PNG pixels per output pixel so the world scale stays put. At 1×
with neither, the same sampling runs on the 320×200 frame.

When a town set exists, the original panorama and the far strip are not drawn.
The near strips at y142 and y150 stay on top. Sky holes in the top three tile
rows show the layers. `parallax_sky=on` (the default) also treats town-tile
pixels painted in the original navy sky, RGB (0, 0, 125), as holes, including
the rows below those three, and the window grows to cover them. Sprites drawn
over a tile are not holes. `parallax_sky=off` keeps the navy and the 88-row
window. A cavern set is drawn only where the cell is 0. The wide cavern view
is left on the original picture.

### Backdrop rectangle

Every town uses one window. Outdoor towns (`ympd`: castle, Muralla, Bosque,
Llama, Esco) fill it with a single panorama. Underground towns (`ckpd`:
Satono, Helada, Tumba, Dorado, Pureza) used the top 16 source rows as the far
strip and the next 72 as the ceiling; a replacement covers both.

| | source pixels | 4× output pixels |
|---|---|---|
| origin | (48, 14) | (192, 56) |
| town backdrop | 224 × 88 | 896 × 352 |
| with `parallax_sky` (through y141) | 224 × 128 | 896 × 512 |
| underground split | 224 × 16 far, then 224 × 72 ceiling | 896 × 64, then 896 × 288 |
| near strips, not replaced | y142..157, 224 × 16 | y568..631, 896 × 64 |
| cavern playfield (cell 0) | (48, 14), 224 × 144 | (192, 56), 896 × 576 |

`scroll_col` runs from 0 to `width - 36`. The ground moves 8 source pixels per
column, so a factor-1 layer travels `(width - 36) × 8` source pixels. To avoid
a visible repeat, make it at least `224 + that` source pixels wide (×4 for a
4× PNG). Factor 0 only needs the 224-wide window.

| index | stem | folder name | title | backdrop | width | max scroll | factor-1 travel | 4× layer if it must not repeat |
|---|---|---|---|---|---|---|---|---|
| 0 | cmap | castle | Felishika's Castle | outdoor | 114 | 78 col | 624 px | 3392 px |
| 1 | mrmp | muralla | Muralla Town | outdoor | 215 | 179 col | 1432 px | 6624 px |
| 2 | stmp | satono | Satono Town | underground | 215 | 179 col | 1432 px | 6624 px |
| 3 | bsmp | bosque | Bosque | outdoor | 152 | 116 col | 928 px | 4608 px |
| 4 | hlmp | helada | Helada Town | underground | 227 | 191 col | 1528 px | 7008 px |
| 5 | tmmp | tumba | Tumba Town | underground | 270 | 234 col | 1872 px | 8384 px |
| 6 | drmp | dorado | Dorado Town | underground | 215 | 179 col | 1432 px | 6624 px |
| 7 | llmp | llama | Llama Town | outdoor | 280 | 244 col | 1952 px | 8704 px |
| 8 | prmp | pureza | Pureza Town | underground | 320 | 284 col | 2272 px | 9984 px |
| 9 | esmp | esco | Esco | outdoor | 215 | 179 col | 1432 px | 6624 px |

The 4× width is `(224 + travel) × 4`. A repeating cloud (`repeat_x=on`,
`factor` near 0) can be much shorter. Cavern maps are wider than the 224-wide
window and the map is a 64-row cylinder (512 source pixels tall), so a
factor-1 cavern layer wraps on that period unless it is long enough for the
particular map.

## Gameplay config

`zeliard.ini` is the port's existing settings file
(`$XDG_CONFIG_HOME/zeliard/zeliard.ini`, else `~/.config/zeliard/zeliard.ini`).
Command-line flags override it. A missing key means "the original game".
A headless run (`--screenshot`, `--script`, `make verify`) does not apply the
ini's video or gameplay keys, so a saved `jump_height` cannot move the
harness. Pass `--jump-height` and `--upscale` on the command line there.

The jump is not a velocity arc. While Up is held the hero rises one row per
logic frame, up to `max_rise` rows: **2**, or **4** with the Feruza shoes.
Releasing Up, or hitting that cap, or a solid cell above the head, starts the
fall. The fall is one row per frame. The same cap is what the original copies
into the conveyor kick (`max_rise >> 1`) and what limits how far a jump
refills the ice-slide timer.

| key | meaning |
|---|---|
| `jump_height` | unshod rise cap, 0..64. Unset = 2. Feruza shoes double it (still capped at 64) unless `jump_shoes=0`. |
| `jump_shoes` | `1` (default) shoes double `jump_height`. `0` the cap is absolute. |
| `fall_speed` | rows dropped per logic frame, 1..8. Unset = 1. Horizontal air control still happens once per frame. Knockback is still one row. |
| `jump_couple` | `off` (default), `conveyor`, `ice`, or `both`. |
| `upscale` | see above |
| `frame_rate` | `original`, `vsync` (the windowed default), or a number 15..360. Logic stays on the original clock. See Video mode |
| `interpolate` | `on` (default) lerps between logic steps. `off` shows each step whole. `frame_rate=original` ignores it |
| `parallax` | `on` (default) draws `hd/parallax` layers. `off` keeps the original backdrop. See Parallax backgrounds |
| `parallax_sky` | `on` (default) lets the layers show through navy town-tile sky, down to the near strips. `off` keeps that colour and the 88-row window |
| `hd`, `mods` | folders of replacement PNGs |
| `dir` | game folder, remembered from `--dir` |
| `filter`, `scale`, `fullscreen`, `aspect`, `video` | the port's existing video keys |

`jump_couple=off` is the important default. A taller jump then uses your cap
for the rise only. The conveyor kick stays 1 row (2 with the Feruza shoes) and
the ice refill stays the length of a 2-row (or 4-row) jump. Set `conveyor`,
`ice`, or `both` when you want those systems to follow the new cap.

The same values are `--jump-height`, `--fall-speed`, `--jump-couple` and
`--no-jump-shoes`.

### What the jump tests showed

Synthetic maps, same physics the game runs:

- Caps 1 through 8 rise that many rows, then fall. The unset cap is still 2, and the Feruza shoes still make it 4. With `jump_height=3` the shoes reach 6; `jump_shoes=0` keeps it at 3.
- A solid cell above the head still stops the rise. An 8-row cap under a low ceiling climbs one row and turns around.
- From the usual screen row the camera follows the hero until screen row 6, then the map scrolls. An 8-row jump from row 10 lands the hero on map row 2 with the sprite pinned at screen row 6.
- The map is a **64-row cylinder**. `jump_height=40` does not fall out of the world: open air above the usual floor is only rows 0..12, and row 63 on the other side is solid, so the rise stops at row 0.
- On a rightward conveyor, `jump_height=8` with `jump_couple=off` still stores a kick of 1. With `jump_couple=conveyor` the kick is 4 (`8 >> 1`).
- On cavern-4 ice, the same tall jump refills the slide timer to 3 when decoupled (the vanilla 2-row jump plus its stop frame) and to 9 when `jump_couple=ice`.
- `fall_speed=2` drops two rows on the first falling frame after a hop, and stops on the floor instead of passing through it. Values above 8 are clamped to 8. `fall_rows` is a byte, so a fall that somehow exceeded 255 rows would wrap the crouch-on-landing test; a 64-row map does not do that.
- Very large caps are accepted up to 64. Past the open air they simply bump the ceiling. They do not change doors, ladders, or the frame rate.

## Replacement art

At startup the port looks for PNGs in:

- `--hd DIR`
- `hd=` and `mods=` in the ini
- `<game folder>/hd` and `<game folder>/mods`
- `./hd` and `./mods`

A folder that is missing is ignored. With no PNGs the renderer is untouched.
`make verify` runs from `port/` and does not set `--hd`, so it stays on the
original cells.

Startup only lists the folder and reads each PNG's width, so the scale is
known without decoding the pack. A cell's pixels are read the first time that
cell is drawn. The log line is `[hd] N replacements from … (scale Nx) in M ms`.
Once every file has been drawn, the port writes `hd/.cache.bin` (raw pixels
and the file sizes and modification times). The next launch reads that one
file. Changing or adding a PNG drops the cache. `.cache.bin` stays in the
`hd/` folder and is not part of the source tree.

Export the original cells (locally) so an artist or an upscaler has a starting
point and the right names:

```sh
python3 tools/export_hd.py "$ZELIARD_DATA" ./hd-export
```

Then copy the cells you want to redraw into `hd/` and replace the pixels. Any
multiple of the original size works (16×16, 32×32, …). The picture is scaled
by the largest multiple found, up to 6. Each output pixel samples the PNG, so
a 32×32 replacement of an 8×8 cell keeps the 4× detail instead of collapsing
to one colour per original pixel. A fully transparent texel in a sprite does
not cover the art behind it. Colour 0 on a sprite stays transparent; draw real
transparency in the PNG if you need a different outline.

| file | what it replaces |
|---|---|
| `tiles/mpp1/cell_01.png` … `mpp9`, `mppa`, `mppb` | that cavern bank's cell. `mpp1` is tileset 0; `mppa` and `mppb` are the last two |
| `tiles/dchr/cell_40.png` | the shared decoration cells (index 0x40 and up) |
| `hero/cell_0a.png` | one fman.grp cell drawn with colour table 0. The original recolours these per frame; a PNG is the final colour |
| `hero/flash/cell_0a.png` | the same cell on colour table 3, the hit flash. The table index is matched exactly, so this file is not used for a normal frame. Tables 1 and 2 have no file and keep the original pixels. A hit-flash frame with no flash PNG keeps the original pixels too; it does not show `hero/cell_` |
| `enemy/bank00/cell_03.png` | enemy bank 0 is ENP1, then the boss banks alternate the way `port/gfx.c` lists them (`ENP_RES`) |
| `town/tiles/0/cell_01.png` | 0 cpat, 1 mpat, 2 dpat |
| `town/npc/0/cell_01.png` | 0 mman, 1 cman |
| `town/hero/cell_01.png` | tman.grp |
| `town/strip/0/cell_00.png` … `cell_0d.png` | the y142 near-ground strip, fourteen 8 px slices. Set 1 is the y150 strip. The strip scrolls with the town; a slice the 224 px window would cut stays the original graphic |
| `screen/frame.png` | the stone frame and HUD furniture, ideally 320×200 with a **transparent playfield** |
| `mouth/roka.png` | the cave-mouth backdrop (224×144) |
| `ui/encounter.png` | the boss "!" card |

Cells are drawn in the original order. A sprite in front of a replaced tile
keeps the pixels it actually drew, so the tile does not paint over it. The
message box claims its rectangle for the same reason. The indexed framebuffer
used by the simulation is not modified; the replacement is applied when the
frame is presented.

`docs/remake/` holds before/after pictures of a **synthetic** scene (not game
art) through Scale2x, HQ2x, xBR, the CRT mask, and a hand-drawn stand-in for
one sprite. Regenerate them with:

```sh
cc -std=c11 -O2 -DHAVE_SDL -I/usr/include/SDL2 -o /tmp/demo_filters \
  port/demo_filters.c port/upscale.c port/png.c port/present.c -lSDL2 -lm
/tmp/demo_filters docs/remake
```

## Next phase: sound

The port already plays the original scores: an OPL2 core for the AdLib
drivers, a PC-speaker arrangement, and an SN76496 model for Tandy, selected
with `audio=` (`adlib`, `speaker`, `tandy`). `tools/msd2mid.py` writes MIDI
from the same scores.

A sound replacement that does not touch gameplay would:

1. Keep the music driver's event clock (the 236.7 Hz tick, a frame = 4×speed ticks).
2. Add a sample backend beside the OPL2 one: map each `FF75` effect id in the `SND*` drivers to a WAV, and play it from the same trigger the OPL2 voice uses today (`port/audio.c`).
3. Play the converted MIDI through a SoundFont, or authored OGG loops, started and stopped by the same cues that call `audio_music` now (town entry, cavern entry, boss, tear, ending). The MIDI files are a guide for the arrangement, not a file to ship.
4. Put the samples in something like `mods/sfx/00.wav` with the same "missing file means the original" rule as the PNGs, and a `sfx_pack=` ini key. Default remains the OPL2 (or speaker, or Tandy) driver.

That keeps the original timing and the option to hear the original chips, and
lets a later change swap in recorded effects and a modern score without
another pass over the physics.
