/* config.c — the player's settings file (issue #42).  See config.h. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "config.h"
#include "interp.h"

static const char *const TOUCH_HEIGHT_NAMES[5] = { "lowest", "low", "middle", "high", "highest" };   /* touch.h TOUCH_HEIGHT_* */

#ifdef _WIN32
#include <direct.h>
#define CFG_MKDIR(d) _mkdir(d)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define CFG_MKDIR(d) mkdir((d), 0777)
#endif

void config_init(Config *c)
{
    memset(c, 0, sizeof *c);
    c->scale = c->fullscreen = c->zoom = c->smooth = c->wide = c->music = c->sfx = -1;
    c->split_step = -1;
    c->smooth_lock = -1;
    c->fix_feather = -1;
    c->fast_talk = -1;
    c->legend_hide = -1;
    c->hud_exp = c->character_page = c->town_bounties = c->cave_puzzles = c->rpg_skills = c->rpg_charms = -1;
    c->action_combat = c->action_stamina = c->action_dodge = -1;
    c->action_parry = c->action_styles = c->action_crouch = -1;
    c->speed = c->modern_ui = c->modern_controls = -1;
    c->speaker = c->volume = -1;
    c->touch_size = c->touch_opacity = c->touch_haptics = c->touch_speed_strip = c->touch_height = -1;
    c->touch_pills = -1;
    c->sync = -1;
    c->jump_height = c->fall_speed = c->jump_shoes = c->jump_couple = -1;
    c->frame_rate_mode = c->interpolate = c->parallax = c->parallax_sky = c->extra_content = -1;
    c->extra_monsters = c->elemental_status = c->remake_difficulty = -1;
}

/* --------------------------------------------------------------- parsing */
static char *trim(char *s)
{
    while (*s == ' ' || *s == '\t' || *s == '\r') s++;
    char *e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r')) *--e = 0;
    return s;
}

/* 1/0, on/off, true/false, yes/no (either case).  Returns 1 when recognised. */
static int parse_bool(const char *v, int *out)
{
    if (!strcmp(v, "1") || !strcmp(v, "on")  || !strcmp(v, "true")  || !strcmp(v, "yes")) { *out = 1; return 1; }
    if (!strcmp(v, "0") || !strcmp(v, "off") || !strcmp(v, "false") || !strcmp(v, "no"))  { *out = 0; return 1; }
    return 0;
}

static int parse_int(const char *v, int *out)
{
    char *e;
    long n = strtol(v, &e, 10);
    if (e == v || *e) return 0;
    *out = (int)n;
    return 1;
}

static void copy_str(char *dst, size_t n, const char *src)
{
    snprintf(dst, n, "%s", src);
}

/* key.<action> / pad.<action>: keep the action and the raw value text.  A
 * repeated action replaces its value in place (so the last line wins, as a
 * hand-edited ini would expect); new actions append while there is room. */
static int bind_set(ConfigBind *list, int *n, const char *action, const char *val)
{
    if (!*action || !*val) return 0;
    for (int i = 0; i < *n; i++)
        if (!strcmp(list[i].action, action)) { copy_str(list[i].value, sizeof list[i].value, val); return 1; }
    if (*n >= CONFIG_MAX_BIND) return 0;
    copy_str(list[*n].action, sizeof list[*n].action, action);
    copy_str(list[*n].value, sizeof list[*n].value, val);
    (*n)++;
    return 1;
}

