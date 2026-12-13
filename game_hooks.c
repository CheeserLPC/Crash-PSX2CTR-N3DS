#include "pal_config.h"
#include "ps1_game_hooks.h"

#ifdef PS1_SPLIT_HOOKS
#define CRASH_SDMC_ROOT "sdmc:/psx2ctr/crash"
#else
#define CRASH_SDMC_ROOT "sdmc:/crash"
#endif

static const PalConfig sGameConfig = {
    .game_id             = "crash",
    .title_short         = "CRASH BANDICOOT",
    .sdmc_dir            = CRASH_SDMC_ROOT,
    .disc_path_fmt       = CRASH_SDMC_ROOT "/disc%d.bin",
    .memcard_paths       = { CRASH_SDMC_ROOT "/crash_mc1.mcr", CRASH_SDMC_ROOT "/crash_mc2.mcr" },
    .disc_count          = 1,
    .forced_boot_disc    = 1,
    .disc_titles         = { "CRASH BANDICOOT", NULL, NULL, NULL },
    .disc_subtitles      = { "SCUS-94900 (USA)", NULL, NULL, NULL },
    .target_fps          = 30,
    .enforce_fps_cap     = false,
    .audio_gain_q8       = 256, /* +0 dB unity gain */
    .widescreen_hor_plus = false, /* Native 512x240 fills 5:3 screen cleanly */
    .default_aspect      = PAL_ASPECT_FULL,
    .enable_stereo_3d    = true,
    .stereo_depth_scale  = 16.0f,
    .stereo_convergence  = 900.0f,
    .enable_800px_2d     = true, /* Native 800x240 wide 2D mode when 3D slider is off (sharp 512px output) */
    .crop_top            = 12,   /* Crash renders 216 active lines (y=12..227) inside 512x240 */
    .crop_bottom         = 12,
    .fps_visible_default = false,
    .enable_port_toggle  = false,
    .enable_aspect_toggle = false,
    .ui_theme = {
        /* Warm jungle twilight + Wumpa orange/gold palette */
        .bg_r0 = 16,  .bg_g0 = 12,  .bg_b0 = 8,
        .bg_r1 = 24,  .bg_g1 = 18,  .bg_b1 = 12,
        .frame_r = 148, .frame_g = 92,  .frame_b = 34,
        .accent_r = 255, .accent_g = 174, .accent_b = 36,
        .text_r = 255, .text_g = 242, .text_b = 210,
        .muted_r = 196, .muted_g = 152, .muted_b = 98,
    },
    .gfx = {
        .soften_fb_blur        = false,
        .widen_radial_vignette = false,
        .widen_scope_mask      = false,
        .extend_scanlines      = false,
        .vram_mirror_min_y     = 0,
        .max_mid_snaps_3d      = 0,
        .mid_snap_3d_poly_thresh = 0,
    },
};

const PalConfig *pal_get_config(void)
{
    return &sGameConfig;
}
