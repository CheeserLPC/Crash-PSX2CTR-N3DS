#define PS1_INLINE_MEM
#define PS1_FAST_R32
#include "pal_3ds.h"
#include "pal_config.h"
#include "ps1_game_hooks.h"
#include "ps1_mem.h"
#ifdef PS1_SPLIT_HOOKS
#include "ps1_abi.h"
#endif
#ifdef DEBUG_LOG
#include <3ds.h>
extern void pal_3ds_log(const char *fmt, ...);
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* =========================================================================
 * Crash Bandicoot (USA, SCUS-94900) 60 FPS Render Interpolation
 * (30 Hz simulation + 60 Hz interpolated render: t = 0.5 + t = 1.0)
 *
 * Verified SCUS_949.00 RAM & function addresses (from lifted recomp):
 *   0x80016E5C : GfxSwapBuffers()          - Main OT submit / VSync / swap (detour)
 *   0x80017A14 : GfxUpdateCameraMatrix()   - Rebuilds camera rot/trans/GTE matrices
 *   0x80017358 : GfxDrawBackdropTile()     - Adds sky/backdrop TILE to next_draw->ot
 *   0x80019508 : GfxDrawWorld_Default()    - World geometry renderer (6 variants)
 *   0x80019BCC / 0x80019DE0 / 0x80019F90 / 0x8001A0CC / 0x8001A2E0
 *   0x8001DE78 : GoolObjectRender(obj)     - Pure render for one GOOL object
 *   0x800342D8 : ClearOTagR(ot, len)       - Clears Ordering Table
 *   0x8003E4F0 : VSync(mode)               - PsyQ VSync
 *   0x80040A0C : PutDispEnv(env)           - PsyQ PutDispEnv
 *   0x80040834 : PutDrawEnv(env)           - PsyQ PutDrawEnv
 *   0x800407C0 : DrawOTag(ot)              - PsyQ DrawOTag
 *
 *   0x800549F0 : uint32_t g_vsyncCount     (phys 0x000549F0, PsyQ VSync poll addr)
 *   0x800563FC : uint32_t g_drawSkip       ($gp + 0, nonzero skips world draw)
 *   0x80056400 : uint32_t g_paused         ($gp + 4, 0 = unpaused)
 *   0x800566B4 : uint32_t g_playerPtr      ($gp + 696, active Crash GOOL object)
 *   0x80057864 : int32_t  g_camPos[3]      (x, y, z in 24.8 fixed-point)
 *   0x80057870 : int32_t  g_camRot[3]      (x, y, z 12-bit PS1 angles 0..4095)
 *   0x80057914 : uint32_t g_curZone        (ptr to current zone; +16 = header)
 *   0x80057968 : uint8_t  g_skyTopRGB[3]   (copied from 0x8005796C at SwapBuffers)
 *   0x8005796C : uint8_t  g_skyNextRGB[3]  (next-frame top sky RGB)
 *   0x80058404 : uint32_t g_curDisp        (display buffer currently shown)
 *   0x80058408 : uint32_t g_curDraw        (display buffer previously drawn - idle)
 *   0x8005840C : uint32_t g_nextDraw       (display buffer holding current t=1.0 OT)
 *   0x8005C53C : uint32_t g_nsdPtr         (NSD header ptr; +4 = cur_level_id)
 *   0x8005C54C : uint32_t g_skipSwapFrames (nonzero suppresses swap/DrawOTag)
 *   0x80060DB0 : uint32_t g_playerAllocPtr (allocated Crash player GOOL object)
 *   0x80060DB4 : uint32_t g_goolPoolPtr    (96-slot GOOL pool, stride 604 bytes)
 *   0x80060DB8 : uint32_t g_goolHandles[8] (8 handle list heads, stride 8 bytes)
 *   0x80060E00 : uint32_t g_curGoolObj     (currently rendering GOOL object)
 *   0x80061894 : int32_t  g_screenShake    (screen shake counter decayed in cam update)
 *   0x800618B0 : uint32_t g_gameFlags      (bit 0=world, bit 2=objs, bit 20=FMV/special)
 *   0x80061A30 : uint32_t g_gameState      (0 = normal gameplay)
 *   0x80061A34 : int32_t  g_fadeStep       (0 = no screen fade active)
 * ========================================================================= */

#define CRASH_FN_SWAP_BUFFERS      0x80016E5Cu
#define CRASH_FN_DRAW_BACKDROP     0x80017358u
#define CRASH_FN_UPDATE_CAM_MTX    0x80017A14u
#define CRASH_FN_DRAW_WORLD_DEF    0x80019508u
#define CRASH_FN_DRAW_WORLD_010    0x80019BCCu
#define CRASH_FN_DRAW_WORLD_100    0x80019DE0u
#define CRASH_FN_DRAW_WORLD_200    0x80019F90u
#define CRASH_FN_DRAW_WORLD_210    0x8001A0CCu
#define CRASH_FN_DRAW_WORLD_400    0x8001A2E0u
#define CRASH_FN_GOOL_RENDER       0x8001DE78u
#define CRASH_FN_CLEAR_OTAG_R      0x800342D8u
#define CRASH_FN_VSYNC             0x8003E4F0u
#define CRASH_FN_DRAW_OTAG         0x800407C0u
#define CRASH_FN_PUT_DRAW_ENV      0x80040834u
#define CRASH_FN_PUT_DISP_ENV      0x80040A0Cu

#define CRASH_ADDR_VSYNC_POLL_PHYS 0x000549F0u
#define CRASH_ADDR_DRAW_SKIP       0x800563FCu
#define CRASH_ADDR_PAUSED          0x80056400u
#define CRASH_ADDR_PLAYER_PTR      0x800566B4u
#define CRASH_ADDR_CAM_POS         0x80057864u
#define CRASH_ADDR_CAM_ROT         0x80057870u
#define CRASH_ADDR_CUR_ZONE        0x80057914u
#define CRASH_ADDR_SKY_TOP_RGB     0x80057968u
#define CRASH_ADDR_SKY_NEXT_RGB    0x8005796Cu
#define CRASH_ADDR_CUR_DISP        0x80058404u
#define CRASH_ADDR_CUR_DRAW        0x80058408u
#define CRASH_ADDR_NEXT_DRAW       0x8005840Cu
#define CRASH_ADDR_NSD_PTR         0x8005C53Cu
#define CRASH_ADDR_SKIP_SWAP       0x8005C54Cu
#define CRASH_ADDR_PLAYER_ALLOC    0x80060DB0u
#define CRASH_ADDR_GOOL_POOL       0x80060DB4u
#define CRASH_ADDR_GOOL_HANDLES    0x80060DB8u
#define CRASH_ADDR_CUR_GOOL_OBJ    0x80060E00u
#define CRASH_ADDR_SCREEN_SHAKE    0x80061894u
#define CRASH_ADDR_GAME_FLAGS      0x800618B0u
#define CRASH_ADDR_GAME_STATE      0x80061A30u
#define CRASH_ADDR_FADE_STEP       0x80061A34u

#define CRASH_GOOL_POOL_COUNT      96
#define CRASH_GOOL_STRIDE          604u
#define CRASH_GOOL_OFF_HANDLE_TYPE 0u
#define CRASH_GOOL_OFF_PROC_TYPE   4u
#define CRASH_GOOL_OFF_GLOBAL      32u
#define CRASH_GOOL_OFF_SIBLING     104u
#define CRASH_GOOL_OFF_CHILDREN    108u
#define CRASH_GOOL_OFF_TRANS       128u
#define CRASH_GOOL_OFF_ROT         140u
#define CRASH_GOOL_OFF_SCALE       152u
#define CRASH_GOOL_OFF_STATUS_B    204u
#define CRASH_GOOL_OFF_SUBTYPE     212u
#define CRASH_GOOL_OFF_ENTITY_ID   216u
#define CRASH_GOOL_OFF_ANIM_SEQ    264u
#define CRASH_GOOL_OFF_STATE_FLAGS 288u

/* Non-gameplay level IDs (logos/title, Wumpa Island map, ending, save/bonus menus) */
#define CRASH_LEVEL_TITLE          0x19u
#define CRASH_LEVEL_ENDING         0x2Cu
#define CRASH_LEVEL_MAP            0x2Du
#define CRASH_LEVEL_MENU_56        0x38u
#define CRASH_LEVEL_MENU_57        0x39u

/* Teleport / camera-cut thresholds (world coords are 24.8 fixed-point; angles 12-bit) */
#define CRASH_CAM_POS_CUTOFF       (1024 << 8)
#define CRASH_CAM_ANG_CUTOFF       1024
#define CRASH_OBJ_POS_CUTOFF       (1024 << 8)
#define CRASH_OBJ_SCALE_CUTOFF     0x2000

#ifdef PS1_SPLIT_HOOKS
#define CRASH_SDMC_ROOT "sdmc:/psx2ctr/crash"
extern Ps1RecompFunc ps1_active_recomp_lookup(u32 addr);
static Ps1RecompFunc sOrigSwapBuffers = NULL;

static inline Ps1RecompFunc resolve_fn(Ps1RecompFunc *cache, u32 addr)
{
    if (!*cache) {
        *cache = ps1_active_recomp_lookup(addr);
    }
    return *cache;
}

static inline void call_crash_swap_buffers(Ps1Cpu *cpu)
{
    if (sOrigSwapBuffers) {
        sOrigSwapBuffers(cpu);
    } else {
        Ps1RecompFunc fn = ps1_active_recomp_lookup(CRASH_FN_SWAP_BUFFERS);
        if (fn) fn(cpu);
    }
}

static inline void call_crash_fn(Ps1Cpu *cpu, Ps1RecompFunc *cache, u32 addr)
{
    Ps1RecompFunc fn = resolve_fn(cache, addr);
    if (fn) fn(cpu);
}

static Ps1RecompFunc sFnDrawBackdrop  = NULL;
static Ps1RecompFunc sFnUpdateCamMtx  = NULL;
static Ps1RecompFunc sFnDrawWorldDef  = NULL;
static Ps1RecompFunc sFnDrawWorld010  = NULL;
static Ps1RecompFunc sFnDrawWorld100  = NULL;
static Ps1RecompFunc sFnDrawWorld200  = NULL;
static Ps1RecompFunc sFnDrawWorld210  = NULL;
static Ps1RecompFunc sFnDrawWorld400  = NULL;
static Ps1RecompFunc sFnGoolRender    = NULL;
static Ps1RecompFunc sFnClearOTagR    = NULL;
static Ps1RecompFunc sFnVSync         = NULL;
static Ps1RecompFunc sFnDrawOTag      = NULL;
static Ps1RecompFunc sFnPutDrawEnv    = NULL;
static Ps1RecompFunc sFnPutDispEnv    = NULL;

#define CALL_DRAW_BACKDROP(cpu)  call_crash_fn((cpu), &sFnDrawBackdrop, CRASH_FN_DRAW_BACKDROP)
#define CALL_UPDATE_CAM_MTX(cpu) call_crash_fn((cpu), &sFnUpdateCamMtx, CRASH_FN_UPDATE_CAM_MTX)
#define CALL_DRAW_WORLD_DEF(cpu) call_crash_fn((cpu), &sFnDrawWorldDef, CRASH_FN_DRAW_WORLD_DEF)
#define CALL_DRAW_WORLD_010(cpu) call_crash_fn((cpu), &sFnDrawWorld010, CRASH_FN_DRAW_WORLD_010)
#define CALL_DRAW_WORLD_100(cpu) call_crash_fn((cpu), &sFnDrawWorld100, CRASH_FN_DRAW_WORLD_100)
#define CALL_DRAW_WORLD_200(cpu) call_crash_fn((cpu), &sFnDrawWorld200, CRASH_FN_DRAW_WORLD_200)
#define CALL_DRAW_WORLD_210(cpu) call_crash_fn((cpu), &sFnDrawWorld210, CRASH_FN_DRAW_WORLD_210)
#define CALL_DRAW_WORLD_400(cpu) call_crash_fn((cpu), &sFnDrawWorld400, CRASH_FN_DRAW_WORLD_400)
#define CALL_GOOL_RENDER(cpu)    call_crash_fn((cpu), &sFnGoolRender,   CRASH_FN_GOOL_RENDER)
#define CALL_CLEAR_OTAG_R(cpu)   call_crash_fn((cpu), &sFnClearOTagR,   CRASH_FN_CLEAR_OTAG_R)
#define CALL_VSYNC(cpu)          call_crash_fn((cpu), &sFnVSync,        CRASH_FN_VSYNC)
#define CALL_DRAW_OTAG(cpu)      call_crash_fn((cpu), &sFnDrawOTag,     CRASH_FN_DRAW_OTAG)
#define CALL_PUT_DRAW_ENV(cpu)   call_crash_fn((cpu), &sFnPutDrawEnv,   CRASH_FN_PUT_DRAW_ENV)
#define CALL_PUT_DISP_ENV(cpu)   call_crash_fn((cpu), &sFnPutDispEnv,   CRASH_FN_PUT_DISP_ENV)

#else /* BUILD_MODE=monolithic */
#define CRASH_SDMC_ROOT "sdmc:/crash"
extern void __real_sub_80016E5C(Ps1Cpu *cpu);
extern void sub_80017358(Ps1Cpu *cpu);
extern void sub_80017A14(Ps1Cpu *cpu);
extern void sub_80019508(Ps1Cpu *cpu);
extern void sub_80019BCC(Ps1Cpu *cpu);
extern void sub_80019DE0(Ps1Cpu *cpu);
extern void sub_80019F90(Ps1Cpu *cpu);
extern void sub_8001A0CC(Ps1Cpu *cpu);
extern void sub_8001A2E0(Ps1Cpu *cpu);
extern void sub_8001DE78(Ps1Cpu *cpu);
extern void sub_800342D8(Ps1Cpu *cpu);
extern void sub_8003E4F0(Ps1Cpu *cpu);
extern void sub_800407C0(Ps1Cpu *cpu);
extern void sub_80040834(Ps1Cpu *cpu);
extern void sub_80040A0C(Ps1Cpu *cpu);

static inline void call_crash_swap_buffers(Ps1Cpu *cpu)
{
    __real_sub_80016E5C(cpu);
}

#define CALL_DRAW_BACKDROP(cpu)  sub_80017358(cpu)
#define CALL_UPDATE_CAM_MTX(cpu) sub_80017A14(cpu)
#define CALL_DRAW_WORLD_DEF(cpu) sub_80019508(cpu)
#define CALL_DRAW_WORLD_010(cpu) sub_80019BCC(cpu)
#define CALL_DRAW_WORLD_100(cpu) sub_80019DE0(cpu)
#define CALL_DRAW_WORLD_200(cpu) sub_80019F90(cpu)
#define CALL_DRAW_WORLD_210(cpu) sub_8001A0CC(cpu)
#define CALL_DRAW_WORLD_400(cpu) sub_8001A2E0(cpu)
#define CALL_GOOL_RENDER(cpu)    sub_8001DE78(cpu)
#define CALL_CLEAR_OTAG_R(cpu)   sub_800342D8(cpu)
#define CALL_VSYNC(cpu)          sub_8003E4F0(cpu)
#define CALL_DRAW_OTAG(cpu)      sub_800407C0(cpu)
#define CALL_PUT_DRAW_ENV(cpu)   sub_80040834(cpu)
#define CALL_PUT_DISP_ENV(cpu)   sub_80040A0C(cpu)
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
    .target_fps          = 60,
    .enforce_fps_cap     = false,
    .audio_gain_q8       = 256, /* +0 dB unity gain */
    .widescreen_hor_plus = false, /* Native 512x240 fills 5:3 screen cleanly */
    .default_aspect      = PAL_ASPECT_FULL,
    .enable_stereo_3d    = true,
    .stereo_depth_scale  = 16.0f,
    .stereo_convergence  = 900.0f,
    .enable_800px_2d     = true, /* Native 800x240 wide 2D mode when 3D slider is off (sharp 512px output) */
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

/* -------------------------------------------------------------------------
 * Runtime 60 FPS interpolation toggle (disabled by default; toggle in OPTIONS)
 * ------------------------------------------------------------------------- */
static bool sOptInterp60fps = false;

bool crash_get_interp_60fps(void)
{
    return sOptInterp60fps;
}

void crash_set_interp_60fps(bool enabled)
{
    sOptInterp60fps = enabled;
}

/* -------------------------------------------------------------------------
 * VBlank tracking & PsyQ VSync poll address export
 * ------------------------------------------------------------------------- */
static uint32_t sLatestVblank = 0;
static uint32_t sLastRenderVblank = 0;

static void crash_ui_poll(Ps1Cpu *cpu, u32 vblank_ticks);

void ps1_game_hook_on_vblank(Ps1Cpu *cpu, u32 vblank_ticks)
{
    sLatestVblank = vblank_ticks;
    crash_ui_poll(cpu, vblank_ticks);
}

const u32 ps1_game_vsync_poll_addrs[] = { CRASH_ADDR_VSYNC_POLL_PHYS };
const u32 ps1_game_vsync_poll_count   = 1u;

int ps1_game_hook_is_vsync_poll_addr(u32 phys_addr)
{
    return (phys_addr == CRASH_ADDR_VSYNC_POLL_PHYS) ? 1 : 0;
}

/* -------------------------------------------------------------------------
 * Snapshot structures & math helpers
 * ------------------------------------------------------------------------- */
typedef struct {
    int32_t pos[3];
    int32_t rot[3];
} CrashCamSnap;