int config_set(Config *c, const char *key, const char *val)
{
    if (!strncmp(key, "key.", 4))       return bind_set(c->key, &c->n_key, key + 4, val);
    if (!strncmp(key, "pad.", 4))       return bind_set(c->pad, &c->n_pad, key + 4, val);
    if (!strcmp(key, "dir"))            { copy_str(c->dir, sizeof c->dir, val); return 1; }
    if (!strcmp(key, "scale"))          { int v; if (!parse_int(val, &v)) return 0; c->scale = v; return 1; }
    if (!strcmp(key, "fullscreen"))     { int v; if (!parse_bool(val, &v)) return 0; c->fullscreen = v; return 1; }
    if (!strcmp(key, "zoom"))           { int v; if (!parse_int(val, &v)) { if (!parse_bool(val, &v)) return 0; } else if (v < 0 || v > 3) return 0; c->zoom = v; return 1; }   /* a level 0..3 (render.h ZOOM_*), or on / off */
    if (!strcmp(key, "smooth"))         { int v; if (!parse_int(val, &v)) { if (!parse_bool(val, &v)) return 0; } else if (v < 0 || v > 4) return 0; c->smooth = v; return 1; }   /* a mode 0..4 (smooth.h SMOOTH_*: off, camera, full, soft, hybrid), or on (= camera) / off */
    if (!strcmp(key, "smooth_lock"))    { int v; if (!parse_bool(val, &v)) return 0; c->smooth_lock = v; return 1; }   /* #161 */
    if (!strcmp(key, "wide"))           { int v; if (!parse_bool(val, &v)) return 0; c->wide = v; return 1; }
    if (!strcmp(key, "split_step"))     { int v; if (!parse_int(val, &v)) { if (!strcmp(val, "sprites")) v = 1; else if (!strcmp(val, "wipe")) v = 2; else if (!parse_bool(val, &v)) return 0; } else if (v < 0 || v > 2) return 0; c->split_step = v; return 1; }   /* 0 off, 1 sprites, 2 wipe (#161), or on (= sprites) / off */
    if (!strcmp(key, "fix_feather"))    { int v; if (!parse_bool(val, &v)) return 0; c->fix_feather = v; return 1; }
    if (!strcmp(key, "fast_talk"))      { int v; if (!parse_bool(val, &v)) return 0; c->fast_talk = v; return 1; }
    if (!strcmp(key, "legend_hide"))    { int v; if (!parse_bool(val, &v)) return 0; c->legend_hide = v; return 1; }   /* #149 */
    if (!strcmp(key, "hud_exp"))        { int v; if (!parse_bool(val, &v)) return 0; c->hud_exp = v; return 1; }
    if (!strcmp(key, "character_page")) { int v; if (!parse_bool(val, &v)) return 0; c->character_page = v; return 1; }
    if (!strcmp(key, "town_bounties"))  { int v; if (!parse_bool(val, &v)) return 0; c->town_bounties = v; return 1; }
    if (!strcmp(key, "cave_puzzles"))   { int v; if (!parse_bool(val, &v)) return 0; c->cave_puzzles = v; return 1; }
    if (!strcmp(key, "action_combat"))  { int v; if (!parse_bool(val, &v)) return 0; c->action_combat = v; return 1; }
    if (!strcmp(key, "stamina"))        { int v; if (!parse_bool(val, &v)) return 0; c->action_stamina = v; return 1; }
    if (!strcmp(key, "dodge_roll"))     { int v; if (!parse_bool(val, &v)) return 0; c->action_dodge = v; return 1; }
    if (!strcmp(key, "shield_parry"))   { int v; if (!parse_bool(val, &v)) return 0; c->action_parry = v; return 1; }
    if (!strcmp(key, "attack_styles"))  { int v; if (!parse_bool(val, &v)) return 0; c->action_styles = v; return 1; }
    if (!strcmp(key, "crouch_upgrade")) { int v; if (!parse_bool(val, &v)) return 0; c->action_crouch = v; return 1; }
    if (!strcmp(key, "rpg_skills"))     { int v; if (!parse_bool(val, &v)) return 0; c->rpg_skills = v; return 1; }
    if (!strcmp(key, "rpg_charms"))     { int v; if (!parse_bool(val, &v)) return 0; c->rpg_charms = v; return 1; }
    if (!strcmp(key, "modern_ui"))      { int v; if (!parse_bool(val, &v)) return 0; c->modern_ui = v; return 1; }
    if (!strcmp(key, "modern_controls")) { int v; if (!parse_bool(val, &v)) return 0; c->modern_controls = v; return 1; }   /* #154 */
    if (!strcmp(key, "speed"))          { int v; if (!parse_int(val, &v) || v < 1 || v > 10) return 0; c->speed = v; return 1; }   /* FF33, as --speed (#145) */
    if (!strcmp(key, "video"))          { copy_str(c->video, sizeof c->video, val); return 1; }
    if (!strcmp(key, "filter"))         { copy_str(c->filter, sizeof c->filter, val); return 1; }
    if (!strcmp(key, "upscale"))        { copy_str(c->upscale, sizeof c->upscale, val); return 1; }
    if (!strcmp(key, "jump_height"))    { int v; if (!parse_int(val, &v) || v < 0 || v > 64) return 0; c->jump_height = v; return 1; }
    if (!strcmp(key, "fall_speed"))     { int v; if (!parse_int(val, &v) || v < 1 || v > 8) return 0; c->fall_speed = v; return 1; }
    if (!strcmp(key, "jump_shoes"))     { int v; if (!parse_bool(val, &v)) return 0; c->jump_shoes = v; return 1; }
    if (!strcmp(key, "jump_couple"))    {
        if (!strcmp(val, "off") || !strcmp(val, "none")) { c->jump_couple = 0; return 1; }
        if (!strcmp(val, "conveyor")) { c->jump_couple = 1; return 1; }
        if (!strcmp(val, "ice")) { c->jump_couple = 2; return 1; }
        if (!strcmp(val, "both")) { c->jump_couple = 3; return 1; }
        return 0;
    }
    if (!strcmp(key, "frame_rate")) {
        int mode = 0, hz = 0;
        if (!frame_rate_parse(val, &mode, &hz)) return 0;
        c->frame_rate_mode = mode;
        c->frame_rate_hz = hz;
        return 1;
    }
    if (!strcmp(key, "interpolate"))    { int v; if (!parse_bool(val, &v)) return 0; c->interpolate = v; return 1; }
    if (!strcmp(key, "parallax"))       { int v; if (!parse_bool(val, &v)) return 0; c->parallax = v; return 1; }
    if (!strcmp(key, "extra_content"))  { int v; if (!parse_bool(val, &v)) return 0; c->extra_content = v; return 1; }
    if (!strcmp(key, "extra_monsters")) { int v; if (!parse_bool(val, &v)) return 0; c->extra_monsters = v; return 1; }
    if (!strcmp(key, "elemental_status")) { int v; if (!parse_bool(val, &v)) return 0; c->elemental_status = v; return 1; }
    if (!strcmp(key, "remake_difficulty")) { int v; if (!parse_bool(val, &v)) return 0; c->remake_difficulty = v; return 1; }
    if (!strcmp(key, "parallax_sky"))   { int v; if (!parse_bool(val, &v)) return 0; c->parallax_sky = v; return 1; }
    if (!strcmp(key, "hd"))             { copy_str(c->hd, sizeof c->hd, val); return 1; }
    if (!strcmp(key, "mods"))           { copy_str(c->mods, sizeof c->mods, val); return 1; }
    if (!strcmp(key, "aspect"))         { copy_str(c->aspect, sizeof c->aspect, val); return 1; }
    if (!strcmp(key, "music") || !strcmp(key, "music_engine")) {
        if (!strcmp(val, "opl") || !strcmp(val, "midi") || !strcmp(val, "midi-native")) {
            copy_str(c->music_engine, sizeof c->music_engine, val); return 1;
        }
        if (!strcmp(key, "music_engine")) return 0;
        int v; if (!parse_bool(val, &v)) return 0; c->music = v; return 1;
    }
    if (!strcmp(key, "music_soundfont")) { copy_str(c->music_soundfont, sizeof c->music_soundfont, val); return 1; }
    if (!strcmp(key, "music_map"))      { copy_str(c->music_map, sizeof c->music_map, val); return 1; }
    if (!strcmp(key, "sfx"))            { int v; if (!parse_bool(val, &v)) return 0; c->sfx = v; return 1; }
    if (!strcmp(key, "audio"))          { copy_str(c->audio, sizeof c->audio, val); return 1; }
    if (!strcmp(key, "speaker"))        { int v; if (!parse_bool(val, &v)) return 0; c->speaker = v; return 1; }
    if (!strcmp(key, "volume"))         { int v; if (!parse_int(val, &v)) return 0; c->volume = v; return 1; }
    if (!strcmp(key, "touch"))          { if (strcmp(val, "auto") && strcmp(val, "on") && strcmp(val, "off")) return 0; copy_str(c->touch, sizeof c->touch, val); return 1; }
    if (!strcmp(key, "touch.size"))     { int v; if (!parse_int(val, &v)) return 0; c->touch_size = v; return 1; }
    if (!strcmp(key, "touch.opacity"))  { int v; if (!parse_int(val, &v)) return 0; c->touch_opacity = v; return 1; }
    if (!strcmp(key, "touch.haptics"))  { int v; if (!parse_bool(val, &v)) return 0; c->touch_haptics = v; return 1; }
    if (!strcmp(key, "touch.height"))   {   /* #157: a name, or its digit */
        for (int i = 0; i < 5; i++)
            if (!strcmp(val, TOUCH_HEIGHT_NAMES[i]) || (val[0] == '0' + i && !val[1])) { c->touch_height = i; return 1; }
        return 0;
    }
    if (!strcmp(key, "touch.pills"))    {   /* #160: the modern pill row at the top of the controls or the bottom */
        if (!strcmp(val, "top")) { c->touch_pills = 0; return 1; }
        if (!strcmp(val, "bottom")) { c->touch_pills = 1; return 1; }
        return 0;
    }
    if (!strcmp(key, "touch.speed_strip")) { int v; if (!parse_bool(val, &v)) return 0; c->touch_speed_strip = v; return 1; }   /* #154 */
    if (!strcmp(key, "orientation"))    { if (strcmp(val, "portrait") && strcmp(val, "landscape")) return 0; copy_str(c->orientation, sizeof c->orientation, val); return 1; }
    if (!strcmp(key, "sync"))           { int v; if (!parse_bool(val, &v)) return 0; c->sync = v; return 1; }
    if (!strcmp(key, "sync_base"))      { copy_str(c->sync_base, sizeof c->sync_base, val); return 1; }
    if (!strcmp(key, "sync_key"))       { copy_str(c->sync_key, sizeof c->sync_key, val); return 1; }
    if (!strcmp(key, "sync_token"))     { copy_str(c->sync_token, sizeof c->sync_token, val); return 1; }
    return 0;
}

