Zeliard remake port @VERSION@ for Windows, 64-bit
=================================================

This is the SDL2 port of Zeliard (the awkto/zeliard-decomp engine) with the
remake options: a zeliard.ini, a higher jump, pixel-art upscalers, and HD
replacement art.  It does NOT include the game.  You need your own copy of
the original DOS files.

Quick start
-----------
1. Unzip this archive.  Leave zeliard.exe, SDL2.dll, zeliard.ini and this
   file in the same folder.
2. Make a folder named zeliard next to zeliard.exe and copy the original
   game files into it (ZELRES1.SAR, ZELRES2.SAR, ZELRES3.SAR, GAME.BIN,
   STDPLY.BIN, and the rest).  Capitalisation does not matter.
3. Double-click zeliard.exe, or from a Command Prompt in that folder:

       zeliard.exe

   To point at the files somewhere else, either uncomment dir= in
   zeliard.ini or run:

       zeliard.exe --dir C:\Games\Zeliard

Settings (zeliard.ini)
----------------------
The zeliard.ini next to zeliard.exe is the one the program reads.  Open it
in Notepad.  Every option is commented out.  The simulation then plays as
the original, and the picture is drawn at the monitor's refresh with motion
between logic steps.  Remove the # in front of a line to turn it on.
frame_rate=original draws one picture per logic step, as the port used to.

  jump_height=4     how many rows a jump rises (original is 2, or 4 with
                    the Feruza shoes, which still double this number)
  fall_speed=1      rows fallen per frame (original is 1)
  jump_couple=off   off leaves conveyor belts and ice alone; conveyor,
                    ice, or both make those follow the taller jump
  upscale=xbr2      none, scale2x, scale3x, hq2x, xbr2, xbr4
  frame_rate=vsync  original, vsync, or a number such as 60, 120 or 144.
                    The logic speed does not change.  original is one
                    picture per logic step
  interpolate=on    on slides sprites between logic steps; off shows each
                    step whole.  Ignored when frame_rate=original
  parallax=on       on (the default) draws hd\parallax layers behind the town
                    and through empty cavern cells.  off keeps the original
                    backdrop.  REMAKE.md has the sizes and an example layers.ini
  parallax_sky=on   on (the default) also shows the layers through navy
                    town-tile sky.  off keeps that colour.  In layers.ini,
                    alpha=1 means fully opaque
  filter=crt        integer, sharp, smooth, scanlines, soft-scanlines,
                    crt, crt-curved
  fullscreen=1      0 window, 1 fullscreen
  dir=...           folder of the original files, if it is not .\zeliard

The program rewrites zeliard.ini when it exits.  The comments go away; the
values you turned on stay.  Command-line flags override the file for that
run.  zeliard.exe --help lists every flag.

Replacement art
---------------
Put PNG replacements in an hd or mods folder next to zeliard.exe.  The
names are in REMAKE.md in the source tree (tiles\mpp1\cell_01.png,
hero\cell_0a.png, and so on).  No folder means the original graphics.

Files in this zip
-----------------
zeliard.exe        the game
SDL2.dll           SDL 2.30.9 (zlib licence, see SDL2-LICENSE.txt)
zeliard.ini        commented settings; edit this
README.txt         this file
LICENSE            MIT licence of the port

There are no original game files in this zip.

Source: https://github.com/ShaniN78/zeliard-decomp
Engine: https://github.com/awkto/zeliard-decomp (MIT)