typedef struct {
    uint8_t  active;
    uint32_t global_ptr;
    uint32_t subtype;
    uint32_t entity_id;
    uint32_t status_b;
    int32_t  trans[3];
    int32_t  rot[3];
    int32_t  scale[3];
} CrashGoolSnap;

typedef struct {
    uint32_t      level_id;
    uint32_t      player_addr;
    uint32_t      pool_base;
    CrashCamSnap  cam;
    CrashGoolSnap player;
    CrashGoolSnap pool[CRASH_GOOL_POOL_COUNT];
} CrashFrameSnap;

typedef struct {
    uint32_t r[32];
    uint32_t lo;
    uint32_t hi;
} SavedCpuRegs;

static CrashFrameSnap sPrevSnap;
static CrashFrameSnap sCurrSnap;
static bool           sPrevValid = false;
static uint32_t       sInterpCooldown = 0u;

static inline bool is_valid_ram_ptr(uint32_t addr)
{
    return (addr >= 0x80010000u && addr < 0x801FF000u && (addr & 3u) == 0u);
}

static inline int32_t iabs32(int32_t v)
{
    return (v < 0) ? -v : v;
}

static inline int32_t lerp_i32_half(int32_t a, int32_t b)
{
    return a + ((b - a) >> 1);
}

static inline int32_t angle12_diff(int32_t prev, int32_t curr)
{
    int32_t diff = (curr - prev) & 4095;
    if (diff >= 2048) diff -= 4096;
    return diff;
}

static inline int32_t lerp_angle12_half(int32_t prev, int32_t curr)
{
    int32_t diff = angle12_diff(prev, curr);
    return (prev + (diff >> 1)) & 4095;
}

static inline void save_cpu_regs(const Ps1Cpu *cpu, SavedCpuRegs *out)
{
    memcpy(out->r, cpu->r, sizeof(out->r));
    out->lo = cpu->lo;
    out->hi = cpu->hi;
}

static inline void restore_cpu_regs(Ps1Cpu *cpu, const SavedCpuRegs *in)
{
    memcpy(cpu->r, in->r, sizeof(in->r));
    cpu->lo = in->lo;
    cpu->hi = in->hi;
}

/* -------------------------------------------------------------------------
 * Snapshot capture / interpolation / restore
 * ------------------------------------------------------------------------- */
static void capture_gool_obj(Ps1Cpu *cpu, uint32_t addr, CrashGoolSnap *out)
{
    uint32_t htype = ps1_r32(cpu, addr + CRASH_GOOL_OFF_HANDLE_TYPE);
    uint32_t ptype = ps1_r32(cpu, addr + CRASH_GOOL_OFF_PROC_TYPE);
    if (htype != 1u || ptype != 3u) {
        out->active = 0;
        return;
    }
    out->active     = 1;
    out->global_ptr = ps1_r32(cpu, addr + CRASH_GOOL_OFF_GLOBAL);
    out->subtype    = ps1_r32(cpu, addr + CRASH_GOOL_OFF_SUBTYPE);
    out->entity_id  = ps1_r32(cpu, addr + CRASH_GOOL_OFF_ENTITY_ID);
    out->status_b   = ps1_r32(cpu, addr + CRASH_GOOL_OFF_STATUS_B);
    out->trans[0]   = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_TRANS + 0u);
    out->trans[1]   = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_TRANS + 4u);
    out->trans[2]   = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_TRANS + 8u);
    out->rot[0]     = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_ROT + 0u);
    out->rot[1]     = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_ROT + 4u);
    out->rot[2]     = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_ROT + 8u);
    out->scale[0]   = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_SCALE + 0u);
    out->scale[1]   = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_SCALE + 4u);
    out->scale[2]   = (int32_t)ps1_r32(cpu, addr + CRASH_GOOL_OFF_SCALE + 8u);
}

static void capture_snapshot(Ps1Cpu *cpu, uint32_t level_id, CrashFrameSnap *out)
{
    out->level_id = level_id;

    /* Camera */
    for (uint32_t i = 0; i < 3; i++) {
        out->cam.pos[i] = (int32_t)ps1_r32(cpu, CRASH_ADDR_CAM_POS + i * 4u);
        out->cam.rot[i] = (int32_t)ps1_r32(cpu, CRASH_ADDR_CAM_ROT + i * 4u);
    }

    /* Crash player GOOL object */
    uint32_t player = ps1_r32(cpu, CRASH_ADDR_PLAYER_PTR);
    out->player_addr = player;
    if (is_valid_ram_ptr(player)) {
        capture_gool_obj(cpu, player, &out->player);
    } else {
        out->player.active = 0;
    }

    /* 96-slot GOOL object pool */
    uint32_t pool = ps1_r32(cpu, CRASH_ADDR_GOOL_POOL);
    out->pool_base = pool;
    if (!is_valid_ram_ptr(pool) || pool + CRASH_GOOL_POOL_COUNT * CRASH_GOOL_STRIDE > 0x801FFFFCu) {
        for (int i = 0; i < CRASH_GOOL_POOL_COUNT; i++) {
            out->pool[i].active = 0;
        }
        return;
    }

    uint32_t addr = pool;
    for (int i = 0; i < CRASH_GOOL_POOL_COUNT; i++, addr += CRASH_GOOL_STRIDE) {
        capture_gool_obj(cpu, addr, &out->pool[i]);
    }
}

static bool camera_teleported(const CrashCamSnap *prev, const CrashCamSnap *curr)
{
    for (int i = 0; i < 3; i++) {
        if (iabs32(curr->pos[i] - prev->pos[i]) > CRASH_CAM_POS_CUTOFF) return true;
        if (iabs32(angle12_diff(prev->rot[i], curr->rot[i])) > CRASH_CAM_ANG_CUTOFF) return true;
    }
    return false;
}

static void apply_gool_obj_half(Ps1Cpu *cpu, uint32_t addr,
                                const CrashGoolSnap *prev, const CrashGoolSnap *curr)
{
    if (!prev->active || !curr->active) return;
    if (prev->global_ptr != curr->global_ptr ||
        prev->subtype    != curr->subtype) {
        return; /* Newly spawned or recycled slot: keep authoritative t=1.0 */
    }
    /* Do not interpolate screen-space HUD/overlay GOOL objects (status_b bit 21) */
    if ((curr->status_b & 0x00200000u) != 0u) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        if (iabs32(curr->trans[i] - prev->trans[i]) > CRASH_OBJ_POS_CUTOFF) {
            return; /* Teleported / warped: snap cleanly */
        }
    }

    for (uint32_t i = 0; i < 3; i++) {
        ps1_w32(cpu, addr + CRASH_GOOL_OFF_TRANS + i * 4u,
                (uint32_t)lerp_i32_half(prev->trans[i], curr->trans[i]));
        ps1_w32(cpu, addr + CRASH_GOOL_OFF_ROT + i * 4u,
                (uint32_t)lerp_angle12_half(prev->rot[i], curr->rot[i]));
        /* Never lerp scale across a sign flip (e.g. +0x1000 -> -0x1000 horizontal mirror),
         * which would pass through 0 and collapse Crash's mesh for 1 frame. */
        if ((prev->scale[i] ^ curr->scale[i]) >= 0 &&
            iabs32(curr->scale[i] - prev->scale[i]) < 0x1000) {
            ps1_w32(cpu, addr + CRASH_GOOL_OFF_SCALE + i * 4u,
                    (uint32_t)lerp_i32_half(prev->scale[i], curr->scale[i]));
        }
    }
}

static void restore_gool_obj(Ps1Cpu *cpu, uint32_t addr, const CrashGoolSnap *curr)
{
    if (!curr->active) return;
    for (uint32_t i = 0; i < 3; i++) {
        ps1_w32(cpu, addr + CRASH_GOOL_OFF_TRANS + i * 4u, (uint32_t)curr->trans[i]);
        ps1_w32(cpu, addr + CRASH_GOOL_OFF_ROT   + i * 4u, (uint32_t)curr->rot[i]);
        ps1_w32(cpu, addr + CRASH_GOOL_OFF_SCALE + i * 4u, (uint32_t)curr->scale[i]);
    }
}

static void apply_camera_half(Ps1Cpu *cpu, const CrashCamSnap *prev, const CrashCamSnap *curr)
{
    for (uint32_t i = 0; i < 3; i++) {
        ps1_w32(cpu, CRASH_ADDR_CAM_POS + i * 4u,
                (uint32_t)lerp_i32_half(prev->pos[i], curr->pos[i]));
        ps1_w32(cpu, CRASH_ADDR_CAM_ROT + i * 4u,
                (uint32_t)lerp_angle12_half(prev->rot[i], curr->rot[i]));
    }
}

static void restore_camera(Ps1Cpu *cpu, const CrashCamSnap *curr)
{
    for (uint32_t i = 0; i < 3; i++) {
        ps1_w32(cpu, CRASH_ADDR_CAM_POS + i * 4u, (uint32_t)curr->pos[i]);
        ps1_w32(cpu, CRASH_ADDR_CAM_ROT + i * 4u, (uint32_t)curr->rot[i]);
    }
}

static void apply_all_gool_half(Ps1Cpu *cpu, const CrashFrameSnap *prev, const CrashFrameSnap *curr)
{
    if (prev->player_addr == curr->player_addr && is_valid_ram_ptr(curr->player_addr)) {
        apply_gool_obj_half(cpu, curr->player_addr, &prev->player, &curr->player);
    }
    if (prev->pool_base == curr->pool_base && is_valid_ram_ptr(curr->pool_base)) {
        uint32_t addr = curr->pool_base;
        for (int i = 0; i < CRASH_GOOL_POOL_COUNT; i++, addr += CRASH_GOOL_STRIDE) {
            apply_gool_obj_half(cpu, addr, &prev->pool[i], &curr->pool[i]);
        }
    }
}

static void restore_all_gool(Ps1Cpu *cpu, const CrashFrameSnap *curr)
{
    if (is_valid_ram_ptr(curr->player_addr)) {
        restore_gool_obj(cpu, curr->player_addr, &curr->player);
    }
    if (is_valid_ram_ptr(curr->pool_base)) {
        uint32_t addr = curr->pool_base;
        for (int i = 0; i < CRASH_GOOL_POOL_COUNT; i++, addr += CRASH_GOOL_STRIDE) {
            restore_gool_obj(cpu, addr, &curr->pool[i]);
        }
    }
}

/* -------------------------------------------------------------------------
 * Pure t = 0.5 render helpers (mirror sub_80011FC4 + sub_8001DA0C + sub_80016E5C)
 * ------------------------------------------------------------------------- */
static void render_world_geometry(Ps1Cpu *cpu, uint32_t ot_addr)
{
    uint32_t cur_zone = ps1_r32(cpu, CRASH_ADDR_CUR_ZONE);
    if (!is_valid_ram_ptr(cur_zone)) return;
    uint32_t zone_hdr = ps1_r32(cpu, cur_zone + 16u);
    if (!is_valid_ram_ptr(zone_hdr)) return;
    if (ps1_r32(cpu, zone_hdr + 0u) == 0u) return;

    uint32_t zflags = ps1_r32(cpu, zone_hdr + 764u);
    cpu->r[4] = ot_addr;
    if (zflags & 0x0400u) {
        CALL_DRAW_WORLD_400(cpu);
    } else if ((zflags & 0x0210u) == 0x0210u) {
        CALL_DRAW_WORLD_210(cpu);
    } else if (zflags & 0x0010u) {
        CALL_DRAW_WORLD_010(cpu);
    } else if (zflags & 0x0100u) {
        CALL_DRAW_WORLD_100(cpu);
    } else if (zflags & 0x0200u) {
        CALL_DRAW_WORLD_200(cpu);
    } else {
        CALL_DRAW_WORLD_DEF(cpu);
    }
}

static bool gool_obj_should_draw(Ps1Cpu *cpu, uint32_t obj, uint32_t gflags)
{
    if (ps1_r32(cpu, obj + CRASH_GOOL_OFF_PROC_TYPE) != 3u) return false;
    if (ps1_r32(cpu, obj + CRASH_GOOL_OFF_ANIM_SEQ) == 0u) return false;

    uint32_t status_b = ps1_r32(cpu, obj + CRASH_GOOL_OFF_STATUS_B);
    if (status_b & 0x0100u) return false; /* invisible */
    if (!(gflags & 0x0004u)) return false;

    if (((status_b & 0x02000000u) != 0u ||
         (ps1_r32(cpu, obj + CRASH_GOOL_OFF_STATE_FLAGS) & 0x00020000u) != 0u) &&
        (gflags & 0x4000u) != 0u) {
        return true;
    }

    uint32_t global_ptr = ps1_r32(cpu, obj + CRASH_GOOL_OFF_GLOBAL);
    if (!is_valid_ram_ptr(global_ptr)) return false;
    uint32_t hdr = ps1_r32(cpu, global_ptr + 16u);
    if (!is_valid_ram_ptr(hdr)) return false;
    uint32_t cat = ps1_r32(cpu, hdr + 4u);

    switch (cat) {
    case 0x0100u: return (gflags & 0x0010u) != 0u;
    case 0x0200u: return (gflags & 0x0200u) != 0u;
    case 0x0300u:
    case 0x0500u:
    case 0x0600u: return (gflags & 0x0040u) != 0u;
    case 0x0400u: return (gflags & 0x0800u) != 0u;
    default:      return false;
    }
}

static void render_gool_subtree(Ps1Cpu *cpu, uint32_t first_obj, uint32_t gflags, int depth)
{
    if (depth > 8) return;
    uint32_t obj = first_obj;
    int guard = 0;
    while (is_valid_ram_ptr(obj) && guard < 128) {
        guard++;
        uint32_t next_sib = ps1_r32(cpu, obj + CRASH_GOOL_OFF_SIBLING);
        uint32_t children = ps1_r32(cpu, obj + CRASH_GOOL_OFF_CHILDREN);

        if (gool_obj_should_draw(cpu, obj, gflags)) {
            ps1_w32(cpu, CRASH_ADDR_CUR_GOOL_OBJ, obj);
            cpu->r[4] = obj;
            CALL_GOOL_RENDER(cpu);
            ps1_w32(cpu, CRASH_ADDR_CUR_GOOL_OBJ, 0u);
        }

        if (is_valid_ram_ptr(children)) {
            render_gool_subtree(cpu, children, gflags, depth + 1);
        }
        obj = next_sib;
    }
}

static void render_all_gool_objects(Ps1Cpu *cpu, uint32_t gflags)
{
    if (!(gflags & 0x0004u)) return;
    for (uint32_t i = 0; i < 8u; i++) {
        uint32_t handle_addr = CRASH_ADDR_GOOL_HANDLES + i * 8u;
        uint32_t htype = ps1_r32(cpu, handle_addr + 0u);
        uint32_t first = (htype == 2u) ? ps1_r32(cpu, handle_addr + 4u)
                                       : ps1_r32(cpu, handle_addr + CRASH_GOOL_OFF_CHILDREN);
        if (is_valid_ram_ptr(first)) {
            render_gool_subtree(cpu, first, gflags, 0);
        }
    }
}

static void call_draw_backdrop_tile(Ps1Cpu *cpu, uint32_t x, uint32_t y,
                                    uint32_t w, uint32_t h,
                                    uint8_t r, uint8_t g, uint8_t b)
{
    uint32_t saved_sp = cpu->r[29];
    cpu->r[29] = saved_sp - 32u;
    ps1_w32(cpu, cpu->r[29] + 16u, (uint32_t)r);
    ps1_w32(cpu, cpu->r[29] + 20u, (uint32_t)g);
    ps1_w32(cpu, cpu->r[29] + 24u, (uint32_t)b);
    cpu->r[4] = x;
    cpu->r[5] = y;
    cpu->r[6] = w;
    cpu->r[7] = h;
    CALL_DRAW_BACKDROP(cpu);
    cpu->r[29] = saved_sp;
}

static void render_backdrop(Ps1Cpu *cpu, uint32_t gflags)
{
    if (gflags & 0x00080000u) return;

    if (gflags & 0x2000u) {
        uint32_t cur_zone = ps1_r32(cpu, CRASH_ADDR_CUR_ZONE);
        if (is_valid_ram_ptr(cur_zone)) {
            uint32_t zone_hdr = ps1_r32(cpu, cur_zone + 16u);
            if (is_valid_ram_ptr(zone_hdr)) {
                uint32_t split_y = ps1_r32(cpu, zone_hdr + 736u);
                uint8_t top_r = ps1_r8(cpu, CRASH_ADDR_SKY_NEXT_RGB + 0u);
                uint8_t top_g = ps1_r8(cpu, CRASH_ADDR_SKY_NEXT_RGB + 1u);
                uint8_t top_b = ps1_r8(cpu, CRASH_ADDR_SKY_NEXT_RGB + 2u);
                uint8_t bot_r = ps1_r8(cpu, zone_hdr + 784u);
                uint8_t bot_g = ps1_r8(cpu, zone_hdr + 785u);
                uint8_t bot_b = ps1_r8(cpu, zone_hdr + 786u);
                call_draw_backdrop_tile(cpu, 0u, 0u, 0x0200u, split_y, top_r, top_g, top_b);
                call_draw_backdrop_tile(cpu, 0u, split_y, 0x0200u, 0x00D8u - split_y, bot_r, bot_g, bot_b);
                return;
            }
        }
    }
    call_draw_backdrop_tile(cpu, 0u, 0u, 0x0200u, 0x00D8u, 0u, 0u, 0u);
}