int config_parse(Config *c, const char *text)
{
    int n = 0;
    char line[CONFIG_PATH_MAX + CONFIG_STR_MAX + 8];
    const char *p = text;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t raw = eol ? (size_t)(eol - p) : strlen(p);
        size_t len = raw < sizeof line ? raw : sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        p = eol ? eol + 1 : p + raw;

        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;                      /* a bad line: no key=value */
        *eq = 0;
        char *key = trim(s);
        char *val = trim(eq + 1);
        if (*key && config_set(c, key, val)) n++;
    }
    return n;
}

void config_render(const Config *c, char *out, size_t n)
{
    size_t o = 0;
    /* snprintf into a growing window; a short buffer just truncates cleanly */
    #define EMIT(...) do { \
        if (o < n) { int _w = snprintf(out + o, n - o, __VA_ARGS__); \
                     if (_w > 0) o += (size_t)_w; } } while (0)
    EMIT("# zeliard.ini - the Zeliard port's settings (issue #42)\n");
    EMIT("# Written by the port on exit; command-line flags override it.\n");
    if (c->dir[0])      EMIT("dir=%s\n", c->dir);
    if (c->scale >= 0)  EMIT("scale=%d\n", c->scale);
    if (c->fullscreen >= 0) EMIT("fullscreen=%d\n", c->fullscreen);
    if (c->zoom >= 0)   EMIT("zoom=%d\n", c->zoom);
    if (c->smooth >= 0) EMIT("smooth=%d\n", c->smooth);
    if (c->wide >= 0) EMIT("wide=%d\n", c->wide);
    if (c->split_step >= 0) EMIT("split_step=%d\n", c->split_step);
    if (c->smooth_lock >= 0) EMIT("smooth_lock=%d\n", c->smooth_lock);
    if (c->fix_feather >= 0) EMIT("fix_feather=%d\n", c->fix_feather);
    if (c->fast_talk >= 0) EMIT("fast_talk=%d\n", c->fast_talk);
    if (c->modern_ui >= 0) EMIT("modern_ui=%d\n", c->modern_ui);
    if (c->modern_controls >= 0) EMIT("modern_controls=%d\n", c->modern_controls);
    if (c->legend_hide >= 0) EMIT("legend_hide=%d\n", c->legend_hide);
    if (c->hud_exp >= 0) EMIT("hud_exp=%s\n", c->hud_exp ? "on" : "off");
    if (c->character_page >= 0) EMIT("character_page=%s\n", c->character_page ? "on" : "off");
    if (c->town_bounties >= 0) EMIT("town_bounties=%s\n", c->town_bounties ? "on" : "off");
    if (c->cave_puzzles >= 0) EMIT("cave_puzzles=%s\n", c->cave_puzzles ? "on" : "off");
    if (c->action_combat >= 0) EMIT("action_combat=%s\n", c->action_combat ? "on" : "off");
    if (c->action_stamina >= 0) EMIT("stamina=%s\n", c->action_stamina ? "on" : "off");
    if (c->action_dodge >= 0) EMIT("dodge_roll=%s\n", c->action_dodge ? "on" : "off");
    if (c->action_parry >= 0) EMIT("shield_parry=%s\n", c->action_parry ? "on" : "off");
    if (c->action_styles >= 0) EMIT("attack_styles=%s\n", c->action_styles ? "on" : "off");
    if (c->action_crouch >= 0) EMIT("crouch_upgrade=%s\n", c->action_crouch ? "on" : "off");
    if (c->rpg_skills >= 0) EMIT("rpg_skills=%s\n", c->rpg_skills ? "on" : "off");
    if (c->rpg_charms >= 0) EMIT("rpg_charms=%s\n", c->rpg_charms ? "on" : "off");
    if (c->speed >= 1)  EMIT("speed=%d\n", c->speed);
    if (c->video[0])    EMIT("video=%s\n", c->video);
    if (c->filter[0])   EMIT("filter=%s\n", c->filter);
    if (c->upscale[0])  EMIT("upscale=%s\n", c->upscale);
    if (c->frame_rate_mode >= 0) EMIT("frame_rate=%s\n", frame_rate_spell(c->frame_rate_mode, c->frame_rate_hz));
    if (c->interpolate >= 0) EMIT("interpolate=%s\n", c->interpolate ? "on" : "off");
    if (c->parallax >= 0) EMIT("parallax=%s\n", c->parallax ? "on" : "off");
    if (c->extra_content >= 0) EMIT("extra_content=%s\n", c->extra_content ? "on" : "off");
    if (c->extra_monsters >= 0) EMIT("extra_monsters=%s\n", c->extra_monsters ? "on" : "off");
    if (c->elemental_status >= 0) EMIT("elemental_status=%s\n", c->elemental_status ? "on" : "off");
    if (c->remake_difficulty >= 0) EMIT("remake_difficulty=%s\n", c->remake_difficulty ? "on" : "off");
    if (c->parallax_sky >= 0) EMIT("parallax_sky=%s\n", c->parallax_sky ? "on" : "off");
    if (c->jump_height >= 0) EMIT("jump_height=%d\n", c->jump_height);
    if (c->fall_speed >= 1)  EMIT("fall_speed=%d\n", c->fall_speed);
    if (c->jump_shoes >= 0)  EMIT("jump_shoes=%d\n", c->jump_shoes);
    if (c->jump_couple >= 0) EMIT("jump_couple=%s\n",
        c->jump_couple == 1 ? "conveyor" : c->jump_couple == 2 ? "ice" : c->jump_couple == 3 ? "both" : "off");
    if (c->hd[0])       EMIT("hd=%s\n", c->hd);
    if (c->mods[0])     EMIT("mods=%s\n", c->mods);
    if (c->aspect[0])   EMIT("aspect=%s\n", c->aspect);
    if (c->music >= 0)  EMIT("music=%d\n", c->music);
    else if (c->music_engine[0]) EMIT("music=%s\n", c->music_engine);
    if (c->music >= 0 && c->music_engine[0]) EMIT("music_engine=%s\n", c->music_engine);
    if (c->music_soundfont[0]) EMIT("music_soundfont=%s\n", c->music_soundfont);
    if (c->music_map[0]) EMIT("music_map=%s\n", c->music_map);
    if (c->sfx >= 0)    EMIT("sfx=%d\n", c->sfx);
    if (c->speaker >= 0) EMIT("speaker=%d\n", c->speaker);
    if (c->audio[0])    EMIT("audio=%s\n", c->audio);
    if (c->volume >= 0) EMIT("volume=%d\n", c->volume);
    if (c->touch[0])           EMIT("touch=%s\n", c->touch);
    if (c->touch_size >= 0)    EMIT("touch.size=%d\n", c->touch_size);
    if (c->touch_opacity >= 0) EMIT("touch.opacity=%d\n", c->touch_opacity);
    if (c->touch_haptics >= 0) EMIT("touch.haptics=%d\n", c->touch_haptics);
    if (c->touch_height >= 0 && c->touch_height < 5) EMIT("touch.height=%s\n", TOUCH_HEIGHT_NAMES[c->touch_height]);
    if (c->touch_pills == 0 || c->touch_pills == 1) EMIT("touch.pills=%s\n", c->touch_pills ? "bottom" : "top");
    if (c->touch_speed_strip >= 0) EMIT("touch.speed_strip=%d\n", c->touch_speed_strip);
    if (c->orientation[0])     EMIT("orientation=%s\n", c->orientation);
    if (c->sync >= 0)   EMIT("sync=%d\n", c->sync);
    if (c->sync_base[0])  EMIT("sync_base=%s\n", c->sync_base);
    if (c->sync_key[0])   EMIT("sync_key=%s\n", c->sync_key);
    if (c->sync_token[0]) EMIT("sync_token=%s\n", c->sync_token);
    for (int i = 0; i < c->n_key; i++) EMIT("key.%s=%s\n", c->key[i].action, c->key[i].value);
    for (int i = 0; i < c->n_pad; i++) EMIT("pad.%s=%s\n", c->pad[i].action, c->pad[i].value);
    #undef EMIT
    if (n) out[o < n ? o : n - 1] = 0;
}

