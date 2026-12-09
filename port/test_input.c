/* test_input.c — Tab through the real SDL event path.
 * With SDL, a hidden window is opened and a KEYDOWN is pushed and polled
 * back, the same way the game's pump sees a key. Without SDL the check is
 * skipped so the headless CI job still passes. The summary is not "N checks",
 * so tools/check_counts.sh leaves the documented totals alone. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#ifdef HAVE_SDL
#include "input.h"
#include <SDL.h>
#endif

static int passed, failed;
static void ck(int ok, const char *msg)
{
    if (ok) { passed++; return; }
    failed++;
    fprintf(stderr, "FAIL %s\n", msg);
}

#ifdef HAVE_SDL
/* The same tail the player appended, including the keys that must not
 * steal the Tab binding. */
static const char INI[] =
    "modern_ui=0\nmodern_controls=0\nlegend_hide=1\nsplit_step=1\n"
    "smooth_lock=0\nfilter=sharp-bilinear\nmusic=1\naudio=adlib\n"
    "zoom=1\nparallax=on\n\nhud_exp=on\ncharacter_page=on\n";

static SDL_Event key_event(SDL_Scancode sc, SDL_Keycode sym, Uint32 window)
{
    SDL_Event e;
    memset(&e, 0, sizeof e);
    e.type = SDL_KEYDOWN;
    e.key.type = SDL_KEYDOWN;
    e.key.state = SDL_PRESSED;
    e.key.windowID = window;
    e.key.keysym.scancode = sc;
    e.key.keysym.sym = sym;
    return e;
}

static void t_tab(void)
{
    Config cfg;
    config_init(&cfg);
    config_parse(&cfg, INI);
    ck(cfg.hud_exp == 1 && cfg.character_page == 1, "the ini turns both on");
    ck(cfg.modern_ui == 0 && cfg.modern_controls == 0, "modern flags stayed off");

    SDL_SetHint(SDL_HINT_VIDEODRIVER, "dummy");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
        fprintf(stderr, "input: SDL_Init failed (%s); skipping the window\n", SDL_GetError());
        return;
    }
    SDL_Window *win = SDL_CreateWindow("rpg-tab", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
                                       320, 200, SDL_WINDOW_HIDDEN);
    ck(win != NULL, "hidden window");
    if (!win) { SDL_Quit(); return; }
    Uint32 wid = SDL_GetWindowID(win);

    Input in;
    input_init(&in, &cfg);
    input_set_modern(&in, 0);          /* modern_controls=0 must not drop Tab */

    SDL_Event direct = key_event(SDL_SCANCODE_TAB, SDLK_TAB, wid);
    ck(input_event_match(&in, ACT_CHARACTER, &direct.key), "a Tab scancode matches character");

    SDL_Event bare = key_event(SDL_SCANCODE_UNKNOWN, SDLK_TAB, wid);
    ck(input_event_match(&in, ACT_CHARACTER, &bare.key), "Tab with only a keycode still matches");

    SDL_Event other = key_event(SDL_SCANCODE_A, SDLK_a, wid);
    ck(!input_event_match(&in, ACT_CHARACTER, &other.key), "A is not the character key");

    /* Through the window: push, then poll, which is what pump_events does. */
    SDL_PumpEvents();
    SDL_Event junk;
    while (SDL_PollEvent(&junk)) {}
    SDL_Event push = key_event(SDL_SCANCODE_TAB, SDLK_TAB, wid);
    ck(SDL_PushEvent(&push) == 1, "Tab was queued");
    int saw = 0, polled = 0;
    SDL_Event got;
    while (SDL_PollEvent(&got)) {
        polled++;
        if (got.type == SDL_KEYDOWN && input_event_match(&in, ACT_CHARACTER, &got.key)) saw = 1;
    }
    ck(polled > 0 && saw, "the polled window event is the character key");

    /* A rebind replaces Tab; the other ini keys did not. */
    config_parse(&cfg, "key.character=F5\n");
    input_init(&in, &cfg);
    ck(!input_event_match(&in, ACT_CHARACTER, &direct.key), "key.character=F5 replaces Tab");
    SDL_Event f5 = key_event(SDL_SCANCODE_F5, SDLK_F5, wid);
    ck(input_event_match(&in, ACT_CHARACTER, &f5.key), "F5 is the rebound character key");

    char shown[64];
    input_describe(&in, ACT_CHARACTER, 0, shown, sizeof shown);
    ck(strcmp(shown, "F5") == 0, "the log name follows the binding");
    input_init(&in, &cfg); /* cfg still has the F5 line from the second parse... reset */
    Config fresh;
    config_init(&fresh);
    config_parse(&fresh, INI);
    input_init(&in, &fresh);
    input_describe(&in, ACT_CHARACTER, 0, shown, sizeof shown);
    ck(strcmp(shown, "Tab") == 0, "the default key the log prints is Tab");

    SDL_DestroyWindow(win);
    SDL_Quit();
}
#endif

int main(void)
{
#ifdef HAVE_SDL
    t_tab();
    printf("input: %d passed, %d failed\n", passed, failed);
    return failed ? 1 : 0;
#else
    printf("input: skipped (built without SDL2)\n");
    return 0;
#endif
}
