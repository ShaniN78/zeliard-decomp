/* config.h — the player's settings file (issue #42): a small key=value ini the
 * front end remembers between runs.
 *
 * The port's defaults are all command-line flags today, so nothing survives a
 * restart: the window scale, the video mode, the display filter, the game
 * folder.  This module is the shell side of that — pure C, no SDL, no engine —
 * so the test binaries can link and unit-test it.  `main.c` resolves the path
 * (SDL_GetPrefPath("awkto","zeliard")/zeliard.ini when SDL is present, else
 * config_default_path()) and owns the policy of *when* to write; the file
 * format itself lives here.
 *
 * Every field carries an "unset" sentinel (-1 for the ints, "" for the
 * strings) so a missing key can be told apart from an explicit value: the
 * command line overrides the config, and the config overrides the built-in
 * defaults, in that order.  Nothing here touches the engine. */
#ifndef ZEL_CONFIG_H
#define ZEL_CONFIG_H
#include <stddef.h>

#define CONFIG_PATH_MAX 1024
#define CONFIG_STR_MAX   32
#define CONFIG_VAL_MAX   64         /* a binding's value: "C, Left Alt, Right Alt, Backspace" */
#define CONFIG_MAX_BIND  48         /* key.<action> / pad.<action> pairs kept */

/* One `key.<action> = <value>` (or `pad.<action> = <value>`) line: the action
 * name and the value text, kept verbatim so the file round-trips.  The port
 * resolves the value into scancodes/controller buttons at run time (input.c);
 * config.c only carries the text, so it stays SDL-free. */
typedef struct ConfigBind {
    char action[CONFIG_STR_MAX];
    char value[CONFIG_VAL_MAX];
} ConfigBind;

typedef struct Config {
    char dir[CONFIG_PATH_MAX];          /* the game folder; "" = unset */
    int  scale;                         /* window scale; -1 = unset */
    int  fullscreen;                    /* 0/1; -1 = unset */
    char video[CONFIG_STR_MAX];         /* --video spelling; "" = unset */
    char filter[CONFIG_STR_MAX];        /* --filter spelling; "" = unset */
    char upscale[CONFIG_STR_MAX];       /* pixel-art upscaler: none/scale2x/scale3x/hq2x/xbr2/xbr4; "" = unset */
    int  frame_rate_mode;               /* 0 original, 1 vsync, 2 a number in frame_rate_hz; -1 = unset (windowed default is vsync) */
    int  frame_rate_hz;                 /* when frame_rate_mode is a number, 15..360 */
    int  interpolate;                   /* 1 = lerp between logic steps; 0 = draw the settled step; -1 = unset (on, unless frame_rate=original) */
    int  parallax;                      /* 1 = draw hd/parallax layers when a set exists; 0 = keep the original backdrop; -1 = unset (on) */
    int  extra_content;                 /* 1 = extra spells and weapons; 0 = the original set; -1 = unset (on in a window) */
    int  extra_monsters;                /* 1 = tactical archetypes and elites; 0 = original encounters; -1 = unset (off) */
    int  elemental_status;              /* 1 = burn/freeze/shock/poison; 0 = off; -1 = unset (off) */
    int  remake_difficulty;             /* 1 = harder cadence, elites and bosses; 0 = off; -1 = unset (off) */
    int  parallax_sky;                  /* 1 = navy town-tile sky is a hole for the layers; 0 = keep that colour; -1 = unset (on) */
    int  jump_height;                   /* unshod rise cap in rows, 0..64; -1 = the original 2 (4 with Feruza shoes) */
    int  fall_speed;                    /* rows of fall per frame, 1..8; -1 = the original 1 */
    int  jump_shoes;                    /* 1 = Feruza shoes still double jump_height; 0 = the cap is absolute; -1 = unset (on) */
    int  jump_couple;                   /* 0 off, 1 conveyor, 2 ice, 3 both; -1 = unset (off: belts and ice stay vanilla) */
    char hd[CONFIG_PATH_MAX];           /* folder of replacement PNGs; "" = unset */
    char mods[CONFIG_PATH_MAX];         /* a second replacement folder; "" = unset */
    int  zoom;                          /* Z state: 0 off / normal, 1 cropped, 2 zoom-out 1, 3 zoom-out 2 (the last two in the wide view, #126); -1 = unset */
    int  smooth;                        /* T state (smooth scrolling, #127, #138, #161): the mode 0..4 (off, camera, full, soft, hybrid); -1 = unset */
    int  smooth_lock;                   /* #161 "Lock step to display" (each step a whole number of refreshes): 0/1; -1 = unset (off) */
    int  wide;                          /* W state (the 16:10 cavern view, #126): 0/1; -1 = unset */
    int  fast_talk;                     /* #148 fast shops and talk (text typed 3x as fast #155, waits faster; pacing only): 0/1; -1 = unset (off) */
    int  fix_feather;                   /* #150 fix: the Kioku Feather goes to the last sage, not Muralla: 0/1; -1 = unset (off) */
    int  split_step;                    /* split step (#143: a step in two pictures): 0 off, 1 sprites (#143, the old on), 2 wipe (#161); -1 = unset (sprites in the native builds, #145) */
    int  modern_ui;                     /* Modern UI (#152): 0/1; -1 = unset (on on Android, off elsewhere) */
    int  modern_controls;               /* Modern controls (#154: JUMP its own button, Xbox-style face buttons): 0/1; -1 = unset (on on Android, off elsewhere) */
    int  legend_hide;                   /* #149 the legend hides what has not been reached: 0/1; -1 = unset (on) */
    int  hud_exp;                       /* EXP chip on the HUD: 0/1; -1 = unset (off) */
    int  character_page;                /* Tab character page: 0/1; -1 = unset (off) */
    int  town_bounties;                 /* bounty board: 0/1; -1 = unset (off). See docs/BOUNTY_QUESTS.md */
    int  cave_puzzles;                  /* full-screen cave shrines: 0/1; -1 = unset (off) */
    /* Action combat (docs/ACTION_COMBAT.md).  -1 = unset, which is off.
     * action_combat is the master switch.  The five overrides follow it when
     * unset and replace it when set.  Headless runs ignore all of them. */
    int  action_combat;
    int  action_stamina;                /* ini: stamina */
    int  action_dodge;                  /* ini: dodge_roll */
    int  action_parry;                  /* ini: shield_parry */
    int  action_styles;                 /* ini: attack_styles */
    int  action_crouch;                 /* ini: crouch_upgrade */
    int  rpg_skills;                    /* attributes and the skill tree: 0/1; -1 = unset (off) */
    int  rpg_charms;                    /* charm slots, monster drops, town crafting: 0/1; -1 = unset (off) */
    int  speed;                         /* the game speed, FF33 1..10 as --speed (F9 digit = 10 - speed); -1 = unset (loader FF33 5, 84.5 ms) */
    char aspect[CONFIG_STR_MAX];        /* 4:3 / 1:1; "" = unset */
    int  music;                         /* F1 state; -1 = unset, 0 = off, 1 = on */
    char music_engine[CONFIG_STR_MAX]; /* opl / midi / midi-native; "" = unset (auto) */
    char music_soundfont[CONFIG_PATH_MAX]; /* path to a .sf2; "" = search the usual names */
    char music_map[CONFIG_PATH_MAX];    /* GM override table; "" = built-in MT-32 map */
    int  sfx;                           /* F2 state; -1 = unset */
    int  speaker;                       /* 1 = PC speaker, 0 = AdLib; -1 = unset (older files; `audio` wins) */
    char audio[CONFIG_STR_MAX];         /* sound back end: adlib / speaker / tandy; "" = unset */
    int  volume;                        /* carried if present; -1 = unset */
    char touch[CONFIG_STR_MAX];         /* touch: the on-screen controls' mode, auto / on / off (#139 menu; --touch); "" = unset */
    int  touch_size;                    /* touch.size, percent of the default; -1 = unset (#54) */
    int  touch_opacity;                 /* touch.opacity, percent; -1 = unset (#54) */
    int  touch_haptics;                 /* touch.haptics: vibrate on a control press (Android), 0/1; -1 = unset (on) (#139) */
    int  touch_height;                  /* touch.height: the stick and buttons' height, 0..4 (lowest low middle high highest); -1 = unset (middle) (#157) */
    int  touch_pills;                   /* touch.pills: the modern pill row, 0 top 1 bottom; -1 = unset (top) (#160) */
    int  touch_speed_strip;             /* touch.speed_strip: the - SPEED n + strip on screen (Modern UI), 0/1; -1 = unset (hidden) (#154) */
    char orientation[CONFIG_STR_MAX];   /* orientation: portrait / landscape (Android; the phone default is portrait); "" = unset (#139) */
    /* #42 step 2: key remapping.  `key.<action>` and `pad.<action>` are kept in
     * the order they were read; a later line for the same action replaces the
     * value in place.  n_key/n_pad are the counts. */
    /* #55: save sync.  `sync` turns the (step 2) lifecycle hooks on; the --sync
     * tool runs work regardless.  The key falls back to the sync-key file. */
    int  sync;                          /* 0/1; -1 = unset */
    char sync_base[256];                /* server URL; "" = unset */
    char sync_key[64];                  /* ABCD-EFGH; "" = unset */
    char sync_token[128];               /* optional bearer token; "" = unset */
    ConfigBind key[CONFIG_MAX_BIND]; int n_key;
    ConfigBind pad[CONFIG_MAX_BIND]; int n_pad;
    char path[CONFIG_PATH_MAX];         /* the ini's own location (load/save) */
} Config;