/* ------------------------------------------------------------------- I/O */
int config_load(Config *c, const char *path)
{
    config_init(c);
    copy_str(c->path, sizeof c->path, path);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;                           /* absent is fine: defaults */
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    long sz = ftell(f);
    if (sz < 0) { fclose(f); return -1; }
    if (fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    /* The whole file. A fixed 8KB read used to stop before keys the player
     * had appended after the Windows template's comment block. */
    if (sz > 1024 * 1024) {
        fprintf(stderr, "[config] %s is %ld bytes; reading the first 1MB\n", path, sz);
        sz = 1024 * 1024;
    }
    char *text = (char *)malloc((size_t)sz + 1);
    if (!text) { fclose(f); return -1; }
    size_t n = fread(text, 1, (size_t)sz, f);
    fclose(f);
    text[n] = 0;
    config_parse(c, text);
    free(text);
    return 0;
}

/* mkdir -p for the ini's parent directory (SDL_GetPrefPath already made its
 * own; the fallback path needs this). */
static void make_parents(const char *path)
{
    char tmp[CONFIG_PATH_MAX];
    copy_str(tmp, sizeof tmp, path);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char save = *p;
            *p = 0;
            CFG_MKDIR(tmp);
            *p = save;
        }
    }
}

static int write_atomic(const char *path, const char *text, size_t n)
{
    char tmp[CONFIG_PATH_MAX + 8];
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return -1;
    if (fwrite(text, 1, n, f) != n) { fclose(f); remove(tmp); return -1; }
    if (fclose(f) != 0) { remove(tmp); return -1; }
#ifdef _WIN32
    remove(path);                               /* Windows rename won't replace */
#endif
    if (rename(tmp, path) != 0) { remove(tmp); return -1; }
    return 0;
}

