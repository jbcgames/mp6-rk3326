/* MP6 native port -- Minimal RK3326 direct-boot launcher (MP6_NO_RMLUI=1).
 *
 * Replaces RmlUi launcher_core.cpp / ui.cpp / dialogs on RK3326 handhelds:
 *   - Boots straight into GameMain() with *outShowMenu = 0
 *   - Forces BACKEND_OPENGLES, VSync ON by default (MP6_VSYNC=0 overrides)
 *   - Disables MSAA, SSAA, FXAA, and XeGTAO by default
 *   - Respects MP6_TICK_HZ / MP6_WIDESCREEN / --input-script / numeric tick budget
 */
#include "mp6_boot.h"
#include "mp6_enhancements.h"

#include <aurora/aurora.h>
#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Savestate carve-out: keep AFTER headers. */
#include "mp6_host_section.h"

extern void mp6_tick_rate_refresh(void);

static int g_launcherMode = 0;

static int mp6_env_truthy(const char *name)
{
    const char *v = getenv(name);
    if (!v || !v[0] || v[0] == '0') return 0;
    return 1;
}

int mp6_launcher_decide_mode(int hasNumericArg, int hasInputScript, int *outShowMenu)
{
    Mp6EnhValues enh;
    if (outShowMenu) *outShowMenu = 0;

    if (hasNumericArg || hasInputScript ||
        getenv("MP6_AUTO_START_TICKS") != NULL ||
        (getenv("MP6_LAUNCHER") != NULL && getenv("MP6_LAUNCHER")[0] == '0')) {
        g_launcherMode = 0;
        return 0;
    }

    g_launcherMode = 1;
    memset(&enh, 0, sizeof(enh));
    enh.widescreen = mp6_env_truthy("MP6_WIDESCREEN");
    enh.unlockedFps = 0;
    enh.shadowQuality = 1;
    enh.aa = MP6_ENH_AA_OFF;
    enh.sfxVoices = 16;
    enh.heapScale = 1;
    enh.ambientOcclusion = 0;
    mp6_enh_set_values(&enh);
    return 1;
}

int mp6_launcher_is_automation(void)
{
    return g_launcherMode ? 0 : 1;
}

double mp6_launcher_cfg_tick_hz(void)
{
    const char *env;
    if (!g_launcherMode) return 0.0;
    env = getenv("MP6_TICK_HZ");
    if (env && env[0]) {
        double v = atof(env);
        if (v >= 0.0 && isfinite(v)) return v;
    }
    return 60.0;
}

void mp6_launcher_apply_pending_settings(void)
{
}

void mp6_launcher_note_session_aa(int msaa, float ssaa, int postAa)
{
    (void)msaa;
    (void)ssaa;
    (void)postAa;
}

int mp6_launcher_session_init_aa_active(void)
{
    return 0;
}

int mp6_launcher_aa_apply_live(int aa)
{
    (void)aa;
    return 0;
}

int mp6_launcher_cfg_backend(void)
{
    return (int)BACKEND_OPENGLES;
}

int mp6_launcher_cfg_vsync(void)
{
    const char *env = getenv("MP6_VSYNC");
    if (env && env[0] == '0') return 0;
    return 1;
}

int mp6_launcher_cfg_smooth_frames(void)
{
    return g_launcherMode ? 0 : -1;
}

const char *mp6_launcher_cfg_display(void)
{
    return "primary";
}

int mp6_launcher_cfg_window_pos(int *x, int *y)
{
    (void)x;
    (void)y;
    return 0;
}

void mp6_launcher_note_window_position(int x, int y)
{
    (void)x;
    (void)y;
}

int mp6_launcher_cfg_aspect_locked(void)
{
    return mp6_env_truthy("MP6_WIDESCREEN") ? 0 : 1;
}

int mp6_launcher_cfg_msaa(void)
{
    return 1;
}

int mp6_launcher_cfg_post_aa(void)
{
    return 0;
}

float mp6_launcher_cfg_ssaa(void)
{
    return 1.0f;
}

void mp6_launcher_apply_display_settings(void *sdlWindowPtr)
{
    SDL_Window *win = (SDL_Window *)sdlWindowPtr;
    if (win != NULL) {
        SDL_SetWindowFullscreen(win, true);
    }
}

void mp6_launcher_apply_game_settings(void)
{
    if (!g_launcherMode) return;
    mp6_tick_rate_refresh();
}

int mp6_launcher_content_ready(void)
{
    return 1;
}

int mp6_launcher_run_menu(void *sdlWindowPtr)
{
    (void)sdlWindowPtr;
    return 0;
}

void mp6_launcher_frame_overlay(void)
{
}

void mp6_launcher_ui_teardown(void)
{
}

void mp6_launcher_toggle_menu(void)
{
}

int mp6_launcher_menu_visible(void)
{
    return 0;
}

void mp6_launcher_forward_sdl_event(const SDL_Event *ev)
{
    (void)ev;
}