/* Zero `c` and set every "unset" sentinel. */
void config_init(Config *c);

/* Parse `text` as the ini body; returns the number of keys recognised.  Blank
 * lines, `#`/`;` comments, lines without `=` and unknown keys are ignored, and
 * an unparseable value leaves its field unset (config_set returns 0). */
int  config_parse(Config *c, const char *text);

/* Apply one key/value pair.  Returns 1 when the key was known and the value
 * accepted, 0 otherwise (unknown key or a bad value). */
int  config_set(Config *c, const char *key, const char *val);

/* Serialise the set fields of `c` to `out` (a NUL-terminated ini body). */
void config_render(const Config *c, char *out, size_t n);

/* Load `path` into `c` (which is init'd here).  A missing file is not an
 * error: it returns 0 with everything unset.  -1 only on a real read error. */
int  config_load(Config *c, const char *path);

/* Write `c` to c->path atomically: a sibling `.tmp` file, then rename.  Creates
 * the parent directory if needed.  An existing file is edited in place: every
 * comment, blank line, section and unknown key stays, and only a key whose
 * value actually changed is rewritten on that same line.  A key the game is
 * setting for the first time is appended.  Returns 0 on success. */
int  config_save(const Config *c);

/* The no-SDL fallback path: $XDG_CONFIG_HOME/zeliard/zeliard.ini, else
 * $HOME/.config/zeliard/zeliard.ini, else `zeliard.ini` next to argv0. */
void config_default_path(char *out, size_t n, const char *argv0);

/* If `<exe_dir>/zeliard.ini` exists, copy that path to `out` and return 1.
 * A shipped Windows zip drops the sample ini next to zeliard.exe; that file
 * wins over the AppData copy so editing the unzipped ini is what the program
 * reads.  Returns 0 when the file is not there. */
int config_ini_beside(char *out, size_t n, const char *exe_dir);

#endif