#define WANT_MAX 160
typedef struct { char key[96]; char val[CONFIG_PATH_MAX]; int seen; } Want;

static int collect_wants(const char *text, Want *w, int max)
{
    int n = 0;
    const char *p = text;
    while (*p && n < max) {
        const char *eol = strchr(p, '\n');
        size_t raw = eol ? (size_t)(eol - p) : strlen(p);
        char line[CONFIG_PATH_MAX + 128];
        size_t len = raw < sizeof line ? raw : sizeof line - 1;
        memcpy(line, p, len);
        line[len] = 0;
        if (len && line[len - 1] == '\r') line[--len] = 0;
        p = eol ? eol + 1 : p + raw;
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') continue;
        char *eq = strchr(s, '=');
        if (!eq) continue;
        *eq = 0;
        char *key = trim(s);
        char *val = trim(eq + 1);
        if (!*key || strlen(key) >= sizeof w->key || strlen(val) >= sizeof w->val) continue;
        copy_str(w[n].key, sizeof w[n].key, key);
        copy_str(w[n].val, sizeof w[n].val, val);
        w[n].seen = 0;
        n++;
    }
    return n;
}

/* 1 when `file_val` and `want_val` set the same field.  `off` and `0` match. */
static int same_value(const char *key, const char *file_val, const char *want_val)
{
    Config a, b;
    config_init(&a);
    config_init(&b);
    if (!config_set(&a, key, file_val) || !config_set(&b, key, want_val)) return 0;
    return memcmp(&a, &b, sizeof a) == 0;
}