static bool is_3d_gameplay_active(Ps1Cpu *cpu, uint32_t *out_level_id)
{
    if (ps1_r32(cpu, CRASH_ADDR_PAUSED) != 0u) return false;
    if (ps1_r32(cpu, CRASH_ADDR_DRAW_SKIP) != 0u) return false;
    if (ps1_r32(cpu, CRASH_ADDR_GAME_STATE) != 0u) return false;
    if (ps1_r32(cpu, CRASH_ADDR_FADE_STEP) != 0u) return false;
    if (ps1_r32(cpu, CRASH_ADDR_SKIP_SWAP) != 0u) return false;

    uint32_t gflags = ps1_r32(cpu, CRASH_ADDR_GAME_FLAGS);
    /* Require world draw (0x1) + GOOL object draw (0x4) and NOT special/FMV mode (0x100000) */
    if ((gflags & 0x00100005u) != 0x00000005u) return false;

    uint32_t nsd = ps1_r32(cpu, CRASH_ADDR_NSD_PTR);
    if (!is_valid_ram_ptr(nsd)) return false;
    uint32_t level_id = ps1_r32(cpu, nsd + 4u);
    if (level_id == CRASH_LEVEL_TITLE ||
        level_id == CRASH_LEVEL_MAP ||
        level_id == CRASH_LEVEL_ENDING ||
        level_id == CRASH_LEVEL_MENU_56 ||
        level_id == CRASH_LEVEL_MENU_57) {
        return false;
    }

    uint32_t cur_zone = ps1_r32(cpu, CRASH_ADDR_CUR_ZONE);
    if (!is_valid_ram_ptr(cur_zone)) return false;
    uint32_t zone_hdr = ps1_r32(cpu, cur_zone + 16u);
    if (!is_valid_ram_ptr(zone_hdr)) return false;
    if (ps1_r32(cpu, zone_hdr + 0u) == 0u) return false;

    if (!is_valid_ram_ptr(ps1_r32(cpu, CRASH_ADDR_PLAYER_PTR))) return false;
    if (!is_valid_ram_ptr(ps1_r32(cpu, CRASH_ADDR_GOOL_POOL))) return false;

    *out_level_id = level_id;
    return true;
}

/* -------------------------------------------------------------------------
 * Main 60 Hz Render Interpolation Wrapper around GfxSwapBuffers (0x80016E5C)
 * ------------------------------------------------------------------------- */
int ps1_game_hook_render_frame(Ps1Cpu *cpu)
{
    /* Cap Stereo 3D at 30 FPS; also disable if 60 FPS toggle is off */
    if (!sOptInterp60fps || (pal_get_3d_slider() > 0.01f)) {
        sPrevValid = false;
        sInterpCooldown = 0u;
        sLastRenderVblank = sLatestVblank;
        return 0;
    }

    uint32_t level_id = 0u;
    if (!is_3d_gameplay_active(cpu, &level_id)) {
        sPrevValid = false;
        sInterpCooldown = 0u;
        sLastRenderVblank = sLatestVblank;
        return 0;
    }

    uint32_t buf_half = ps1_r32(cpu, CRASH_ADDR_CUR_DRAW);  /* Idle buffer from previous tick */
    uint32_t buf_full = ps1_r32(cpu, CRASH_ADDR_NEXT_DRAW); /* Authoritative t=1.0 OT already built */
    if (!is_valid_ram_ptr(buf_half) || !is_valid_ram_ptr(buf_full) || buf_half == buf_full) {
        sPrevValid = false;
        sLastRenderVblank = sLatestVblank;
        return 0;
    }

#ifdef DEBUG_LOG
    static u64 sProfLastEndTick = 0;
    static u64 sProfSimTicks    = 0;
    static u64 sProfSnapTicks   = 0;
    static u64 sProfP1BuildTicks = 0;
    static u64 sProfP1VsyncTicks = 0;
    static u64 sProfP1DrawTicks  = 0;
    static u64 sProfP2Ticks      = 0;
    static u32 sProfTicks        = 0;
    static u32 sProfInterp       = 0;
    static u32 sProfSkipBehind   = 0;
    static u32 sProfSkipCam      = 0;
    static u32 sProfDoubleVsync  = 0;
    static u32 sProfStartVbl     = 0;
    u64 t_enter = svcGetSystemTick();
    if (sProfLastEndTick != 0) {
        sProfSimTicks += (t_enter - sProfLastEndTick);
    }
    if (sProfTicks == 0) {
        sProfStartVbl = sLatestVblank;
    }
#endif

    capture_snapshot(cpu, level_id, &sCurrSnap);
#ifdef DEBUG_LOG
    u64 t_after_cap = svcGetSystemTick();
    sProfSnapTicks += (t_after_cap - t_enter);
#endif

    bool cam_tp = sPrevValid && camera_teleported(&sPrevSnap.cam, &sCurrSnap.cam);
    /* If even 1 VBlank already fired during sim + t=1.0 render, the prior tick's
     * t=1.0 frame has ALREADY been presented (clearing the C3D scene buffer).
     * Calling Pass 1's VSync(0) now would both present an empty black frame AND
     * push this 30 Hz tick to 3 VBlanks (slowing down simulation & music).
     * Skip Pass 1 immediately and hold a brief cooldown so heavy scenes stay at
     * rock-solid 30 Hz sim / full-speed music with zero black flashes. */
    bool behind = ((int32_t)(sLatestVblank - sLastRenderVblank) >= 1);
    if (behind) {
        sInterpCooldown = 6u;
    } else if (sInterpCooldown > 0u) {
        sInterpCooldown--;
    }
    bool can_interp = sPrevValid
                   && (sPrevSnap.level_id    == sCurrSnap.level_id)
                   && (sPrevSnap.player_addr == sCurrSnap.player_addr)
                   && (sPrevSnap.pool_base   == sCurrSnap.pool_base)
                   && !cam_tp
                   && !behind
                   && (sInterpCooldown == 0u);

    if (can_interp) {
#ifdef DEBUG_LOG
        sProfInterp++;
        u64 t_p1_vsync0 = svcGetSystemTick();
#endif
        SavedCpuRegs saved;
        save_cpu_regs(cpu, &saved);

        /* 1. Wait for the odd VBlank FIRST (presenting the prior tick's t = 1.0 frame).
         *    Because sim + t=1.0 render (~11ms) ran in VBlank 1, waiting here gives
         *    the t = 0.5 build (~8ms) its own clean 16.67ms VBlank 2 budget, keeping
         *    total tick time locked at 2.00 VBlanks (60 FPS / exact 30 Hz sim & audio)
         *    and preventing VBlank IRQ preemption during world polygon submission. */
        cpu->r[4] = 0u;
        CALL_VSYNC(cpu);
#ifdef DEBUG_LOG
        u64 t_p1_start = svcGetSystemTick();
        sProfP1VsyncTicks += (t_p1_start - t_p1_vsync0);
#endif

        uint32_t gflags = ps1_r32(cpu, CRASH_ADDR_GAME_FLAGS);
        uint32_t saved_shake = ps1_r32(cpu, CRASH_ADDR_SCREEN_SHAKE);
        uint32_t saved_cam2[3];
        uint32_t saved_prev_cam[6];
        for (uint32_t i = 0; i < 3; i++) {
            saved_cam2[i] = ps1_r32(cpu, 0x80057888u + i * 4u);
        }
        for (uint32_t i = 0; i < 6; i++) {
            saved_prev_cam[i] = ps1_r32(cpu, 0x80061920u + i * 4u);
        }

        /* 2. Prepare idle buffer (buf_half) for the t = 0.5 intermediate pass
         *    without touching buf_full (which holds the authoritative t = 1.0 OT). */
        uint32_t prim_base = ps1_r32(cpu, buf_half + 116u);
        ps1_w32(cpu, buf_half + 120u, prim_base);
        cpu->r[4] = buf_half + 136u;
        cpu->r[5] = 0x0800u;
        CALL_CLEAR_OTAG_R(cpu);

        /* Point next_draw to buf_half so world/GOOL/backdrop submit into buf_half */
        ps1_w32(cpu, CRASH_ADDR_NEXT_DRAW, buf_half);

        /* 3. Apply t = 0.5 camera & rebuild camera matrices (preserve screen shake) */
        apply_camera_half(cpu, &sPrevSnap.cam, &sCurrSnap.cam);
        CALL_UPDATE_CAM_MTX(cpu);
        ps1_w32(cpu, CRASH_ADDR_SCREEN_SHAKE, saved_shake);

        /* 4. Render 3D world geometry at t = 0.5 */
        render_world_geometry(cpu, buf_half + 136u);

        /* 5. Apply t = 0.5 GOOL transforms & pure-render all visible GOOL objects */
        apply_all_gool_half(cpu, &sPrevSnap, &sCurrSnap);
        render_all_gool_objects(cpu, gflags);

        /* 6. Draw sky/backdrop into buf_half */
        render_backdrop(cpu, gflags);

        /* 7. Restore exact authoritative t = 1.0 state immediately so simulation/physics
         *    are 100% untouched (next tick's main loop rebuilds camera matrices). */
        restore_all_gool(cpu, &sCurrSnap);
        restore_camera(cpu, &sCurrSnap.cam);
        for (uint32_t i = 0; i < 3; i++) {
            ps1_w32(cpu, 0x80057888u + i * 4u, saved_cam2[i]);
        }
        for (uint32_t i = 0; i < 6; i++) {
            ps1_w32(cpu, 0x80061920u + i * 4u, saved_prev_cam[i]);
        }
        ps1_w32(cpu, CRASH_ADDR_SCREEN_SHAKE, saved_shake);
        ps1_w32(cpu, CRASH_ADDR_NEXT_DRAW, buf_full);

#ifdef DEBUG_LOG
        u64 t_p1_draw0 = svcGetSystemTick();
        sProfP1BuildTicks += (t_p1_draw0 - t_p1_start);
#endif
        /* 8. Submit t = 0.5 OT directly (DispEnv/DrawEnv are already bound to
         *    buf_full / buf_half from the previous tick's GfxSwapBuffers). */
        cpu->r[4] = buf_half + 136u;
        CALL_DRAW_OTAG(cpu);
#ifdef DEBUG_LOG
        sProfP1DrawTicks += (svcGetSystemTick() - t_p1_draw0);
#endif

        restore_cpu_regs(cpu, &saved);
    } else {
#ifdef DEBUG_LOG
        if (sPrevValid) {
            if (behind) sProfSkipBehind++;
            else if (cam_tp) sProfSkipCam++;
        }
#endif
    }

    /* Pass 2 (t = 1.0 authoritative): execute the real GfxSwapBuffers.
     * When Pass 1 ran, ~34 ticks have already elapsed by Pass 2's first VSync(0),
     * so GfxSwapBuffers skips its second VSync(0) automatically -> exact 30 Hz sim
     * + 60 Hz presentation with untouched audio/RCnt2 timing. */
#ifdef DEBUG_LOG
    u32 vbl_before_p2 = sLatestVblank;
    u32 ticks_before_p2 = ps1_r32(cpu, 0x80034520u);
    u32 stamp_before_p2 = ps1_r32(cpu, buf_half + 124u);
    u64 t_p2_start = svcGetSystemTick();
#endif
    call_crash_swap_buffers(cpu);
    if (can_interp && (int32_t)(sLatestVblank - sLastRenderVblank) >= 3) {
        sInterpCooldown = 6u;
    }
#ifdef DEBUG_LOG
    sProfP2Ticks += (svcGetSystemTick() - t_p2_start);
    if (can_interp && (int32_t)(sLatestVblank - vbl_before_p2) >= 2) {
        sProfDoubleVsync++;
    }
#endif

    sPrevSnap = sCurrSnap;
    sPrevValid = true;
    sLastRenderVblank = sLatestVblank;

#ifdef DEBUG_LOG
    sProfLastEndTick = svcGetSystemTick();
    sProfTicks++;
    if (sProfTicks >= 60u) {
        double to_ms = 1000.0 / (double)SYSCLOCK_ARM11 / (double)sProfTicks;
        u32 vbl_sum = sLatestVblank - sProfStartVbl;
        u32 cur_zone = ps1_r32(cpu, CRASH_ADDR_CUR_ZONE);
        u32 zflags = 0;
        if (is_valid_ram_ptr(cur_zone)) {
            u32 zhdr = ps1_r32(cpu, cur_zone + 16u);
            if (is_valid_ram_ptr(zhdr)) zflags = ps1_r32(cpu, zhdr + 764u);
        }
        pal_3ds_log("[PERF-CRASH 60t] sim=%.2fms snap=%.2fms p1(bld=%.2f vsy=%.2f drw=%.2f) p2=%.2fms "
                    "interp=%u/60 skip(beh=%u cam=%u) p2_2vbl=%u vbl/t=%.2f dt=%u lvl=0x%X zf=0x%X\n",
                    (double)sProfSimTicks     * to_ms,
                    (double)sProfSnapTicks    * to_ms,
                    (double)sProfP1BuildTicks * to_ms,
                    (double)sProfP1VsyncTicks * to_ms,
                    (double)sProfP1DrawTicks  * to_ms,
                    (double)sProfP2Ticks      * to_ms,
                    sProfInterp, sProfSkipBehind, sProfSkipCam, sProfDoubleVsync,
                    (double)vbl_sum / (double)sProfTicks,
                    (unsigned)(ticks_before_p2 - stamp_before_p2),
                    (unsigned)level_id, (unsigned)zflags);
        sProfSimTicks     = 0;
        sProfSnapTicks    = 0;
        sProfP1BuildTicks = 0;
        sProfP1VsyncTicks = 0;
        sProfP1DrawTicks  = 0;
        sProfP2Ticks      = 0;
        sProfTicks        = 0;
        sProfInterp       = 0;
        sProfSkipBehind   = 0;
        sProfSkipCam      = 0;
        sProfDoubleVsync  = 0;
    }
#endif
    return 1;
}

#ifdef PS1_SPLIT_HOOKS
static void crash_swap_buffers_detour(Ps1Cpu *cpu)
{
    if (!ps1_game_hook_render_frame(cpu)) {
        call_crash_swap_buffers(cpu);
    }
}

const Ps1DetourDesc ps1_game_detours[] = {
    { CRASH_FN_SWAP_BUFFERS, crash_swap_buffers_detour, &sOrigSwapBuffers },
};
const u32 ps1_game_detour_count = 1u;
#else
void __wrap_sub_80016E5C(Ps1Cpu *cpu)
{
    if (!ps1_game_hook_render_frame(cpu)) {
        __real_sub_80016E5C(cpu);
    }
}
#endif

/* =========================================================================
 * Crash Bandicoot (USA, SCUS-94900) Stylized Bottom-Screen UI
 *
 * Extracts authentic assets directly from the user's disc1.bin at boot:
 *   1. Memory-Card Menu Font ("SELECT GAME TO LOAD", 0-9, A-Z, !-.:)
 *      from S2/S000002D.NSF -> Fon0T (RAW 64KB VRAM texture chunk)
 *   2. Wooden Plank Border Texture
 *      from S2/S000002D.NSF -> AsciT (RAW 64KB VRAM texture chunk)
 *   3. Carved Aztec Stone Temple Background Tile
 *      from S1/S0000019.NSF -> Op1pT (RAW 64KB VRAM texture chunk)
 *
 * Verified SCUS_949.00 RAM addresses (from recomp + live verification):
 *   0x800566B4 : g_player         -> +0x160 = Wumpa (24.8), +0x164 = Lives (24.8)
 *   0x80057974 : g_checkpointBuf  -> +0x00/+0x08 = pos X/Z, +0x4F8 (1272) = boxes at checkpoint (24.8)
 *   0x8005C53C : g_nsdPtr -> +4 = cur_level_id
 *   0x800618A0 : g_deathsInLevel   (24.8 fixed-point; >>8 == 0 -> No-Death Gem eligible)
 *   0x80060DB4 : g_goolPoolPtr     -> DoctC (EID 0x4EC18ECD, sub=0) +0x188 = Aku Aku Mask (24.8, 1..3)
 *   0x800618EC : g_livesMap        (24.8 fixed-point; >>8, map/fallback lives)
 *   0x800618F8 : g_tawnaTokens     (24.8 fixed-point; >>8, 0..3)
 *   0x800618FC : g_brioTokens      (24.8 fixed-point; >>8, 0..3)
 *   0x80061900 : g_cortexTokens    (24.8 fixed-point; >>8, 0..3)
 *   0x80061944 : g_curMapLevel     (1..33)
 *   0x80061948 : g_levelsUnlocked  (1..32)
 *   0x80061984 : g_boxesBroken     (24.8 fixed-point; >>8, current-life boxes)
 *   0x80061988 : g_itemsBitmask1   (Clear Gems + Colored Gems + Keys bitmask)
 *   0x800619AC : g_itemsBitmask2   (Secondary items bitmask)
 *   0x80061A10 : g_savedGemCount   (0..26)
 *   0x80061A14 : g_savedPercent    (0..100)
 * ========================================================================= */

#define CRASH_UI_FB_W              320
#define CRASH_UI_FB_H              240