static int find_want(Want *w, int n, const char *key)
{
    for (int i = 0; i < n; i++) if (!strcmp(w[i].key, key)) return i;
    return -1;
}

/* Live `key = value` line.  *v0..*v1 is the value inside `line` (not a copy). */
static int line_assign(char *line, char *key, size_t kn, char **v0, char **v1)
{
    char *s = line;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s || *s == '#' || *s == ';') return 0;
    char *eq = strchr(s, '=');
    if (!eq) return 0;
    char *ke = eq;
    while (ke > s && (ke[-1] == ' ' || ke[-1] == '\t')) ke--;
    size_t kl = (size_t)(ke - s);
    if (!kl || kl >= kn) return 0;
    memcpy(key, s, kl);
    key[kl] = 0;
    char *vs = eq + 1;
    while (*vs == ' ' || *vs == '\t') vs++;
    char *ve = vs + strlen(vs);
    while (ve > vs && (ve[-1] == ' ' || ve[-1] == '\t' || ve[-1] == '\r')) ve--;
    for (char *p = vs; p < ve; p++) {
        if ((p == vs || p[-1] == ' ' || p[-1] == '\t') && (*p == '#' || *p == ';')) {
            ve = p;
            while (ve > vs && (ve[-1] == ' ' || ve[-1] == '\t')) ve--;
            break;
        }
    }
    *v0 = vs;
    *v1 = ve;
    return 1;
}

/* Keep the existing text.  Rewrite a value only when it no longer matches
 * what the game would save, and append a key only when the file never had it. */
static char *merge_ini(const char *old, size_t old_n, const char *rendered, size_t *out_n)
{
    Want *wants = (Want *)calloc(WANT_MAX, sizeof *wants);
    if (!wants) return NULL;
    int nw = collect_wants(rendered, wants, WANT_MAX);
    int crlf = 0;
    for (size_t i = 0; i + 1 < old_n; i++) if (old[i] == '\r' && old[i + 1] == '\n') { crlf = 1; break; }
    size_t cap = old_n + (size_t)nw * (CONFIG_PATH_MAX + 8) + 64;
    char *out = (char *)malloc(cap);
    if (!out) { free(wants); return NULL; }
    size_t o = 0;
    const char *p = old;
    const char *end = old + old_n;
    while (p < end) {
        const char *eol = memchr(p, '\n', (size_t)(end - p));
        size_t raw = eol ? (size_t)(eol - p) : (size_t)(end - p);
        int has_nl = eol != NULL;
        char line[CONFIG_PATH_MAX + CONFIG_STR_MAX + 64];
        int too_long = raw >= sizeof line;
        char key[96];
        char *v0 = NULL, *v1 = NULL;
        int wi = -1;
        if (!too_long) {
            memcpy(line, p, raw);
            line[raw] = 0;
            if (line_assign(line, key, sizeof key, &v0, &v1)) wi = find_want(wants, nw, key);
        }
        if (wi >= 0) {
            wants[wi].seen = 1;
            char cur[CONFIG_PATH_MAX];
            size_t vl = (size_t)(v1 - v0);
            if (vl >= sizeof cur) vl = sizeof cur - 1;
            memcpy(cur, v0, vl);
            cur[vl] = 0;
            size_t pre = (size_t)(v0 - line);
            size_t post = strlen(v1);
            size_t nl = strlen(wants[wi].val);
            if (!same_value(key, cur, wants[wi].val) && o + pre + nl + post + 2 < cap) {
                /* splice the new value over the old token; the rest of the line stays */
                memcpy(out + o, line, pre); o += pre;
                memcpy(out + o, wants[wi].val, nl); o += nl;
                memcpy(out + o, v1, post); o += post;
            } else if (o + raw < cap) {
                memcpy(out + o, p, raw); o += raw;
            }
        } else if (o + raw < cap) {
            memcpy(out + o, p, raw); o += raw;
        }
        if (has_nl && o + 1 < cap) out[o++] = '\n';
        p = eol ? eol + 1 : end;
    }
    for (int i = 0; i < nw; i++) {
        if (wants[i].seen) continue;
        size_t kl = strlen(wants[i].key), vl = strlen(wants[i].val);
        if (o && out[o - 1] != '\n' && o + 2 < cap) {
            if (crlf && o + 1 < cap) out[o++] = '\r';
            out[o++] = '\n';
        }
        if (o + kl + 1 + vl + 2 >= cap) break;
        memcpy(out + o, wants[i].key, kl); o += kl;
        out[o++] = '=';
        memcpy(out + o, wants[i].val, vl); o += vl;
        if (crlf) out[o++] = '\r';
        out[o++] = '\n';
    }
    out[o] = 0;
    *out_n = o;
    free(wants);
    return out;
}