#define CRASH_ADDR_CP_BUF          0x80057974u
#define CRASH_ADDR_CP_BOXES        0x80057E6Cu /* CRASH_ADDR_CP_BUF + 1272 */
#define CRASH_ADDR_DEATHS_IN_LVL   0x800618A0u
#define CRASH_ADDR_LIVES           0x800618ECu
#define CRASH_PLAYER_OFF_WUMPA     0x160u
#define CRASH_PLAYER_OFF_LIVES     0x164u
#define CRASH_EID_DOCTC            0x4EC18ECDu
#define CRASH_DOCTC_OFF_MASK       0x188u
#define CRASH_ADDR_TAWNA_TOK       0x800618F8u
#define CRASH_ADDR_BRIO_TOK        0x800618FCu
#define CRASH_ADDR_CORTEX_TOK      0x80061900u
#define CRASH_ADDR_CUR_MAP_LVL     0x80061944u
#define CRASH_ADDR_LVLS_UNLOCKED   0x80061948u
#define CRASH_ADDR_BOXES_BROKEN    0x80061984u
#define CRASH_ADDR_ITEMS_MASK1     0x80061988u
#define CRASH_ADDR_ITEMS_MASK2     0x800619ACu
#define CRASH_ADDR_SAVED_GEMS      0x80061A10u
#define CRASH_ADDR_SAVED_PCT       0x80061A14u

/* Crash NSF texture EIDs & RAW chunk sector offsets */
#define CRASH_EID_FON0T            0x52C2E06Fu
#define CRASH_EID_ASCIT            0x48E1896Fu
#define CRASH_EID_OP1PT            0x64C82CEFu
#define CRASH_2D_SEC_FON0T         277u
#define CRASH_2D_SEC_ASCIT         309u
#define CRASH_19_SEC_OP1PT         2561u

/* Extracted Memory-Card Font (40 glyphs: 0-9, A-Z, !, -, ., :) */
#define CRASH_FONT_SLOTS           40
#define CRASH_GLYPH_W              11
#define CRASH_GLYPH_H              11

typedef struct {
    u8   alpha[CRASH_GLYPH_H][CRASH_GLYPH_W];
    u8   shade[CRASH_GLYPH_H][CRASH_GLYPH_W];
    u8   adv;
    bool loaded;
} CrashGlyph;

static CrashGlyph sCrashFont[CRASH_FONT_SLOTS];
static bool       sCrashFontReady  = false;

/* Extracted 64x9 Wooden Plank tile (from AsciT) & 32x32 Aztec Stone tile (from Op1pT) */
#define CRASH_WOOD_W               64
#define CRASH_WOOD_H               9
#define CRASH_STONE_W              32
#define CRASH_STONE_H              32

static u8   sWoodTile[CRASH_WOOD_H][CRASH_WOOD_W][3];
static bool sWoodReady  = false;
static u8   sStoneTile[CRASH_STONE_H][CRASH_STONE_W][3];
static bool sStoneReady = false;

static int crash_char_to_slot(char ch)
{
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'A' && ch <= 'Z') return 10 + (ch - 'A');
    if (ch == '!') return 36;
    if (ch == '-') return 37;
    if (ch == '.') return 38;
    if (ch == ':') return 39;
    return -1;
}

/* Exact (u0, v0) of each 16x16 4bpp glyph inside Fon0T (seg_x=2, clut=(1,0)) */
typedef struct { u8 u0; u8 v0; } CrashGlyphUV;
static const CrashGlyphUV kCrashFontUV[CRASH_FONT_SLOTS] = {
    /* 0..9 */
    { 32,  16 }, { 48,  16 }, { 64,  16 }, { 80,  16 }, { 96,  16 },
    {112,  48 }, {112,  32 }, {112,  16 }, {128,  48 }, {128,  32 },
    /* A..Z */
    {144,  48 }, {144,  32 }, {144,  16 }, {160, 112 }, {160,  96 },
    {160,  80 }, {160,  64 }, {160,  48 }, {160,  32 }, {160,  16 },
    {176, 112 }, {176,  96 }, {176,  80 }, {176,  64 }, {176,  48 },
    {176,  32 }, {176,  16 }, {192, 112 }, {192,  96 }, {192,  80 },
    {192,  64 }, {192,  48 }, {192,  32 }, {192,  16 }, {208, 112 },
    {208,  96 },
    /* !, -, ., : */
    {128,  16 }, {208,  64 }, {208,  48 }, {224, 112 },
};

static inline u16 crash_rd_u16(const u8 *p)
{
    return (u16)p[0] | ((u16)p[1] << 8);
}