int config_save(const Config *c)
{
    char rendered[16384];
    config_render(c, rendered, sizeof rendered);
    make_parents(c->path);

    FILE *in = fopen(c->path, "rb");
    if (!in) return write_atomic(c->path, rendered, strlen(rendered));
    if (fseek(in, 0, SEEK_END) != 0) { fclose(in); return -1; }
    long sz = ftell(in);
    if (sz < 0 || sz > 1024 * 1024) { fclose(in); return -1; }
    if (fseek(in, 0, SEEK_SET) != 0) { fclose(in); return -1; }
    char *old = (char *)malloc((size_t)sz + 1);
    if (!old) { fclose(in); return -1; }
    size_t n = fread(old, 1, (size_t)sz, in);
    fclose(in);
    old[n] = 0;
    size_t out_n = 0;
    char *merged = merge_ini(old, n, rendered, &out_n);
    free(old);
    if (!merged) return -1;
    int rc = write_atomic(c->path, merged, out_n);
    free(merged);
    return rc;
}

int config_ini_beside(char *out, size_t n, const char *exe_dir)
{
    if (!exe_dir || !*exe_dir) return 0;
    char path[CONFIG_PATH_MAX];
    snprintf(path, sizeof path, "%s/zeliard.ini", exe_dir);
    FILE *f = fopen(path, "rb");
    if (!f) {
        snprintf(path, sizeof path, "%s\\zeliard.ini", exe_dir);
        f = fopen(path, "rb");
    }
    if (!f) return 0;
    fclose(f);
    snprintf(out, n, "%s", path);
    return 1;
}

void config_default_path(char *out, size_t n, const char *argv0)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) { snprintf(out, n, "%s/zeliard/zeliard.ini", xdg); return; }
    const char *home = getenv("HOME");
    if (home && *home) { snprintf(out, n, "%s/.config/zeliard/zeliard.ini", home); return; }
    if (argv0 && *argv0) {
        const char *slash = strrchr(argv0, '/');
#ifdef _WIN32
        const char *bs = strrchr(argv0, '\\');
        if (bs && (!slash || bs > slash)) slash = bs;
#endif
        if (slash && slash != argv0) {
            snprintf(out, n, "%.*s/zeliard.ini", (int)(slash - argv0), argv0);
            return;
        }
    }
    snprintf(out, n, "zeliard.ini");
}