static inline u32 crash_rd_u32(const u8 *p)
{
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static bool crash_read_disc_sectors(FILE *fp, int sec_size, int data_off,
                                    u32 start_lba, u32 num_sectors, u8 *dst)
{
    for (u32 i = 0; i < num_sectors; i++) {
        long pos = (long)(start_lba + i) * (long)sec_size + (long)data_off;
        if (fseek(fp, pos, SEEK_SET) != 0) return false;
        if (fread(dst + i * 2048u, 1, 2048u, fp) != 2048u) return false;
    }
    return true;
}

static bool crash_iso_find_in_dir(FILE *fp, int sec_size, int data_off,
                                  u32 dir_lba, u32 dir_sz, const char *target,
                                  u32 *out_lba, u32 *out_sz)
{
    u32 nsec = (dir_sz + 2047u) / 2048u;
    if (nsec == 0u || nsec > 8u) nsec = 1u;
    u8 sec[2048];
    size_t tlen = strlen(target);

    for (u32 s = 0; s < nsec; s++) {
        if (!crash_read_disc_sectors(fp, sec_size, data_off, dir_lba + s, 1u, sec)) return false;
        u32 p = 0;
        while (p < 2048u) {
            u8 rlen = sec[p];
            if (rlen == 0u || p + rlen > 2048u) break;
            u8 nlen = sec[p + 32u];
            if (nlen >= tlen && p + 33u + nlen <= 2048u) {
                bool match = true;
                for (size_t k = 0; k < tlen; k++) {
                    char a = (char)sec[p + 33u + k];
                    char b = target[k];
                    if (a >= 'a' && a <= 'z') a = (char)(a - 'a' + 'A');
                    if (b >= 'a' && b <= 'z') b = (char)(b - 'a' + 'A');
                    if (a != b) { match = false; break; }
                }
                if (match && (nlen == tlen || sec[p + 33u + tlen] == ';')) {
                    if (out_lba) *out_lba = crash_rd_u32(sec + p + 2u);
                    if (out_sz)  *out_sz  = crash_rd_u32(sec + p + 10u);
                    return true;
                }
            }
            p += rlen;
        }
    }
    return false;
}

static bool crash_iso_find_path(FILE *fp, int sec_size, int data_off,
                                const char *dir_name, const char *file_name,
                                u32 *out_lba)
{
    u8 pvd[2048];
    if (!crash_read_disc_sectors(fp, sec_size, data_off, 16u, 1u, pvd)) return false;
    u32 root_lba = crash_rd_u32(pvd + 158u);
    u32 root_sz  = crash_rd_u32(pvd + 166u);
    u32 sub_lba = 0, sub_sz = 0;
    if (!crash_iso_find_in_dir(fp, sec_size, data_off, root_lba, root_sz, dir_name, &sub_lba, &sub_sz)) {
        return false;
    }
    return crash_iso_find_in_dir(fp, sec_size, data_off, sub_lba, sub_sz, file_name, out_lba, NULL);
}

static void crash_extract_fon0t_glyphs(const u8 *tex)
{
    /* CLUT at (clut_x=1, clut_y=0): 16 halfwords at byte offset 32..63 */
    u8 clut_lum[16];
    u8 clut_opaque[16];
    for (int i = 0; i < 16; i++) {
        u16 c = crash_rd_u16(tex + (16 + i) * 2);
        clut_opaque[i] = (c != 0u) ? 1u : 0u;
        u32 r = (u32)(c & 31u) << 3;
        u32 g = (u32)((c >> 5) & 31u) << 3;
        u32 b = (u32)((c >> 10) & 31u) << 3;
        clut_lum[i] = (u8)((r * 77u + g * 150u + b * 29u) >> 8);
    }

    for (int s = 0; s < CRASH_FONT_SLOTS; s++) {
        CrashGlyph *gl = &sCrashFont[s];
        memset(gl, 0, sizeof(*gl));
        int u0 = (int)kCrashFontUV[s].u0;
        int v0 = (int)kCrashFontUV[s].v0;

        /* Sample 16x16 4bpp glyph (seg_x=2 -> byte offset 256 per 512-byte row) */
        u8 src_op[16][16];
        u8 src_lm[16][16];
        int min_x = 16, max_x = -1;
        for (int sy = 0; sy < 16; sy++) {
            int vy = v0 + sy;
            const u8 *row = tex + vy * 512 + 256;
            for (int sx = 0; sx < 16; sx++) {
                int ux = u0 + sx;
                u8 b = row[ux >> 1];
                u8 idx = (ux & 1) ? (b >> 4) : (b & 0x0Fu);
                src_op[sy][sx] = clut_opaque[idx];
                src_lm[sy][sx] = clut_lum[idx];
                if (clut_opaque[idx]) {
                    if (sx < min_x) min_x = sx;
                    if (sx > max_x) max_x = sx;
                }
            }
        }
        if (max_x < min_x) continue;

        /* Downsample 16x16 -> 11x11 via area box filter, left-aligned to min_x */
        int src_w = max_x - min_x + 1;
        int out_max_x = 0;
        for (int dy = 0; dy < CRASH_GLYPH_H; dy++) {
            int sy0 = (dy * 16) / CRASH_GLYPH_H;
            int sy1 = ((dy + 1) * 16 + CRASH_GLYPH_H - 1) / CRASH_GLYPH_H;
            if (sy1 > 16) sy1 = 16;
            for (int dx = 0; dx < CRASH_GLYPH_W; dx++) {
                int sx0 = min_x + (dx * 16) / CRASH_GLYPH_W;
                int sx1 = min_x + ((dx + 1) * 16 + CRASH_GLYPH_W - 1) / CRASH_GLYPH_W;
                if (sx0 > max_x) continue;
                if (sx1 > max_x + 1) sx1 = max_x + 1;
                int cnt = 0, op = 0, lsum = 0;
                for (int sy = sy0; sy < sy1; sy++) {
                    for (int sx = sx0; sx < sx1; sx++) {
                        cnt++;
                        if (src_op[sy][sx]) {
                            op++;
                            lsum += (int)src_lm[sy][sx];
                        }
                    }
                }
                if (op > 0 && cnt > 0) {
                    int a = (op * 255) / cnt;
                    if (a > 64) a = (a + 255) >> 1; /* Keep thin outlines crisp */
                    if (a > 255) a = 255;
                    gl->alpha[dy][dx] = (u8)a;
                    gl->shade[dy][dx] = (u8)(lsum / op);
                    if (dx > out_max_x) out_max_x = dx;
                }
            }
        }
        int adv = (src_w * CRASH_GLYPH_W + 15) / 16 + 1;
        if (adv < out_max_x + 1) adv = out_max_x + 1;
        if (adv < 5) adv = 5;
        if (adv > CRASH_GLYPH_W) adv = CRASH_GLYPH_W;
        gl->adv = (u8)adv;
        gl->loaded = true;
    }
}

static void crash_extract_wood_tile(const u8 *tex)
{
    /* Wood plank CLUT at (clut_x=2, clut_y=0): 16 halfwords at byte offset 64..95 */
    u8 cr[16], cg[16], cb[16];
    for (int i = 0; i < 16; i++) {
        u16 c = crash_rd_u16(tex + (32 + i) * 2);
        /* Warm lift to match the sunlit orange-brown planks in the Memory Card menu */
        u32 r = ((u32)(c & 31u) << 3) * 340u >> 8;
        u32 g = ((u32)((c >> 5) & 31u) << 3) * 420u >> 8;
        u32 b = ((u32)((c >> 10) & 31u) << 3) * 380u >> 8;
        cr[i] = (u8)(r > 235u ? 235u : r);
        cg[i] = (u8)(g > 156u ? 156u : g);
        cb[i] = (u8)(b > 72u  ? 72u  : b);
    }

    /* Sample horizontal plank strip from AsciT (x=0..63, y=32..55) -> 64x9 */
    for (int dy = 0; dy < CRASH_WOOD_H; dy++) {
        int sy = 34 + (dy * 18) / CRASH_WOOD_H;
        const u8 *row = tex + sy * 512;
        for (int dx = 0; dx < CRASH_WOOD_W; dx++) {
            u8 b = row[dx >> 1];
            u8 idx = (dx & 1) ? (b >> 4) : (b & 0x0Fu);
            u8 r = cr[idx], g = cg[idx], bl = cb[idx];
            /* Subtle top highlight & bottom bevel on plank thickness */
            if (dy == 0 || dy == CRASH_WOOD_H - 1) {
                r = (u8)(r >> 2); g = (u8)(g >> 2); bl = (u8)(bl >> 2);
            } else if (dy == 1) {
                r = (u8)((r * 310u > 65280u) ? 255u : (r * 310u) >> 8);
                g = (u8)((g * 310u > 65280u) ? 255u : (g * 310u) >> 8);
                bl = (u8)((bl * 310u > 65280u) ? 255u : (bl * 310u) >> 8);
            } else if (dy == CRASH_WOOD_H - 2) {
                r = (u8)((r * 170u) >> 8);
                g = (u8)((g * 170u) >> 8);
                bl = (u8)((bl * 170u) >> 8);
            }
            sWoodTile[dy][dx][0] = r;
            sWoodTile[dy][dx][1] = g;
            sWoodTile[dy][dx][2] = bl;
        }
    }
    sWoodReady = true;
}

static void crash_extract_stone_tile(const u8 *tex)
{
    /* 256-color CLUT at row 1 (bytes 512..1023) of Op1pT; stone block at x=0..31, y=64..95 */
    u8 clum[256];
    for (int i = 0; i < 256; i++) {
        u16 c = crash_rd_u16(tex + 512 + i * 2);
        u32 r = (u32)(c & 31u) << 3;
        u32 g = (u32)((c >> 5) & 31u) << 3;
        u32 b = (u32)((c >> 10) & 31u) << 3;
        clum[i] = (u8)((r * 77u + g * 150u + b * 29u) >> 8);
    }

    for (int dy = 0; dy < CRASH_STONE_H; dy++) {
        const u8 *row = tex + (64 + dy) * 512;
        for (int dx = 0; dx < CRASH_STONE_W; dx++) {
            u32 lum = (u32)clum[row[dx]];
            /* Cool dark Aztec temple slate-blue stone (keeps foreground gold/cards super legible) */
            u32 r = 10u + ((lum * 42u) >> 8);
            u32 g = 14u + ((lum * 54u) >> 8);
            u32 b = 20u + ((lum * 72u) >> 8);
            /* Subtle mortar seam on bottom/right edges */
            if (dx == 0 || dy == 0) {
                r += 4u; g += 5u; b += 6u;
            } else if (dx == CRASH_STONE_W - 1 || dy == CRASH_STONE_H - 1) {
                r = (r * 150u) >> 8;
                g = (g * 150u) >> 8;
                b = (b * 150u) >> 8;
            }
            sStoneTile[dy][dx][0] = (u8)(r > 255u ? 255u : r);
            sStoneTile[dy][dx][1] = (u8)(g > 255u ? 255u : g);
            sStoneTile[dy][dx][2] = (u8)(b > 255u ? 255u : b);
        }
    }
    sStoneReady = true;
}

static void crash_build_fallback_tiles(void)
{
    if (!sWoodReady) {
        for (int y = 0; y < CRASH_WOOD_H; y++) {
            for (int x = 0; x < CRASH_WOOD_W; x++) {
                int grain = ((x * 7 + y * 13) ^ (x >> 2)) & 15;
                int base_r = 146 + grain;
                int base_g = 86 + (grain >> 1);
                int base_b = 34 + (grain >> 2);
                if (y == 0 || y == CRASH_WOOD_H - 1) { base_r >>= 2; base_g >>= 2; base_b >>= 2; }
                else if (y == 1) { base_r += 28; base_g += 20; base_b += 10; }
                else if (y == CRASH_WOOD_H - 2) { base_r = (base_r * 2) / 3; base_g = (base_g * 2) / 3; base_b = (base_b * 2) / 3; }
                sWoodTile[y][x][0] = (u8)(base_r > 255 ? 255 : base_r);
                sWoodTile[y][x][1] = (u8)(base_g > 255 ? 255 : base_g);
                sWoodTile[y][x][2] = (u8)(base_b > 255 ? 255 : base_b);
            }
        }
        sWoodReady = true;
    }
    if (!sStoneReady) {
        for (int y = 0; y < CRASH_STONE_H; y++) {
            for (int x = 0; x < CRASH_STONE_W; x++) {
                int n = (((x * 19) ^ (y * 31) ^ (x * y)) & 15) - 7;
                int r = 24 + (n >> 1), g = 31 + (n >> 1), b = 42 + (n >> 1);
                if (x == 0 || y == 0) { r += 7; g += 8; b += 10; }
                else if (x == CRASH_STONE_W - 1 || y == CRASH_STONE_H - 1) { r -= 9; g -= 11; b -= 14; }
                sStoneTile[y][x][0] = (u8)(r < 6 ? 6 : r);
                sStoneTile[y][x][1] = (u8)(g < 8 ? 8 : g);
                sStoneTile[y][x][2] = (u8)(b < 12 ? 12 : b);
            }
        }
        sStoneReady = true;
    }
}

int ps1_game_hook_ui_load_font(const char *disc_path)
{
    if (sCrashFontReady) return 1;
    if (!disc_path || !disc_path[0]) {
        crash_build_fallback_tiles();
        return 0;
    }

    FILE *fp = fopen(disc_path, "rb");
    if (!fp) {
        crash_build_fallback_tiles();
        return 0;
    }

    /* Detect Mode2/2352 (.bin) vs 2048-byte ISO */
    u8 probe[12];
    int sec_size = 2048, data_off = 0;
    if (fread(probe, 1, 12, fp) == 12) {
        static const u8 kSync[12] = { 0x00,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0xFF,0x00 };
        if (memcmp(probe, kSync, 12) == 0) {
            sec_size = 2352;
            data_off = 24;
        }
    }

    u8 *chunk = (u8 *)malloc(65536u);
    if (!chunk) {
        fclose(fp);
        crash_build_fallback_tiles();
        return 0;
    }

    /* 1. Extract Fon0T (Memory Card Font) & AsciT (Wooden Planks) from S2/S000002D.NSF */
    u32 nsf2d_lba = 0;
    if (crash_iso_find_path(fp, sec_size, data_off, "S2", "S000002D.NSF", &nsf2d_lba)) {
        if (crash_read_disc_sectors(fp, sec_size, data_off, nsf2d_lba + CRASH_2D_SEC_FON0T, 32u, chunk)) {
            if (crash_rd_u16(chunk) == 0x1234u && crash_rd_u16(chunk + 2) == 1u &&
                crash_rd_u32(chunk + 4) == CRASH_EID_FON0T) {
                crash_extract_fon0t_glyphs(chunk);
                int cnt = 0;
                for (int i = 0; i < CRASH_FONT_SLOTS; i++) {
                    if (sCrashFont[i].loaded) cnt++;
                }
                sCrashFontReady = (cnt >= 36);
            }
        }
        if (crash_read_disc_sectors(fp, sec_size, data_off, nsf2d_lba + CRASH_2D_SEC_ASCIT, 32u, chunk)) {
            if (crash_rd_u16(chunk) == 0x1234u && crash_rd_u16(chunk + 2) == 1u &&
                crash_rd_u32(chunk + 4) == CRASH_EID_ASCIT) {
                crash_extract_wood_tile(chunk);
            }
        }
    }

    /* 2. Extract Op1pT (Aztec Stone Temple Block) from S1/S0000019.NSF */
    u32 nsf19_lba = 0;
    if (crash_iso_find_path(fp, sec_size, data_off, "S1", "S0000019.NSF", &nsf19_lba)) {
        if (crash_read_disc_sectors(fp, sec_size, data_off, nsf19_lba + CRASH_19_SEC_OP1PT, 32u, chunk)) {
            if (crash_rd_u16(chunk) == 0x1234u && crash_rd_u16(chunk + 2) == 1u &&
                crash_rd_u32(chunk + 4) == CRASH_EID_OP1PT) {
                crash_extract_stone_tile(chunk);
            }
        }
    }

    free(chunk);
    fclose(fp);
    crash_build_fallback_tiles();

#ifdef DEBUG_LOG
    pal_3ds_log("[CRASH-UI] Loaded disc assets: font=%d wood=%d stone=%d\n",
                sCrashFontReady ? 1 : 0, sWoodReady ? 1 : 0, sStoneReady ? 1 : 0);
#endif
    return sCrashFontReady ? 1 : 0;
}

int ps1_game_hook_ui_measure_char(char ch)
{
    if (!sCrashFontReady) return 6;
    if (ch == ' ') return 5;
    int slot = crash_char_to_slot(ch);
    if (slot >= 0 && sCrashFont[slot].loaded) {
        return (int)sCrashFont[slot].adv;
    }
    return 6;
}

int ps1_game_hook_ui_draw_char(u8 *fb, int x, int y, char ch,
                               u8 r, u8 g, u8 b, int shadow)
{
    if (!sCrashFontReady || !fb) return 0;
    if (ch == ' ') return 1;

    int slot = crash_char_to_slot(ch);
    if (slot < 0 || !sCrashFont[slot].loaded) return 0;

    const CrashGlyph *gl = &sCrashFont[slot];
    /* Authentic Crash Memory-Card vertical orange-gold gradient (lemon yellow -> Wumpa gold -> deep orange) */
    static const u8 kCrashR[CRASH_GLYPH_H] = { 255, 255, 255, 255, 255, 255, 252, 248, 242, 232, 218 };
    static const u8 kCrashG[CRASH_GLYPH_H] = { 246, 236, 222, 206, 188, 170, 152, 134, 118, 102,  86 };
    static const u8 kCrashB[CRASH_GLYPH_H] = {  76,  52,  34,  22,  14,  10,   8,   6,   4,   4,   2 };

    bool is_warm_gold = (r >= 200 && g >= 140 && b <= 140);

    for (int gy = 0; gy < CRASH_GLYPH_H; gy++) {
        int dy = y + gy;
        for (int gx = 0; gx < CRASH_GLYPH_W; gx++) {
            u8 a = gl->alpha[gy][gx];
            if (!a) continue;
            if (shadow) {
                pal_ui_blend_px(fb, x + gx + 1, dy + 1, 8, 6, 4, (u8)((a * 210u) >> 8));
            }
            u32 sh = (u32)gl->shade[gy][gx];
            if (sh < 42u) {
                /* Preserve Crash's crisp dark ink outline from Fon0T */
                pal_ui_blend_px(fb, x + gx, dy, 18, 12, 6, a);
            } else {
                /* Boost luminance (Fon0T interior gray is ~120..190) into crisp highlight */
                u32 mul = 135u + ((sh * 155u) >> 8);
                if (mul > 270u) mul = 270u;
                u32 pr, pg, pb;
                if (is_warm_gold) {
                    pr = ((u32)kCrashR[gy] * mul) >> 8;
                    pg = ((u32)kCrashG[gy] * mul) >> 8;
                    pb = ((u32)kCrashB[gy] * mul) >> 8;
                } else {
                    u32 grad = 255u - (u32)gy * 6u;
                    u32 m2 = (grad * mul) >> 8;
                    pr = ((u32)r * m2) >> 8;
                    pg = ((u32)g * m2) >> 8;
                    pb = ((u32)b * m2) >> 8;
                }
                if (pr > 255u) pr = 255u;
                if (pg > 255u) pg = 255u;
                if (pb > 255u) pb = 255u;
                pal_ui_blend_px(fb, x + gx, dy, (u8)pr, (u8)pg, (u8)pb, a);
            }
        }
    }
    return 1;
}

void ps1_game_hook_ui_free_font(void)
{
    memset(sCrashFont, 0, sizeof(sCrashFont));
    sCrashFontReady = false;
}

/* =========================================================================
 * Stone Temple Background & Wooden Plank Border Renderer
 * ========================================================================= */

static void crash_fill_stone_bg(u8 *fb, int x, int y, int w, int h)
{
    crash_build_fallback_tiles();
    int x0 = (x < 0) ? 0 : x;
    int y0 = (y < 0) ? 0 : y;
    int x1 = (x + w > CRASH_UI_FB_W) ? CRASH_UI_FB_W : (x + w);
    int y1 = (y + h > CRASH_UI_FB_H) ? CRASH_UI_FB_H : (y + h);
    for (int py = y0; py < y1; py++) {
        int ty = py & (CRASH_STONE_H - 1);
        /* Stagger alternating stone masonry rows by 16px */
        int row_shift = ((py >> 5) & 1) ? 16 : 0;
        for (int px = x0; px < x1; px++) {
            int tx = (px + row_shift) & (CRASH_STONE_W - 1);
            const u8 *c = sStoneTile[ty][tx];
            pal_ui_put_px(fb, px, py, c[0], c[1], c[2]);
        }
    }
}

static void crash_draw_wood_corner(u8 *fb, int cx, int cy)
{
    /* 11x11 mitered wooden corner plate with dark wood edge & warm brass nail stud */
    for (int dy = 0; dy < 11; dy++) {
        for (int dx = 0; dx < 11; dx++) {
            int px = cx + dx;
            int py = cy + dy;
            u8 r, g, b;
            if (dx == 0 || dy == 0 || dx == 10 || dy == 10) {
                r = 32; g = 16; b = 6;
            } else if (dx == 1 || dy == 1) {
                r = 216; g = 138; b = 56;
            } else if (dx == 9 || dy == 9) {
                r = 78; g = 38; b = 14;
            } else {
                int dist = iabs32(dx - 5) + iabs32(dy - 5);
                if (dist == 0) {
                    r = 255; g = 228; b = 128; /* brass nail specular */
                } else if (dist == 1) {
                    r = (dx + dy <= 10) ? 236 : 148;
                    g = (dx + dy <= 10) ? 182 : 98;
                    b = (dx + dy <= 10) ? 68  : 32;
                } else if (dist == 2) {
                    r = 68; g = 34; b = 12;
                } else {
                    const u8 *wc = sWoodTile[(dy * CRASH_WOOD_H) / 11][(dx * 3) & (CRASH_WOOD_W - 1)];
                    r = wc[0]; g = wc[1]; b = wc[2];
                }
            }
            pal_ui_put_px(fb, px, py, r, g, b);
        }
    }
}

int ps1_game_hook_ui_draw_frame(u8 *fb)
{
    if (!fb) return 0;
    crash_build_fallback_tiles();

    /* 1. Aztec Stone Temple Background across the entire 320x240 bottom screen */
    crash_fill_stone_bg(fb, 0, 0, CRASH_UI_FB_W, CRASH_UI_FB_H);

    /* 2. 9px-thick Wooden Plank Border (top/bottom horizontal, left/right vertical) */
    for (int x = 0; x < CRASH_UI_FB_W; x++) {
        int wx = x & (CRASH_WOOD_W - 1);
        for (int t = 0; t < CRASH_WOOD_H; t++) {
            const u8 *c = sWoodTile[t][wx];
            pal_ui_put_px(fb, x, t, c[0], c[1], c[2]);
            pal_ui_put_px(fb, x, CRASH_UI_FB_H - 1 - t, c[0], c[1], c[2]);
        }
        /* Subtle dark cast shadow inside the wooden frame */
        pal_ui_blend_px(fb, x, CRASH_WOOD_H, 0, 0, 0, 120);
        pal_ui_blend_px(fb, x, CRASH_UI_FB_H - 1 - CRASH_WOOD_H, 0, 0, 0, 100);
    }
    for (int y = 0; y < CRASH_UI_FB_H; y++) {
        int wy = y & (CRASH_WOOD_W - 1);
        for (int t = 0; t < CRASH_WOOD_H; t++) {
            const u8 *c = sWoodTile[t][wy];
            pal_ui_put_px(fb, t, y, c[0], c[1], c[2]);
            pal_ui_put_px(fb, CRASH_UI_FB_W - 1 - t, y, c[0], c[1], c[2]);
        }
        pal_ui_blend_px(fb, CRASH_WOOD_H, y, 0, 0, 0, 120);
        pal_ui_blend_px(fb, CRASH_UI_FB_W - 1 - CRASH_WOOD_H, y, 0, 0, 0, 100);
    }

    /* 3. Four riveted wooden corner brackets */
    crash_draw_wood_corner(fb, 0, 0);
    crash_draw_wood_corner(fb, CRASH_UI_FB_W - 11, 0);
    crash_draw_wood_corner(fb, 0, CRASH_UI_FB_H - 11);
    crash_draw_wood_corner(fb, CRASH_UI_FB_W - 11, CRASH_UI_FB_H - 11);

    return 1;
}

/* =========================================================================
 * Crash Bandicoot 1 Level Metadata, Live HUD, Level Atlas & Options Menu
 * ========================================================================= */

typedef enum {
    CRASH_GEM_NONE   = 0,
    CRASH_GEM_CLEAR  = 1,
    CRASH_GEM_GREEN  = 2,
    CRASH_GEM_ORANGE = 3,
    CRASH_GEM_BLUE   = 4,
    CRASH_GEM_RED    = 5,
    CRASH_GEM_PURPLE = 6,
    CRASH_GEM_YELLOW = 7,
} CrashGemType;

typedef struct {
    u8           level_id;   /* Internal SCUS-94900 NSD level ID */
    u8           island;     /* 0 = N. Sanity, 1 = Wumpa, 2 = Cortex */
    u8           box_total;  /* Total breakable crates in level (0 = boss/special) */
    u8           gem_type;   /* CrashGemType */
    s8           gem_bit;    /* Bit index in g_itemsBitmask1 (0..31), -1 if none */
    s8           key_bit;    /* Bit index in g_itemsBitmask1 (26=Key1, 27=Key2), -1 if none */
    const char  *name;       /* Full display name */
    const char  *short_name; /* Compact 14-char name for 2-column Atlas grid */
} CrashLevelMeta;

#define CRASH_NUM_ISLANDS          3
#define CRASH_NUM_TRACKED_LEVELS   32

static const char *const kCrashIslandNames[CRASH_NUM_ISLANDS] = {
    "N. SANITY ISLAND",
    "WUMPA ISLAND",
    "CORTEX ISLAND",
};

static const char *const kCrashIslandShort[CRASH_NUM_ISLANDS] = {
    "N. SANITY", "WUMPA", "CORTEX"
};

/* All 26 Gem/Key Levels + 6 Bosses for Crash Bandicoot (USA, SCUS-94900).
 * Bit indices in g_itemsBitmask1 (0x80061988, bits 0..31) & g_itemsBitmask2 (0x800619AC, 32+bit):
 *   g_itemsBitmask1: bits 1..29 (1-based map slot order, skipping boss slots 6, 11, 17, 22, 28)
 *   g_itemsBitmask2: bit 8 (40) = Key 1, bit 10 (42) = Whole Hog,
 *                    bit 18 (50) = Key 2, bit 20 (52) = Fumbling in the Dark */
static const CrashLevelMeta kCrashLevels[CRASH_NUM_TRACKED_LEVELS] = {
    /* --- Island 1: N. Sanity Island (8 gem levels) --- */
    { 0x09u, 0,  49, CRASH_GEM_CLEAR,   1, -1, "N. SANITY BEACH",   "N.SANITY BCH"  },
    { 0x0Cu, 0,  38, CRASH_GEM_CLEAR,   2, -1, "JUNGLE ROLLERS",    "JUNGLE ROLL"   },
    { 0x11u, 0,  26, CRASH_GEM_CLEAR,   3, -1, "THE GREAT GATE",    "GREAT GATE"    },
    { 0x0Eu, 0,  16, CRASH_GEM_CLEAR,   4, -1, "BOULDERS",          "BOULDERS"      },
    { 0x0Fu, 0,  14, CRASH_GEM_CLEAR,   5, -1, "UPSTREAM",          "UPSTREAM"      },
    { 0x15u, 0,  46, CRASH_GEM_CLEAR,   7, -1, "ROLLING STONES",    "ROLL STONES"   },
    { 0x14u, 0,  24, CRASH_GEM_CLEAR,   8, -1, "HOG WILD",          "HOG WILD"      },
    { 0x1Eu, 0,  42, CRASH_GEM_CLEAR,   9, -1, "NATIVE FORTRESS",   "NATIVE FORT"   },

    /* --- Island 2: Wumpa Island (7 gem levels) --- */
    { 0x18u, 1,  15, CRASH_GEM_CLEAR,  10, -1, "UP THE CREEK",      "UP THE CREEK"  },
    { 0x12u, 1,  31, CRASH_GEM_GREEN,  12, -1, "THE LOST CITY",     "LOST CITY"     },
    { 0x1Cu, 1,  67, CRASH_GEM_CLEAR,  13, -1, "TEMPLE RUINS",      "TEMPLE RUINS"  },
    { 0x20u, 1,  33, CRASH_GEM_CLEAR,  14, -1, "ROAD TO NOWHERE",   "RD NOWHERE"    },
    { 0x13u, 1,  35, CRASH_GEM_CLEAR,  15, -1, "BOULDER DASH",      "BOULDER DASH"  },
    { 0x1Au, 1,  50, CRASH_GEM_CLEAR,  16, 40, "SUNSET VISTA",      "SUNSET VISTA"  },
    { 0x16u, 1,  24, CRASH_GEM_CLEAR,  42, -1, "WHOLE HOG",         "WHOLE HOG"     },

    /* --- Island 3: Cortex Island (11 gem levels) --- */
    { 0x05u, 2,  33, CRASH_GEM_CLEAR,  18, -1, "HEAVY MACHINERY",   "HEAVY MACH."   },
    { 0x04u, 2,  41, CRASH_GEM_CLEAR,  19, -1, "CORTEX POWER",      "CORTEX POWER"  },
    { 0x03u, 2,  44, CRASH_GEM_ORANGE, 20, -1, "GENERATOR ROOM",    "GENERATOR RM"  },
    { 0x07u, 2,  26, CRASH_GEM_BLUE,   21, -1, "TOXIC WASTE",       "TOXIC WASTE"   },
    { 0x23u, 2,  18, CRASH_GEM_CLEAR,  23, -1, "THE HIGH ROAD",     "THE HIGH RD"   },
    { 0x22u, 2,  31, CRASH_GEM_RED,    24, -1, "SLIPPERY CLIMB",    "SLIPPRY CLMB"  },
    { 0x28u, 2,  15, CRASH_GEM_PURPLE, 25, -1, "LIGHTS OUT",        "LIGHTS OUT"    },
    { 0x1Du, 2, 112, CRASH_GEM_CLEAR,  26, 50, "JAWS OF DARKNESS",  "JAWS DARKNSS"  },
    { 0x06u, 2,  27, CRASH_GEM_CLEAR,  27, -1, "CASTLE MACHINERY",  "CASTLE MACH."  },
    { 0x29u, 2,  36, CRASH_GEM_YELLOW, 29, -1, "THE LAB",           "THE LAB"       },
    { 0x2Au, 2,  18, CRASH_GEM_CLEAR,  52, -1, "FUMBLING IN DARK",  "FUMBLING DRK"  },

    /* --- 6 Bosses (for HUD banner identification; not shown in Gem Atlas grid) --- */
    { 0x0Au, 0,   0, CRASH_GEM_NONE,   -1, -1, "PAPU PAPU",         "PAPU PAPU"     },
    { 0x17u, 1,   0, CRASH_GEM_NONE,   -1, -1, "RIPPER ROO",        "RIPPER ROO"    },
    { 0x21u, 1,   0, CRASH_GEM_NONE,   -1, -1, "KOALA KONG",        "KOALA KONG"    },
    { 0x08u, 2,   0, CRASH_GEM_NONE,   -1, -1, "PINSTRIPE",         "PINSTRIPE"     },
    { 0x1Bu, 2,   0, CRASH_GEM_NONE,   -1, -1, "DR. NITRUS BRIO",   "NITRUS BRIO"   },
    { 0x1Fu, 2,   0, CRASH_GEM_NONE,   -1, -1, "DR. NEO CORTEX",    "DR. CORTEX"    },
};

#define CRASH_NUM_ATLAS_LEVELS     26

typedef struct {
    bool valid;
    bool in_gameplay;
    bool is_map;
    bool is_3d_active;
    u32  level_id;
    u32  boxes_broken;
    u32  wumpa;
    u32  lives;
    u32  mask;
    u32  deaths_in_lvl;
    u32  tawna_tok;
    u32  brio_tok;
    u32  cortex_tok;
    u32  levels_unlocked;
    u32  items_mask1;
    u32  items_mask2;
    u32  saved_gems;
    u32  saved_pct;
} CrashUiState;

static CrashUiState sCrashUi;
static bool         sOptShowHud         = false; /* Opt-in Page 1 (default OFF) */
static bool         sOptShowAtlas       = false; /* Opt-in Page 2 (default OFF) */
static int          sUiActivePage       = 2;     /* 0 = Level HUD, 1 = Atlas, 2 = Options */
static int          sAtlasIsland        = 0;     /* 0..2 */
static int          sLastTrackedIsland  = -1;
static bool         sUiWidgetRegistered = false;
static bool         sForceUiPoll        = false;

static const CrashLevelMeta *crash_find_level(u32 level_id)
{
    for (int i = 0; i < CRASH_NUM_TRACKED_LEVELS; i++) {
        if ((u32)kCrashLevels[i].level_id == level_id) {
            return &kCrashLevels[i];
        }
    }
    return NULL;
}

static bool crash_has_gem(const CrashUiState *st, const CrashLevelMeta *m)
{
    if (!st || !m || m->gem_bit < 0 || m->gem_bit >= 64) return false;
    if (m->gem_bit < 32) {
        return ((st->items_mask1 >> (u32)m->gem_bit) & 1u) != 0u;
    }
    return ((st->items_mask2 >> (u32)(m->gem_bit - 32)) & 1u) != 0u;
}

static bool crash_has_key(const CrashUiState *st, const CrashLevelMeta *m)
{
    if (!st || !m || m->key_bit < 0 || m->key_bit >= 64) return false;
    if (m->key_bit < 32) {
        return ((st->items_mask1 >> (u32)m->key_bit) & 1u) != 0u;
    }
    return ((st->items_mask2 >> (u32)(m->key_bit - 32)) & 1u) != 0u;
}

static u32 crash_count_gems(const CrashUiState *st)
{
    if (!st) return 0u;
    u32 cnt = 0u;
    for (int i = 0; i < CRASH_NUM_ATLAS_LEVELS; i++) {
        if (crash_has_gem(st, &kCrashLevels[i])) cnt++;
    }
    if (st->saved_gems > cnt && st->saved_gems <= 26u) return st->saved_gems;
    return cnt;
}

static u32 crash_count_keys(const CrashUiState *st)
{
    if (!st) return 0u;
    u32 cnt = 0u;
    for (int i = 0; i < CRASH_NUM_ATLAS_LEVELS; i++) {
        if (crash_has_key(st, &kCrashLevels[i])) cnt++;
    }
    return cnt;
}

static u32 crash_calc_completion_pct(const CrashUiState *st)
{
    if (!st || !st->valid) return 0u;
    if (st->saved_pct > 0u && st->saved_pct <= 100u) return st->saved_pct;
    /* Crash 1 100% breakdown: 32 levels (~32%), 26 gems (~62%), 2 keys (~6%) */
    u32 lvls = (st->levels_unlocked > 1u) ? (st->levels_unlocked - 1u) : 0u;
    if (lvls > 32u) lvls = 32u;
    u32 gems = crash_count_gems(st);
    u32 keys = crash_count_keys(st);
    u32 pct = (lvls * 32u + 16u) / 32u + (gems * 62u + 13u) / 26u + keys * 3u;
    if (pct > 100u) pct = 100u;
    return pct;
}

/* -------------------------------------------------------------------------
 * Compact 5x7 Pixel Font & Primitive Drawing Helpers
 * ------------------------------------------------------------------------- */
static void crash_draw_hline(u8 *fb, int x0, int x1, int y, u8 r, u8 g, u8 b)
{
    for (int x = x0; x <= x1; x++) pal_ui_put_px(fb, x, y, r, g, b);
}

static void crash_draw_vline(u8 *fb, int x, int y0, int y1, u8 r, u8 g, u8 b)
{
    for (int y = y0; y <= y1; y++) pal_ui_put_px(fb, x, y, r, g, b);
}

static void crash_fill_rect(u8 *fb, int x, int y, int w, int h, u8 r, u8 g, u8 b)
{
    for (int py = y; py < y + h; py++) {
        for (int px = x; px < x + w; px++) {
            pal_ui_put_px(fb, px, py, r, g, b);
        }
    }
}

static void crash_draw_box(u8 *fb, int x, int y, int w, int h,
                           u8 fr, u8 fg, u8 fb_c,
                           u8 br, u8 bg, u8 bb)
{
    crash_fill_rect(fb, x + 1, y + 1, w - 2, h - 2, fr, fg, fb_c);
    crash_draw_hline(fb, x, x + w - 1, y, br, bg, bb);
    crash_draw_hline(fb, x, x + w - 1, y + h - 1, br, bg, bb);
    crash_draw_vline(fb, x, y, y + h - 1, br, bg, bb);
    crash_draw_vline(fb, x + w - 1, y, y + h - 1, br, bg, bb);
}

static void crash_draw_char_5x7(u8 *fb, int x, int y, char ch, u8 r, u8 g, u8 b)
{
    static const u8 k5x7[][7] = {
        {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, /* 0 */
        {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}, /* 1 */
        {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, /* 2 */
        {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E}, /* 3 */
        {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, /* 4 */
        {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}, /* 5 */
        {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, /* 6 */
        {0x1F,0x01,0x02,0x04,0x08,0x08,0x08}, /* 7 */
        {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, /* 8 */
        {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}, /* 9 */
        {0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}, /* A */
        {0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}, /* B */
        {0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}, /* C */
        {0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}, /* D */
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}, /* E */
        {0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}, /* F */
        {0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}, /* G */
        {0x11,0x11,0x11,0x1F,0x11,0x11,0x11}, /* H */
        {0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}, /* I */
        {0x07,0x02,0x02,0x02,0x02,0x12,0x0C}, /* J */
        {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* K */
        {0x10,0x10,0x10,0x10,0x10,0x10,0x1F}, /* L */
        {0x11,0x1B,0x15,0x15,0x11,0x11,0x11}, /* M */
        {0x11,0x19,0x15,0x13,0x11,0x11,0x11}, /* N */
        {0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}, /* O */
        {0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}, /* P */
        {0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}, /* Q */
        {0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}, /* R */
        {0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}, /* S */
        {0x1F,0x04,0x04,0x04,0x04,0x04,0x04}, /* T */
        {0x11,0x11,0x11,0x11,0x11,0x11,0x0E}, /* U */
        {0x11,0x11,0x11,0x11,0x11,0x0A,0x04}, /* V */
        {0x11,0x11,0x11,0x15,0x15,0x1B,0x11}, /* W */
        {0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}, /* X */
        {0x11,0x11,0x0A,0x04,0x04,0x04,0x04}, /* Y */
        {0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}, /* Z */
        {0x00,0x00,0x00,0x0E,0x00,0x00,0x00}, /* 36: - */
        {0x00,0x00,0x00,0x00,0x00,0x00,0x04}, /* 37: . */
        {0x00,0x04,0x00,0x00,0x00,0x04,0x00}, /* 38: : */
        {0x01,0x02,0x02,0x04,0x08,0x08,0x10}, /* 39: / */
        {0x18,0x19,0x02,0x04,0x08,0x13,0x03}, /* 40: % */
        {0x04,0x04,0x04,0x04,0x04,0x00,0x04}, /* 41: ! */
        {0x02,0x04,0x08,0x08,0x08,0x04,0x02}, /* 42: ( */
        {0x08,0x04,0x02,0x02,0x02,0x04,0x08}, /* 43: ) */
        {0x00,0x04,0x04,0x1F,0x04,0x04,0x00}, /* 44: + */
        {0x02,0x04,0x08,0x10,0x08,0x04,0x02}, /* 45: < */
        {0x08,0x04,0x02,0x01,0x02,0x04,0x08}, /* 46: > */
        {0x00,0x00,0x00,0x00,0x04,0x04,0x08}, /* 47: , */
        {0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}, /* 48: & */
    };
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    int gi = -1;
    if (ch >= '0' && ch <= '9') gi = ch - '0';
    else if (ch >= 'A' && ch <= 'Z') gi = 10 + (ch - 'A');
    else if (ch == '-') gi = 36;
    else if (ch == '.') gi = 37;
    else if (ch == ':') gi = 38;
    else if (ch == '/') gi = 39;
    else if (ch == '%') gi = 40;
    else if (ch == '!') gi = 41;
    else if (ch == '(') gi = 42;
    else if (ch == ')') gi = 43;
    else if (ch == '+') gi = 44;
    else if (ch == '<') gi = 45;
    else if (ch == '>') gi = 46;
    else if (ch == ',') gi = 47;
    else if (ch == '&') gi = 48;
    if (gi < 0) return;

    for (int gy = 0; gy < 7; gy++) {
        u8 row = k5x7[gi][gy];
        for (int gx = 0; gx < 5; gx++) {
            if (row & (0x10 >> gx)) {
                pal_ui_put_px(fb, x + gx, y + gy, r, g, b);
            }
        }
    }
}

static void crash_draw_str_small(u8 *fb, int x, int y, const char *s, u8 r, u8 g, u8 b, bool shadow)
{
    if (!s) return;
    while (*s) {
        char ch = *s++;
        if (ch != ' ') {
            if (shadow) crash_draw_char_5x7(fb, x + 1, y + 1, ch, 8, 6, 4);
            crash_draw_char_5x7(fb, x, y, ch, r, g, b);
        }
        x += 6;
    }
}

static int crash_measure_str_gold(const char *s)
{
    int w = 0;
    if (!s) return 0;
    while (*s) {
        char ch = *s++;
        if (sCrashFontReady && (ch == ' ' || crash_char_to_slot(ch) >= 0)) {
            w += ps1_game_hook_ui_measure_char(ch);
        } else {
            w += 6;
        }
    }
    return w;
}

static void crash_draw_str_gold(u8 *fb, int x, int y, const char *s, u8 r, u8 g, u8 b)
{
    if (!s) return;
    while (*s) {
        char ch = *s++;
        if (sCrashFontReady && ps1_game_hook_ui_draw_char(fb, x, y, ch, r, g, b, 1)) {
            x += ps1_game_hook_ui_measure_char(ch);
        } else {
            if (ch != ' ') {
                crash_draw_char_5x7(fb, x + 1, y + 3, ch, 10, 6, 4);
                crash_draw_char_5x7(fb, x, y + 2, ch, r, g, b);
            }
            x += 6;
        }
    }
}

static void crash_draw_progress_bar(u8 *fb, int x, int y, int w, int h,
                                    u32 cur, u32 max_v,
                                    u8 fr, u8 fg, u8 fb_c)
{
    crash_draw_box(fb, x, y, w, h, 14, 12, 10, 148, 96, 40);
    int inner_w = w - 2;
    int inner_h = h - 2;
    if (inner_w <= 0 || inner_h <= 0 || max_v == 0u) return;
    u32 clamped = (cur > max_v) ? max_v : cur;
    int fill_w = (int)((clamped * (u32)inner_w) / max_v);
    if (cur > 0u && fill_w == 0) fill_w = 1;
    for (int py = 0; py < inner_h; py++) {
        u32 mul = (py == 0) ? 255u : ((py == inner_h - 1) ? 160u : 225u);
        u8 rr = (u8)(((u32)fr * mul) >> 8);
        u8 gg = (u8)(((u32)fg * mul) >> 8);
        u8 bb = (u8)(((u32)fb_c * mul) >> 8);
        for (int px = 0; px < fill_w; px++) {
            pal_ui_put_px(fb, x + 1 + px, y + 1 + py, rr, gg, bb);
        }
    }
}

/* Color-coded Crash Gem diamond icon (collected = glowing filled, uncollected = dim hollow) */
static void crash_gem_rgb(u8 gem_type, u8 *r, u8 *g, u8 *b)
{
    switch (gem_type) {
    case CRASH_GEM_GREEN:  *r =  72; *g = 238; *b =  96; break;
    case CRASH_GEM_ORANGE: *r = 255; *g = 152; *b =  32; break;
    case CRASH_GEM_BLUE:   *r =  76; *g = 164; *b = 255; break;
    case CRASH_GEM_RED:    *r = 255; *g =  72; *b =  72; break;
    case CRASH_GEM_PURPLE: *r = 204; *g = 104; *b = 255; break;
    case CRASH_GEM_YELLOW: *r = 255; *g = 236; *b =  64; break;
    default:               *r = 228; *g = 236; *b = 248; break; /* Clear Gem */
    }
}

static void crash_draw_gem_icon(u8 *fb, int cx, int cy, u8 gem_type, bool collected)
{
    u8 r, g, b;
    crash_gem_rgb(gem_type, &r, &g, &b);
    for (int dy = -4; dy <= 4; dy++) {
        int span = 4 - iabs32(dy);
        for (int dx = -span; dx <= span; dx++) {
            bool edge = (iabs32(dx) == span);
            if (collected) {
                if (iabs32(dx) + iabs32(dy) <= 1) {
                    pal_ui_put_px(fb, cx + dx, cy + dy,
                                  (u8)((r + 255) >> 1), (u8)((g + 255) >> 1), (u8)((b + 255) >> 1));
                } else if (edge) {
                    pal_ui_put_px(fb, cx + dx, cy + dy, (u8)(r >> 1), (u8)(g >> 1), (u8)(b >> 1));
                } else {
                    pal_ui_put_px(fb, cx + dx, cy + dy, r, g, b);
                }
            } else {
                if (edge) {
                    pal_ui_put_px(fb, cx + dx, cy + dy, (u8)(r >> 1), (u8)(g >> 1), (u8)(b >> 1));
                } else {
                    pal_ui_put_px(fb, cx + dx, cy + dy, 20, 22, 28);
                }
            }
        }
    }
}

static void crash_draw_key_icon(u8 *fb, int x, int y, bool collected)
{
    u8 r = collected ? 255 : 96;
    u8 g = collected ? 214 : 84;
    u8 b = collected ?  48 : 54;
    /* Key bow (3x3 ring) + shaft + teeth */
    crash_draw_box(fb, x, y - 2, 4, 5, collected ? 168 : 22, collected ? 116 : 20, collected ? 20 : 18, r, g, b);
    crash_draw_hline(fb, x + 4, x + 9, y, r, g, b);
    pal_ui_put_px(fb, x + 7, y + 1, r, g, b);
    pal_ui_put_px(fb, x + 9, y + 1, r, g, b);
    pal_ui_put_px(fb, x + 9, y + 2, r, g, b);
}

static void crash_draw_aku_icon(u8 *fb, int cx, int cy, u32 mask)
{
    /* Stylized Aku Aku wooden mask + colorful feathers */
    u8 mr = (mask >= 3u) ? 255 : ((mask >= 1u) ? 186 : 86);
    u8 mg = (mask >= 3u) ? 218 : ((mask >= 1u) ? 114 : 74);
    u8 mb = (mask >= 3u) ?  56 : ((mask >= 1u) ?  44 : 62);
    /* Feathers */
    if (mask >= 1u) {
        crash_draw_vline(fb, cx - 3, cy - 5, cy - 3, 255, 76, 64);
        crash_draw_vline(fb, cx - 1, cy - 6, cy - 3, 255, 224, 56);
        crash_draw_vline(fb, cx + 1, cy - 6, cy - 3, 72, 224, 108);
        crash_draw_vline(fb, cx + 3, cy - 5, cy - 3, 76, 172, 255);
    }
    /* Mask face */
    crash_draw_box(fb, cx - 4, cy - 2, 9, 8, mr, mg, mb, 42, 24, 10);
    /* Glowing eyes */
    u8 er = (mask >= 2u) ? 255 : 224;
    u8 eg = (mask >= 2u) ? 248 : 210;
    u8 eb = (mask >= 2u) ? 112 : 120;
    if (mask > 0u) {
        pal_ui_put_px(fb, cx - 2, cy, er, eg, eb);
        pal_ui_put_px(fb, cx + 2, cy, er, eg, eb);
    }
}

/* -------------------------------------------------------------------------
 * SDMC Settings Persistence (CRASH_SDMC_ROOT "/crash_opts.cfg")
 * ------------------------------------------------------------------------- */
static void crash_opts_path(char *out, size_t cap)
{
    const char *dir = (sGameConfig.sdmc_dir && sGameConfig.sdmc_dir[0])
                    ? sGameConfig.sdmc_dir : CRASH_SDMC_ROOT;
    snprintf(out, cap, "%s/crash_opts.cfg", dir);
}

static void crash_opts_load(void)
{
    char path[128];
    crash_opts_path(path, sizeof(path));
    FILE *fp = fopen(path, "rb");
    if (!fp) return;
    char buf[64];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    for (size_t i = 0; i < n; i++) {
        if (buf[i] == 'I' && i + 2 < n && buf[i + 1] == '=') {
            sOptInterp60fps = (buf[i + 2] != '0');
        } else if (buf[i] == 'H' && i + 2 < n && buf[i + 1] == '=') {
            sOptShowHud = (buf[i + 2] != '0');
        } else if (buf[i] == 'A' && i + 2 < n && buf[i + 1] == '=') {
            sOptShowAtlas = (buf[i + 2] != '0');
        }
    }
}

static void crash_opts_save(void)
{
    char path[128];
    crash_opts_path(path, sizeof(path));
    FILE *fp = fopen(path, "wb");
    if (!fp) return;
    char buf[32];
    int len = snprintf(buf, sizeof(buf), "I=%d\nH=%d\nA=%d\n",
                       sOptInterp60fps ? 1 : 0,
                       sOptShowHud ? 1 : 0,
                       sOptShowAtlas ? 1 : 0);
    if (len > 0) fwrite(buf, 1, (size_t)len, fp);
    fclose(fp);
}

static void crash_draw_tab_bar(u8 *fb)
{
    /* Always show all 3 tabs across x=12..307 (w=296): LEVEL HUD | ATLAS | OPTIONS */
    static const int kTabX[3] = { 12, 112, 210 };
    static const int kTabW[3] = { 98,  96,  98 };
    static const char *const kTabLbl[3] = { "LEVEL HUD", "ATLAS", "OPTIONS" };

    for (int t = 0; t < 3; t++) {
        int tx = kTabX[t];
        int tw = kTabW[t];
        int ty = 38;
        int th = 20;
        bool active = (sUiActivePage == t);
        bool dimmed = (t == 0 && !sOptShowHud) || (t == 1 && !sOptShowAtlas);
        if (active) {
            crash_draw_box(fb, tx, ty, tw, th, 72, 42, 18, 255, 184, 44);
            crash_draw_hline(fb, tx + 2, tx + tw - 3, ty + 1, 255, 224, 92);
            crash_draw_hline(fb, tx + 2, tx + tw - 3, ty + th - 2, 138, 80, 28);
        } else {
            crash_draw_box(fb, tx, ty, tw, th,
                           dimmed ? 20 : 26, dimmed ? 17 : 22, dimmed ? 19 : 24,
                           dimmed ? 82 : 118, dimmed ? 58 : 82, dimmed ? 32 : 42);
        }
        int lw = crash_measure_str_gold(kTabLbl[t]);
        u8 tr = active ? 255 : (dimmed ? 124 : 186);
        u8 tg = active ? 214 : (dimmed ? 102 : 154);
        u8 tb = active ?  48 : (dimmed ?  74 : 108);
        crash_draw_str_gold(fb, tx + (tw - lw) / 2, ty + 5, kTabLbl[t], tr, tg, tb);
    }
}

static void crash_draw_disabled_notice(u8 *fb, const char *title)
{
    crash_draw_box(fb, 22, 100, 276, 72, 30, 22, 18, 176, 112, 44);
    int w1 = crash_measure_str_gold(title);
    crash_draw_str_gold(fb, 22 + (276 - w1) / 2, 113, title, 255, 214, 48);
    const char *m2 = "CURRENTLY DISABLED.";
    int w2 = (int)strlen(m2) * 6;
    crash_draw_str_small(fb, 22 + (276 - w2) / 2, 136, m2, 224, 198, 148, false);
    const char *m3 = "ENABLE IN THE OPTIONS MENU.";
    int w3 = (int)strlen(m3) * 6;
    crash_draw_str_small(fb, 22 + (276 - w3) / 2, 150, m3, 196, 170, 126, false);
}

/* -------------------------------------------------------------------------
 * Page 1: Live Level HUD (Opt-In)
 * ------------------------------------------------------------------------- */
static void crash_draw_live_hud(u8 *fb)
{
    char buf[48];
    const CrashLevelMeta *m = sCrashUi.valid ? crash_find_level(sCrashUi.level_id) : NULL;
    bool active_lvl = sCrashUi.valid && sCrashUi.in_gameplay && (m != NULL);

    /* --- Banner: Current Level / Map State + Aku Aku Mask Pill (y=61..88) --- */
    crash_draw_box(fb, 12, 61, 296, 27, 32, 22, 16, 176, 112, 44);
    if (active_lvl) {
        crash_draw_str_gold(fb, 18, 63, m->name, 255, 212, 48);
        crash_draw_str_small(fb, 18, 77, kCrashIslandNames[m->island], 210, 174, 120, true);
    } else if (sCrashUi.valid && sCrashUi.is_map) {
        crash_draw_str_gold(fb, 18, 63, "WUMPA ISLAND MAP", 255, 212, 48);
        crash_draw_str_small(fb, 18, 77, "SELECT A LEVEL TO PLAY", 196, 164, 118, true);
    } else {
        crash_draw_str_gold(fb, 18, 63, "TITLE / MENU", 255, 212, 48);
        crash_draw_str_small(fb, 18, 77, "ENTER A LEVEL FOR LIVE HUD", 196, 164, 118, true);
    }

    /* Aku Aku Mask Pill (x=218..303, y=64..85) */
    u32 mask = sCrashUi.valid ? sCrashUi.mask : 0u;
    if (mask > 3u) mask = 3u;
    u8 mr, mg, mb;
    const char *mlbl;
    if (mask >= 3u) {
        mr = 255; mg = 224; mb =  56; mlbl = "INVINC!";
    } else if (mask == 2u) {
        mr = 255; mg = 176; mb =  48; mlbl = "2 MASKS";
    } else if (mask == 1u) {
        mr = 132; mg = 232; mb = 112; mlbl = "1 MASK";
    } else {
        mr = 144; mg = 132; mb = 122; mlbl = "NONE";
    }
    crash_draw_box(fb, 218, 64, 86, 21, 22, 16, 14, mr, mg, mb);
    crash_draw_aku_icon(fb, 230, 75, mask);
    crash_draw_str_small(fb, 241, 66, "AKU AKU", 196, 170, 134, false);
    crash_draw_str_small(fb, 241, 75, mlbl, mr, mg, mb, true);

    /* --- Card 1: CRATES broken / total (x=12..157, y=92..136) --- */
    crash_draw_box(fb, 12, 92, 146, 44, 28, 22, 20, 152, 98, 42);
    crash_draw_str_small(fb, 18, 96, "CRATES", 216, 180, 128, false);
    if (active_lvl && m->box_total > 0u) {
        u32 brk = sCrashUi.boxes_broken;
        u32 tot = (u32)m->box_total;
        u32 rem = (tot > brk) ? (tot - brk) : 0u;
        if (rem == 0u) {
            crash_draw_str_small(fb, 86, 96, "ALL BROKEN!", 88, 245, 132, true);
        } else {
            snprintf(buf, sizeof(buf), "%u LEFT", (unsigned)rem);
            int rw = (int)strlen(buf) * 6;
            crash_draw_str_small(fb, 152 - rw, 96, buf, 255, 192, 84, true);
        }
        snprintf(buf, sizeof(buf), "%u/%u", (unsigned)brk, (unsigned)tot);
        crash_draw_str_gold(fb, 18, 108, buf, 255, 214, 48);
        crash_draw_progress_bar(fb, 18, 124, 134, 8, brk, tot,
                                (rem == 0u) ? 72 : 255,
                                (rem == 0u) ? 236 : 168,
                                (rem == 0u) ? 124 : 36);
    } else {
        crash_draw_str_gold(fb, 18, 108, "--", 164, 146, 128);
        crash_draw_progress_bar(fb, 18, 124, 134, 8, 0, 1, 255, 168, 36);
    }

    /* --- Card 2: NO-DEATH GEM & LEVEL STATUS (x=162..307, y=92..136) --- */
    crash_draw_box(fb, 162, 92, 146, 44, 28, 22, 20, 152, 98, 42);
    crash_draw_str_small(fb, 168, 96, "NO-DEATH GEM", 216, 180, 128, false);
    if (active_lvl && m->gem_type != CRASH_GEM_NONE) {
        bool eligible = (sCrashUi.deaths_in_lvl == 0u);
        bool earned = crash_has_gem(&sCrashUi, m);
        crash_draw_gem_icon(fb, 175, 113, m->gem_type, earned);
        if (earned) {
            crash_draw_str_small(fb, 185, 109, "GEM EARNED!", 88, 245, 132, true);
        } else if (eligible) {
            crash_draw_str_small(fb, 185, 109, "ELIGIBLE (0 DTH)", 92, 242, 144, true);
        } else {
            snprintf(buf, sizeof(buf), "LOST (%u DEATHS)", (unsigned)sCrashUi.deaths_in_lvl);
            crash_draw_str_small(fb, 185, 109, buf, 255, 104, 96, true);
        }
        if (m->key_bit >= 0) {
            bool k_got = crash_has_key(&sCrashUi, m);
            crash_draw_key_icon(fb, 169, 126, k_got);
            crash_draw_str_small(fb, 185, 123,
                                 k_got ? "KEY COLLECTED" : "KEY AVAILABLE",
                                 k_got ? 255 : 210, k_got ? 216 : 182, k_got ? 56 : 124, false);
        } else {
            const char *gkind = (m->gem_type == CRASH_GEM_CLEAR) ? "CLEAR GEM LEVEL" : "COLORED GEM LVL";
            crash_draw_str_small(fb, 168, 123, gkind, 186, 164, 136, false);
        }
    } else {
        crash_draw_str_small(fb, 168, 112, active_lvl ? "BOSS / SPECIAL" : "IDLE / MAP", 156, 142, 128, false);
    }

    /* --- Card 3: WUMPA FRUIT & LIVES (x=12..157, y=140..182) --- */
    crash_draw_box(fb, 12, 140, 146, 42, 28, 22, 20, 152, 98, 42);
    crash_draw_str_small(fb, 18, 144, "WUMPA", 255, 176, 68, false);
    crash_draw_str_small(fb, 94, 144, "LIVES", 216, 180, 128, false);
    crash_draw_vline(fb, 86, 144, 177, 92, 64, 34);
    snprintf(buf, sizeof(buf), "%u", (unsigned)(sCrashUi.valid ? sCrashUi.wumpa : 0u));
    crash_draw_str_gold(fb, 20, 157, buf, 255, 198, 44);
    crash_draw_str_small(fb, 52, 162, "/99", 176, 146, 112, false);
    snprintf(buf, sizeof(buf), "%u", (unsigned)(sCrashUi.valid ? sCrashUi.lives : 4u));
    crash_draw_str_gold(fb, 96, 157, buf, 255, 224, 72);

    /* --- Card 4: BONUS ROUND TOKENS (x=162..307, y=140..182) --- */
    crash_draw_box(fb, 162, 140, 146, 42, 28, 22, 20, 152, 98, 42);
    crash_draw_str_small(fb, 168, 144, "BONUS TOKENS", 216, 180, 128, false);
    {
        static const char *const kTokLbl[3] = { "TAWNA", "BRIO", "CORTX" };
        static const u8 kTokR[3] = { 255,  92, 255 };
        static const u8 kTokG[3] = { 164, 228, 212 };
        static const u8 kTokB[3] = { 216, 124,  56 };
        u32 toks[3] = {
            active_lvl ? sCrashUi.tawna_tok  : 0u,
            active_lvl ? sCrashUi.brio_tok   : 0u,
            active_lvl ? sCrashUi.cortex_tok : 0u,
        };
        for (int t = 0; t < 3; t++) {
            int ry = 154 + t * 9;
            crash_draw_str_small(fb, 168, ry, kTokLbl[t], kTokR[t], kTokG[t], kTokB[t], false);
            u32 tv = (toks[t] > 3u) ? 3u : toks[t];
            for (u32 p = 0; p < 3u; p++) {
                int px = 212 + (int)p * 13;
                bool lit = (p < tv);
                crash_draw_box(fb, px, ry, 10, 7,
                               lit ? kTokR[t] : 20, lit ? kTokG[t] : 18, lit ? kTokB[t] : 18,
                               lit ? 255 : 92, lit ? 242 : 76, lit ? 196 : 62);
            }
            snprintf(buf, sizeof(buf), "%u/3", (unsigned)tv);
            crash_draw_str_small(fb, 260, ry, buf, 224, 206, 168, false);
        }
    }

    /* --- Bottom Summary Bar (x=12..307, y=186..225) --- */
    u32 gems = crash_count_gems(&sCrashUi);
    u32 keys = crash_count_keys(&sCrashUi);
    u32 pct  = crash_calc_completion_pct(&sCrashUi);
    crash_draw_box(fb, 12, 186, 296, 39, 32, 22, 16, 176, 112, 44);
    crash_draw_str_small(fb, 18, 190, "GAME PROGRESS", 224, 192, 138, true);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)pct);
    int pw = crash_measure_str_gold(buf);
    crash_draw_str_gold(fb, 302 - pw, 188, buf, 255, 214, 48);
    crash_draw_progress_bar(fb, 18, 202, 284, 8, pct, 100u,
                            (pct >= 100u) ? 84 : 255,
                            (pct >= 100u) ? 242 : 176,
                            (pct >= 100u) ? 136 : 36);
    snprintf(buf, sizeof(buf), "GEMS %u/26    KEYS %u/2    LEVELS %u/32",
             (unsigned)gems, (unsigned)keys,
             (unsigned)(sCrashUi.levels_unlocked > 32u ? 32u : sCrashUi.levels_unlocked));
    int sw = (int)strlen(buf) * 6;
    crash_draw_str_small(fb, 12 + (296 - sw) / 2, 214, buf, 232, 208, 152, false);
}

/* -------------------------------------------------------------------------
 * Page 2: Level Atlas & Completion Tracker (Opt-In)
 * ------------------------------------------------------------------------- */
static void crash_draw_atlas(u8 *fb)
{
    char buf[48];
    int isl = sAtlasIsland;
    if (isl < 0 || isl >= CRASH_NUM_ISLANDS) isl = 0;

    /* --- Top Total Game Completion Bar (y=61..83) --- */
    u32 gems = crash_count_gems(&sCrashUi);
    u32 keys = crash_count_keys(&sCrashUi);
    u32 pct  = crash_calc_completion_pct(&sCrashUi);
    crash_draw_box(fb, 12, 61, 296, 22, 30, 22, 18, 168, 108, 44);
    snprintf(buf, sizeof(buf), "GEMS %u/26  KEYS %u/2", (unsigned)gems, (unsigned)keys);
    crash_draw_str_small(fb, 18, 65, buf, 236, 208, 148, true);
    snprintf(buf, sizeof(buf), "%u%%", (unsigned)pct);
    int pw = (int)strlen(buf) * 6;
    crash_draw_str_small(fb, 302 - pw, 65, buf, 255, 224, 72, true);
    crash_draw_progress_bar(fb, 18, 74, 284, 6, pct, 100u,
                            (pct >= 100u) ? 84 : 255,
                            (pct >= 100u) ? 242 : 176,
                            (pct >= 100u) ? 136 : 36);

    /* --- Island Selector Header with Prev/Next Touch Arrows (y=86..106) --- */
    crash_draw_box(fb, 12, 86, 26, 20, 56, 34, 16, 212, 142, 56);
    crash_draw_str_small(fb, 22, 92, "<", 255, 224, 72, true);

    crash_draw_box(fb, 41, 86, 238, 20, 34, 24, 18, 176, 114, 46);
    snprintf(buf, sizeof(buf), "%d/3 %s", isl + 1, kCrashIslandNames[isl]);
    int iw = crash_measure_str_gold(buf);
    crash_draw_str_gold(fb, 41 + (238 - iw) / 2, 90, buf, 255, 214, 48);

    crash_draw_box(fb, 282, 86, 26, 20, 56, 34, 16, 212, 142, 56);
    crash_draw_str_small(fb, 292, 92, ">", 255, 224, 72, true);

    /* --- 2-Column Per-Level Gem & Key Grid (y=109..203, up to 6 rows x 2 cols = 12 slots) --- */
    int indices[12];
    int count = 0;
    for (int i = 0; i < CRASH_NUM_ATLAS_LEVELS && count < 12; i++) {
        if ((int)kCrashLevels[i].island == isl) {
            indices[count++] = i;
        }
    }

    int rows = (count + 1) / 2;
    if (rows < 4) rows = 4;
    int row_h = (rows <= 4) ? 22 : ((rows == 5) ? 18 : 15);
    int gap_y = (rows <= 5) ? 1 : 1;

    for (int idx_i = 0; idx_i < count; idx_i++) {
        int col = idx_i & 1;
        int row = idx_i >> 1;
        int cx = (col == 0) ? 12 : 162;
        int cy = 109 + row * (row_h + gap_y);
        int cw = 146;
        const CrashLevelMeta *m = &kCrashLevels[indices[idx_i]];
        bool is_cur = sCrashUi.valid && sCrashUi.in_gameplay && (sCrashUi.level_id == m->level_id);
        bool got_gem = crash_has_gem(&sCrashUi, m);
        bool got_key = crash_has_key(&sCrashUi, m);

        if (is_cur) {
            crash_draw_box(fb, cx, cy, cw, row_h, 66, 38, 16, 255, 204, 52);
        } else {
            u8 bg_r = (row & 1) ? 26 : 22;
            u8 bg_g = (row & 1) ? 22 : 19;
            u8 bg_b = (row & 1) ? 24 : 22;
            crash_draw_box(fb, cx, cy, cw, row_h, bg_r, bg_g, bg_b, 86, 64, 42);
        }

        int mid_y = cy + row_h / 2;
        /* Color-coded Gem diamond */
        crash_draw_gem_icon(fb, cx + 8, mid_y, m->gem_type, got_gem);

        /* Level short name */
        u8 nr = is_cur ? 255 : (got_gem ? 244 : 186);
        u8 ng = is_cur ? 232 : (got_gem ? 232 : 172);
        u8 nb = is_cur ?  96 : (got_gem ? 188 : 154);
        crash_draw_str_small(fb, cx + 17, mid_y - 3, m->short_name, nr, ng, nb, is_cur);

        /* Key icon for Sunset Vista & Jaws of Darkness */
        if (m->key_bit >= 0) {
            crash_draw_key_icon(fb, cx + cw - 15, mid_y, got_key);
        }
    }

    /* --- Quick-Tap 3-Island Bar (y=206..225) --- */
    const CrashLevelMeta *cur_m = (sCrashUi.valid && sCrashUi.in_gameplay) ? crash_find_level(sCrashUi.level_id) : NULL;
    int cur_isl = cur_m ? (int)cur_m->island : -1;
    for (int i = 0; i < CRASH_NUM_ISLANDS; i++) {
        int bx = 12 + i * 100;
        int bw = (i == 2) ? 96 : 96;
        bool sel = (i == isl);
        bool here = (i == cur_isl);
        crash_draw_box(fb, bx, 206, bw, 19,
                       sel ? 68 : 26, sel ? 40 : 22, sel ? 18 : 24,
                       sel ? 255 : (here ? 196 : 108),
                       sel ? 192 : (here ? 156 :  78),
                       sel ?  48 : (here ?  88 :  42));
        int sw = (int)strlen(kCrashIslandShort[i]) * 6;
        crash_draw_str_small(fb, bx + (bw - sw) / 2, 212, kCrashIslandShort[i],
                             sel ? 255 : 196, sel ? 228 : 172, sel ? 84 : 138, sel);
    }
}

/* -------------------------------------------------------------------------
 * Page 3: Options Menu (Always Available)
 * ------------------------------------------------------------------------- */
static void crash_draw_opt_row(u8 *fb, int y, const char *title, const char *sub,
                               bool on, bool warn_3d)
{
    crash_draw_box(fb, 12, y, 296, 40, 30, 22, 18, 168, 108, 44);
    crash_draw_str_gold(fb, 20, y + 6, title, 255, 214, 48);
    crash_draw_str_small(fb, 20, y + 23, sub,
                         warn_3d ? 255 : 196,
                         warn_3d ? 196 : 168,
                         warn_3d ?  72 : 128, false);

    /* ON / OFF pill (x=232..298, y+7..y+33) */
    crash_draw_box(fb, 232, y + 7, 66, 26,
                   on ? 28 : 54, on ? 76 : 22, on ? 38 : 22,
                   on ? 88 : 224, on ? 240 : 96, on ? 128 : 88);
    const char *st = on ? "ON" : "OFF";
    int sw = crash_measure_str_gold(st);
    crash_draw_str_gold(fb, 232 + (66 - sw) / 2, y + 14, st,
                        on ? 112 : 255, on ? 255 : 128, on ? 144 : 120);
}

static void crash_draw_options(u8 *fb)
{
    bool is_3d = (pal_get_3d_slider() > 0.01f);

    /* Row 1: 60FPS INTERP (y=63..103) */
    const char *sub1 = is_3d ? "30FPS IN 3D (SLIDER UP)"
                             : (sOptInterp60fps ? "30HZ SIM + 60HZ RENDER (2D)"
                                                : "ORIGINAL 30 FPS MODE");
    crash_draw_opt_row(fb, 63, "60FPS INTERP", sub1, sOptInterp60fps, is_3d && sOptInterp60fps);

    /* Row 2: LEVEL HUD PAGE (y=108..148) */
    const char *sub2 = sOptShowHud ? "LIVE CRATES, WUMPA & TOKENS"
                                   : "HIDDEN (OPT-IN, ZERO POLLING)";
    crash_draw_opt_row(fb, 108, "LEVEL HUD PAGE", sub2, sOptShowHud, false);

    /* Row 3: LEVEL ATLAS PAGE (y=153..193) */
    const char *sub3 = sOptShowAtlas ? "26 GEMS, 2 KEYS & COMPLETION"
                                     : "HIDDEN (OPT-IN, ZERO POLLING)";
    crash_draw_opt_row(fb, 153, "LEVEL ATLAS PAGE", sub3, sOptShowAtlas, false);

    /* Footer Info Box (y=198..225) */
    crash_draw_box(fb, 12, 198, 296, 27, 22, 18, 16, 118, 82, 42);
    crash_draw_str_small(fb, 22, 203, "TAP ANY ROW TO TOGGLE. SAVED TO SD.", 224, 198, 138, false);
    crash_draw_str_small(fb, 22, 214, "PRESS L+R TO TOGGLE FPS COUNTER.", 186, 162, 128, false);
}

/* -------------------------------------------------------------------------
 * Single Registered Panel Widget (Draw + Touch Handler + 4 Hz Dirty-Gated Poll)
 * ------------------------------------------------------------------------- */
static void crash_ui_panel_draw(u8 *fb, int x, int y, int w, int h, void *user_data)
{
    (void)user_data;
    if (!fb) return;

    /* Preserve the Aztec stone temple background inside the widget region */
    crash_fill_stone_bg(fb, x, y, w, h);
    crash_draw_tab_bar(fb);

    if (sUiActivePage == 2) {
        crash_draw_options(fb);
    } else if (sUiActivePage == 0) {
        if (sOptShowHud) crash_draw_live_hud(fb);
        else             crash_draw_disabled_notice(fb, "LEVEL HUD OFF");
    } else {
        if (sOptShowAtlas) crash_draw_atlas(fb);
        else               crash_draw_disabled_notice(fb, "LEVEL ATLAS OFF");
    }
}

static void crash_ui_panel_tap(int tx, int ty, void *user_data)
{
    (void)user_data;
    bool changed = false;

    /* 1. Always-Visible 3-Tab Bar (y=36..60): LEVEL HUD | ATLAS | OPTIONS */
    if (ty >= 36 && ty <= 60 && tx >= 12 && tx <= 308) {
        int next_page = sUiActivePage;
        if (tx <= 110)      next_page = 0;
        else if (tx <= 208) next_page = 1;
        else                next_page = 2;
        if (next_page != sUiActivePage) {
            sUiActivePage = next_page;
            if ((sUiActivePage == 0 && sOptShowHud) || (sUiActivePage == 1 && sOptShowAtlas)) {
                sForceUiPoll = true;
            }
            changed = true;
        }
    } else if (sUiActivePage == 2) {
        /* 2. Options Page Toggles */
        if (tx >= 12 && tx <= 308 && ty >= 63 && ty <= 103) {
            sOptInterp60fps = !sOptInterp60fps;
            if (!sOptInterp60fps) sPrevValid = false;
            crash_opts_save();
            changed = true;
        } else if (tx >= 12 && tx <= 308 && ty >= 108 && ty <= 148) {
            sOptShowHud = !sOptShowHud;
            if (sOptShowHud) sForceUiPoll = true;
            crash_opts_save();
            changed = true;
        } else if (tx >= 12 && tx <= 308 && ty >= 153 && ty <= 193) {
            sOptShowAtlas = !sOptShowAtlas;
            if (sOptShowAtlas) sForceUiPoll = true;
            crash_opts_save();
            changed = true;
        }
    } else if (sUiActivePage == 1 && sOptShowAtlas) {
        /* 3. Atlas Island Prev/Next Arrows (y=84..108) */
        if (ty >= 84 && ty <= 108) {
            if (tx >= 10 && tx <= 42) {
                sAtlasIsland = (sAtlasIsland + CRASH_NUM_ISLANDS - 1) % CRASH_NUM_ISLANDS;
                changed = true;
            } else if (tx >= 278 && tx <= 310) {
                sAtlasIsland = (sAtlasIsland + 1) % CRASH_NUM_ISLANDS;
                changed = true;
            }
        }
        /* Atlas Quick-Tap 3-Island Bar (y=204..228) */
        if (ty >= 204 && ty <= 228 && tx >= 12 && tx <= 308) {
            int isl = (tx - 12) / 100;
            if (isl >= 0 && isl < CRASH_NUM_ISLANDS && isl != sAtlasIsland) {
                sAtlasIsland = isl;
                changed = true;
            }
        }
    }

    if (changed) {
        pal_ui_redraw_widgets();
    }
}

static void crash_ui_poll(Ps1Cpu *cpu, u32 vblank_ticks)
{
    if (!cpu || !sUiWidgetRegistered) return;
    /* Poll at 4 Hz (every 15 VBlanks) for zero frame-pacing overhead */
    if (!sForceUiPoll && (vblank_ticks % 15u) != 0u) return;
    sForceUiPoll = false;

    bool is_3d = (pal_get_3d_slider() > 0.01f);

    /* When both opt-in pages are disabled, skip all RAM polling; only track 3D slider badge */
    if (!sOptShowHud && !sOptShowAtlas) {
        if (is_3d != sCrashUi.is_3d_active) {
            sCrashUi.is_3d_active = is_3d;
            if (sUiActivePage == 2) {
                pal_ui_redraw_widgets();
            }
        }
        return;
    }

    CrashUiState next;
    memset(&next, 0, sizeof(next));
    next.valid        = true;
    next.is_3d_active = is_3d;

    uint32_t nsd = ps1_r32(cpu, CRASH_ADDR_NSD_PTR);
    if (is_valid_ram_ptr(nsd)) {
        next.level_id = ps1_r32(cpu, nsd + 4u);
    }
    next.is_map = (next.level_id == CRASH_LEVEL_MAP);
    next.in_gameplay = (next.level_id != 0u &&
                        next.level_id != CRASH_LEVEL_TITLE &&
                        next.level_id != CRASH_LEVEL_MAP &&
                        next.level_id != CRASH_LEVEL_ENDING &&
                        next.level_id != CRASH_LEVEL_MENU_56 &&
                        next.level_id != CRASH_LEVEL_MENU_57);

    uint32_t player      = ps1_r32(cpu, CRASH_ADDR_PLAYER_PTR);
    u32 raw_boxes        = ps1_r32(cpu, CRASH_ADDR_BOXES_BROKEN) >> 8;
    next.deaths_in_lvl   = ps1_r32(cpu, CRASH_ADDR_DEATHS_IN_LVL) >> 8;
    next.mask            = 0u;
    if (next.in_gameplay) {
        uint32_t pool = ps1_r32(cpu, CRASH_ADDR_GOOL_POOL);
        if (is_valid_ram_ptr(pool) && pool + CRASH_GOOL_POOL_COUNT * CRASH_GOOL_STRIDE <= 0x801FFFFCu) {
            for (int i = 0; i < CRASH_GOOL_POOL_COUNT; i++) {
                uint32_t a = pool + (uint32_t)i * CRASH_GOOL_STRIDE;
                if (ps1_r32(cpu, a + CRASH_GOOL_OFF_HANDLE_TYPE) == 1u &&
                    ps1_r32(cpu, a + CRASH_GOOL_OFF_SUBTYPE) == 0u) {
                    uint32_t glob = ps1_r32(cpu, a + CRASH_GOOL_OFF_GLOBAL);
                    if (is_valid_ram_ptr(glob) && ps1_r32(cpu, glob + 4u) == CRASH_EID_DOCTC) {
                        next.mask = ps1_r32(cpu, a + CRASH_DOCTC_OFF_MASK) >> 8;
                        break;
                    }
                }
            }
        }
    }
    if (next.in_gameplay && is_valid_ram_ptr(player)) {
        next.wumpa       = ps1_r32(cpu, player + CRASH_PLAYER_OFF_WUMPA) >> 8;
        next.lives       = ps1_r32(cpu, player + CRASH_PLAYER_OFF_LIVES) >> 8;
    } else {
        next.wumpa       = 0u;
        next.lives       = ps1_r32(cpu, CRASH_ADDR_LIVES) >> 8;
    }

    /* Track crates preserved across checkpoint deaths:
     * Crash 1 resets 0x80061984 to 0/1 on death, while 0x80057E6C holds the
     * pre-checkpoint crate count saved when the checkpoint crate was hit. */
    {
        static u32  sCpLevelId     = 0u;
        static u32  sLastDeaths    = 0u;
        static u32  sAccumCpBoxes  = 0u;
        static u32  sPendingCpBox  = 0u;
        static u32  sLastCpRaw     = 0u;
        static u32  sLastCpX       = 0u;
        static u32  sLastCpZ       = 0u;
        static bool sCpInit        = false;

        u32 cp_raw = ps1_r32(cpu, CRASH_ADDR_CP_BOXES);
        u32 cp_x   = ps1_r32(cpu, CRASH_ADDR_CP_BUF);
        u32 cp_z   = ps1_r32(cpu, CRASH_ADDR_CP_BUF + 8u);

        if (!next.in_gameplay) {
            sCpInit       = false;
            sCpLevelId    = 0u;
            sAccumCpBoxes = 0u;
            sPendingCpBox = 0u;
            sLastDeaths   = 0u;
            next.boxes_broken = 0u;
        } else {
            if (!sCpInit || next.level_id != sCpLevelId ||
                (next.deaths_in_lvl == 0u && sLastDeaths > 0u)) {
                sCpInit       = true;
                sCpLevelId    = next.level_id;
                sAccumCpBoxes = 0u;
                sPendingCpBox = 0u;
                sLastDeaths   = next.deaths_in_lvl;
                sLastCpRaw    = cp_raw;
                sLastCpX      = cp_x;
                sLastCpZ      = cp_z;
            } else {
                if (cp_raw != sLastCpRaw || cp_x != sLastCpX || cp_z != sLastCpZ) {
                    sLastCpRaw = cp_raw;
                    sLastCpX   = cp_x;
                    sLastCpZ   = cp_z;
                    u32 cp_cnt = cp_raw >> 8;
                    if (cp_cnt <= 255u) {
                        sPendingCpBox = cp_cnt;
                    }
                }
                if (next.deaths_in_lvl > sLastDeaths) {
                    sAccumCpBoxes += sPendingCpBox;
                    sPendingCpBox = 0u;
                    sLastDeaths   = next.deaths_in_lvl;
                }
            }
            next.boxes_broken = sAccumCpBoxes + raw_boxes;
        }
    }

    next.tawna_tok       = ps1_r32(cpu, CRASH_ADDR_TAWNA_TOK) >> 8;
    next.brio_tok        = ps1_r32(cpu, CRASH_ADDR_BRIO_TOK) >> 8;
    next.cortex_tok      = ps1_r32(cpu, CRASH_ADDR_CORTEX_TOK) >> 8;
    next.levels_unlocked = ps1_r32(cpu, CRASH_ADDR_LVLS_UNLOCKED);
    next.items_mask1     = ps1_r32(cpu, CRASH_ADDR_ITEMS_MASK1);
    next.items_mask2     = ps1_r32(cpu, CRASH_ADDR_ITEMS_MASK2);
    next.saved_gems      = ps1_r32(cpu, CRASH_ADDR_SAVED_GEMS);
    next.saved_pct       = ps1_r32(cpu, CRASH_ADDR_SAVED_PCT);

    if (next.wumpa > 99u) next.wumpa = 99u;
    if (next.lives > 99u) next.lives = 99u;
    if (next.mask > 3u)   next.mask  = 3u;
    if (next.tawna_tok > 3u)  next.tawna_tok  = 3u;
    if (next.brio_tok > 3u)   next.brio_tok   = 3u;
    if (next.cortex_tok > 3u) next.cortex_tok = 3u;

    /* Auto-follow current island when entering a playable level */
    if (next.in_gameplay) {
        const CrashLevelMeta *m = crash_find_level(next.level_id);
        if (m && (int)m->island != sLastTrackedIsland) {
            sLastTrackedIsland = (int)m->island;
            sAtlasIsland = (int)m->island;
        }
    }

    /* Dirty-flag gate: redraw ONLY when visible state actually changes */
    if (memcmp(&next, &sCrashUi, sizeof(CrashUiState)) != 0) {
        bool slider_only = (next.is_3d_active != sCrashUi.is_3d_active);
        sCrashUi = next;
        if (sUiActivePage != 2 || slider_only) {
            pal_ui_redraw_widgets();
        }
    }
}

void ps1_game_hook_on_boot(Ps1Cpu *cpu, int boot_disc)
{
    (void)cpu;
    (void)boot_disc;
    if (!sUiWidgetRegistered) {
        memset(&sCrashUi, 0, sizeof(sCrashUi));
        crash_opts_load();
        /* Default to Options when both opt-in pages are off; otherwise first enabled page */
        if (sOptShowHud)        sUiActivePage = 0;
        else if (sOptShowAtlas) sUiActivePage = 1;
        else                    sUiActivePage = 2;
        sAtlasIsland       = 0;
        sLastTrackedIsland = -1;
        sForceUiPoll       = true;
        pal_ui_register_widget(12, 38, 296, 190, crash_ui_panel_draw, crash_ui_panel_tap, NULL);
        sUiWidgetRegistered = true;
        pal_ui_redraw_widgets();
    }
}
