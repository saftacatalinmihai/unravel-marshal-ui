#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"

/* ============================================================================
 * ORBITAL // UNRAVEL — Visualizer Main Screen + Roguelike Game Mode
 * ============================================================================
 * - Main Screen: Interactive Bret Victor + Seduce procedural visualization
 *   driven live by Marshal, with a "PLAY // ORBITAL UNRAVEL" button.
 * - Game Mode: Vector orbital roguelike using the same live Marshal config!
 *   Sculpt your orbital array on the main screen, then take it into combat.
 */

#define MAX_ENEMIES    96
#define MAX_BULLETS    160
#define MAX_EBULLETS   120
#define MAX_GEMS       160
#define MAX_PARTICLES  260
#define MAX_FLOAT_TXT  48

typedef enum {
    SCREEN_VISUALIZER = 0,
    SCREEN_GAME
} AppScreen;

typedef enum {
    ENEMY_CHASER = 0,
    ENEMY_SPLITTER,
    ENEMY_SHOOTER,
    ENEMY_BOSS
} EnemyKind;

typedef struct {
    bool      alive;
    EnemyKind kind;
    Vector2   pos;
    Vector2   vel;
    float     hp, max_hp;
    float     radius;
    float     shoot_cd;
    float     hit_flash;
    float     rot;
} Enemy;

typedef struct {
    bool    alive;
    Vector2 pos;
    Vector2 vel;
    float   life;
    float   dmg;
    Color   col;
} Bullet;

typedef struct {
    bool    alive;
    Vector2 pos;
    Vector2 vel;
    int     value;
    bool    is_heal;
    float   life;
} Gem;

typedef struct {
    bool    alive;
    Vector2 pos;
    Vector2 vel;
    float   life, max_life;
    float   size;
    Color   col;
} Particle;

typedef struct {
    bool    alive;
    Vector2 pos;
    float   life;
    char    text[32];
    Color   col;
} FloatText;

typedef enum {
    UPG_BLADE_COUNT = 0,
    UPG_BLADE_SIZE,
    UPG_FIRE_RATE,
    UPG_OUTER_SAT,
    UPG_WAVE_LOBES,
    UPG_SHIP_SPEED,
    UPG_PULSE_DEPTH,
    UPG_MAX_HP,
    UPG_COUNT
} UpgradeKind;

typedef enum {
    DM_NONE = 0,
    DM_ORBIT_RADIUS,
    DM_NODE_SIZE,
    DM_ORBIT_SPEED,
    DM_PULSE_AMP,
    DM_WAVE_AMP,
    DM_OUTER_RADIUS
} DirectManipMode;

typedef struct {
    bool        initialized;
    AppScreen   screen;
    bool        paused;
    bool        game_over;

    /* Player */
    Vector2     player_pos;
    Vector2     player_vel;
    float       hp, max_hp;
    float       invuln_timer;
    float       dash_timer;
    float       dash_cd;
    float       fire_cd;
    float       wave_hit_cd;

    /* Progression */
    int         level;
    int         xp, xp_next;
    int         wave;
    int         score, best_score;
    int         kills;
    float       wave_timer;
    float       spawn_cd;
    bool        boss_active;

    /* Seduce Radial Level-Up Draft */
    bool        levelup_open;
    float       levelup_anim;
    UpgradeKind choices[3];

    /* Direct Manipulation (Visualizer & Pause Sculpt) */
    DirectManipMode dm_active;
    DirectManipMode dm_hover;
    int             dm_node_idx;
    Vector2         dm_anchor;

    /* Juice */
    float       shake;
    float       hit_stop;

    /* Pools */
    Enemy       enemies[MAX_ENEMIES];
    Bullet      bullets[MAX_BULLETS];
    Bullet      ebullets[MAX_EBULLETS];
    Gem         gems[MAX_GEMS];
    Particle    particles[MAX_PARTICLES];
    FloatText   floats[MAX_FLOAT_TXT];
} GameState;

#define MAX_BEAT_RINGS 12
#define AUDIO_SCOPE_N  128

typedef struct {
    bool  alive;
    float radius;
    float max_radius;
    float alpha;
    float thickness;
    Color col;
} BeatRing;

typedef struct {
    float    kick;
    float    snare;
    float    hat;
    float    lead;
    float    arp;
    float    bass;
    float    crash;
    float    energy;
    int      step;
    int      section;
    float    scope[AUDIO_SCOPE_N];
    BeatRing rings[MAX_BEAT_RINGS];
} AudioReact;

static GameState  g = { 0 };
static AudioReact g_audio = { 0 };

static void spawn_beat_ring(float start_r, float max_r, float thickness, Color col)
{
    for (int i = 0; i < MAX_BEAT_RINGS; i++)
    {
        if (!g_audio.rings[i].alive)
        {
            g_audio.rings[i].alive = true;
            g_audio.rings[i].radius = start_r;
            g_audio.rings[i].max_radius = max_r;
            g_audio.rings[i].alpha = 1.0f;
            g_audio.rings[i].thickness = thickness;
            g_audio.rings[i].col = col;
            break;
        }
    }
}

static void update_and_draw_beat_rings(Vector2 center, float dt)
{
    for (int i = 0; i < MAX_BEAT_RINGS; i++)
    {
        BeatRing *r = &g_audio.rings[i];
        if (!r->alive) continue;
        r->radius += (r->max_radius - r->radius) * fminf(dt * 4.5f, 1.0f) + 90.0f * dt;
        r->alpha = mrui_clampf(1.0f - (r->radius / r->max_radius), 0.0f, 1.0f);
        if (r->radius >= r->max_radius || r->alpha <= 0.01f)
        {
            r->alive = false;
            continue;
        }
        Color c = r->col;
        c.a = (unsigned char)(155.0f * r->alpha * r->alpha);
        DrawRing(center, r->radius - r->thickness * 0.5f, r->radius + r->thickness * 0.5f, 0.0f, 360.0f, 64, c);
    }
}

static void draw_circular_oscilloscope(Vector2 center, float base_r, float amp, Color col)
{
    Vector2 prev = { 0 };
    for (int i = 0; i <= AUDIO_SCOPE_N; i++)
    {
        int idx = i % AUDIO_SCOPE_N;
        float theta = ((float)i / (float)AUDIO_SCOPE_N) * 2.0f * PI;
        float r = base_r + g_audio.scope[idx] * amp;
        Vector2 pt = { center.x + cosf(theta) * r, center.y + sinf(theta) * r };
        if (i > 0)
            DrawLineEx(prev, pt, 1.4f, col);
        prev = pt;
    }
}

/* ---------- Marshal Config Schema (shared between Visualizer & Game) ---------- */

static void ensure_config_members(MarshalHandleHeader *h)
{
    MarshalAccessReturnCode err;

    marshal_text_root_get(h, "title", "", &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        marshal_text_root_set_create_detailed(
            h, "title", "ORBITAL // UNRAVEL",
            MARSHAL_MEMBER_UNIT_NAME, 64,
            "Title banner text", NULL, FALSE
        );
    }

    marshal_enum_slot_root_get(h, "shape_mode", &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        char *names[4] = { "Orbs", "Blades", "Stars", "Rings" };
        uint8 vals[4]  = { 0, 1, 2, 3 };
        MarshalTypeID e = marshal_enum_allocate(h, "BladeShape", 4, names, vals, MARSHAL_TYPE_UINT8);
        marshal_enum_slot_root_set_create_detailed(h, "shape_mode", 2, e, MARSHAL_MEMBER_UNIT_NONE, "Orbital node shape", 2);
    }

    marshal_int32_root_get(h, "count", 0, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 r[2] = { 1, 64 }, d = 12;
        marshal_int32_root_set_create_detailed(h, "count", d, MARSHAL_MEMBER_UNIT_NONE, "Orbiting blade / node count", r, &d);
    }

    marshal_int32_root_get(h, "sides", 0, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 r[2] = { 3, 12 }, d = 6;
        marshal_int32_root_set_create_detailed(h, "sides", d, MARSHAL_MEMBER_UNIT_NONE, "Polygon / star vertex count", r, &d);
    }

    marshal_real32_root_get(h, "orbit_radius", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 42.0f, 260.0f }, d = 140.0f;
        marshal_real32_root_set_create_detailed(h, "orbit_radius", d, MARSHAL_MEMBER_UNIT_NONE, "Primary orbit radius", r, &d);
    }

    marshal_real32_root_get(h, "element_size", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 6.0f, 44.0f }, d = 16.0f;
        marshal_real32_root_set_create_detailed(h, "element_size", d, MARSHAL_MEMBER_UNIT_NONE, "Node / blade radius", r, &d);
    }

    marshal_real32_root_get(h, "speed", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { -6.0f, 6.0f }, d = 1.4f;
        marshal_real32_root_set_create_detailed(h, "speed", d, MARSHAL_MEMBER_UNIT_NONE, "Orbit rotation speed (rad/s)", r, &d);
    }

    marshal_real32_root_get(h, "pulse_amp", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.0f, 50.0f }, d = 14.0f;
        marshal_real32_root_set_create_detailed(h, "pulse_amp", d, MARSHAL_MEMBER_UNIT_NONE, "Harmonic breathing depth", r, &d);
    }

    marshal_int32_root_get(h, "wave_freq", 0, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 r[2] = { 0, 12 }, d = 5;
        marshal_int32_root_set_create_detailed(h, "wave_freq", d, MARSHAL_MEMBER_UNIT_NONE, "Inner harmonic wave lobes", r, &d);
    }

    marshal_real32_root_get(h, "wave_amp", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 12.0f, 150.0f }, d = 72.0f;
        marshal_real32_root_set_create_detailed(h, "wave_amp", d, MARSHAL_MEMBER_UNIT_NONE, "Inner harmonic wave radius", r, &d);
    }

    marshal_int32_root_get(h, "outer_count", 0, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 r[2] = { 0, 24 }, d = 6;
        marshal_int32_root_set_create_detailed(h, "outer_count", d, MARSHAL_MEMBER_UNIT_NONE, "Outer satellite count", r, &d);
    }

    marshal_real32_root_get(h, "outer_radius", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 100.0f, 360.0f }, d = 230.0f;
        marshal_real32_root_set_create_detailed(h, "outer_radius", d, MARSHAL_MEMBER_UNIT_NONE, "Outer satellite ring radius", r, &d);
    }

    marshal_real32_root_get(h, "outer_speed", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { -6.0f, 6.0f }, d = -0.65f;
        marshal_real32_root_set_create_detailed(h, "outer_speed", d, MARSHAL_MEMBER_UNIT_NONE, "Outer ring angular speed", r, &d);
    }

    marshal_int32_root_get(h, "star_count", 0, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 r[2] = { 0, 160 }, d = 75;
        marshal_int32_root_set_create_detailed(h, "star_count", d, MARSHAL_MEMBER_UNIT_NONE, "Ambient starfield count", r, &d);
    }

    marshal_real32_root_get(h, "star_drift", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.0f, 2.5f }, d = 0.55f;
        marshal_real32_root_set_create_detailed(h, "star_drift", d, MARSHAL_MEMBER_UNIT_NONE, "Starfield drift & twinkle", r, &d);
    }

    marshal_real32_root_get(h, "ship_speed", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 120.0f, 520.0f }, d = 275.0f;
        marshal_real32_root_set_create_detailed(h, "ship_speed", d, MARSHAL_MEMBER_UNIT_NONE, "Game: core ship speed", r, &d);
    }

    marshal_real32_root_get(h, "fire_rate", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.5f, 16.0f }, d = 3.8f;
        marshal_real32_root_set_create_detailed(h, "fire_rate", d, MARSHAL_MEMBER_UNIT_NONE, "Game: plasma bolts/sec", r, &d);
    }

    marshal_real32_root_get(h, "enemy_speed", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 30.0f, 260.0f }, d = 92.0f;
        marshal_real32_root_set_create_detailed(h, "enemy_speed", d, MARSHAL_MEMBER_UNIT_NONE, "Game: base hostile speed", r, &d);
    }

    float tmp_rgb[3];
    if (marshal_real32_root_vector_get(h, "color_rgb", tmp_rgb, 3) == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.0f, 1.0f }, d[3] = { 0.28f, 0.84f, 1.00f };
        marshal_real32_root_vector_set_create_detailed(h, "color_rgb", d, 3, MARSHAL_MEMBER_UNIT_NONE, "Core emission color", r, d);
    }

    boolean b_true = TRUE;
    marshal_boolean_root_get(h, "rainbow", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "rainbow", TRUE, MARSHAL_MEMBER_UNIT_NONE, "Spectral hue spread", &b_true);

    marshal_boolean_root_get(h, "show_trails", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "show_trails", TRUE, MARSHAL_MEMBER_UNIT_NONE, "Harmonic chord web", &b_true);

    marshal_boolean_root_get(h, "auto_fire", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "auto_fire", TRUE, MARSHAL_MEMBER_UNIT_NONE, "Game: auto-aim nearest hostile", &b_true);

    marshal_boolean_root_get(h, "show_wave", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "show_wave", TRUE, MARSHAL_MEMBER_UNIT_NONE, "Inner harmonic wave", &b_true);

    marshal_boolean_root_get(h, "show_grid", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "show_grid", TRUE, MARSHAL_MEMBER_UNIT_NONE, "Polar radar grid", &b_true);

    marshal_boolean_root_get(h, "music_enabled", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "music_enabled", TRUE, MARSHAL_MEMBER_UNIT_NONE, "Chiptune synthesizer (M)", &b_true);

    marshal_real32_root_get(h, "music_volume", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.0f, 1.0f }, d = 0.38f;
        marshal_real32_root_set_create_detailed(h, "music_volume", d, MARSHAL_MEMBER_UNIT_NONE, "Chiptune master volume", r, &d);
    }
}

static MarshalHandleHeader *create_default_config(void)
{
    MarshalHandleHeader *h = marshal_handle_create_root(
        8192, "OrbitalConfig", MARSHAL_STRUCT_UNIT_NONE, "Live Visualizer & Roguelike Marshal config"
    );
    ensure_config_members(h);
    return h;
}

static void get_float_range(MarshalHandleHeader *h, const char *name, float def_lo, float def_hi, float *lo, float *hi)
{
    MarshalStructMembersHandle mh;
    MarshalStructMember members[MRUI_MAX_MEMBERS];
    uint mc = 0;
    if (marshal_struct_get(h, MARSHAL_TYPE_ROOT_STRUCT, NULL, NULL, NULL, NULL, &mc, &mh))
    {
        if (mc > MRUI_MAX_MEMBERS) mc = MRUI_MAX_MEMBERS;
        marshal_struct_members(mh, members, mc, 0);
        for (uint i = 0; i < mc; i++)
        {
            if (members[i].name && strcmp(members[i].name, name) == 0 && members[i].has_range)
            {
                if (members[i].range.float32_type[1] > members[i].range.float32_type[0])
                {
                    *lo = members[i].range.float32_type[0];
                    *hi = members[i].range.float32_type[1];
                    return;
                }
            }
        }
    }
    *lo = def_lo;
    *hi = def_hi;
}

static void get_int_range(MarshalHandleHeader *h, const char *name, int32 def_lo, int32 def_hi, int32 *lo, int32 *hi)
{
    MarshalStructMembersHandle mh;
    MarshalStructMember members[MRUI_MAX_MEMBERS];
    uint mc = 0;
    if (marshal_struct_get(h, MARSHAL_TYPE_ROOT_STRUCT, NULL, NULL, NULL, NULL, &mc, &mh))
    {
        if (mc > MRUI_MAX_MEMBERS) mc = MRUI_MAX_MEMBERS;
        marshal_struct_members(mh, members, mc, 0);
        for (uint i = 0; i < mc; i++)
        {
            if (members[i].name && strcmp(members[i].name, name) == 0 && members[i].has_range)
            {
                if (members[i].range.int32_type[1] > members[i].range.int32_type[0])
                {
                    *lo = members[i].range.int32_type[0];
                    *hi = members[i].range.int32_type[1];
                    return;
                }
            }
        }
    }
    *lo = def_lo;
    *hi = def_hi;
}

/* ---------- Contextual Groups for Ctrl + Right-Click ---------- */

static const char *const GRP_NODE_MEMBERS[]  = { "shape_mode", "element_size", "sides", "count", "color_rgb" };
static const char *const GRP_ORBIT_MEMBERS[] = { "orbit_radius", "speed", "pulse_amp", "count" };
static const char *const GRP_WAVE_MEMBERS[]  = { "show_wave", "wave_freq", "wave_amp", "color_rgb" };
static const char *const GRP_SAT_MEMBERS[]   = { "outer_count", "outer_radius", "outer_speed", "color_rgb" };
static const char *const GRP_GAME_MEMBERS[]  = { "ship_speed", "fire_rate", "enemy_speed", "auto_fire" };
static const char *const GRP_ARENA_MEMBERS[] = { "title", "show_trails", "show_grid", "star_count", "music_enabled", "music_volume" };

static const MarshalUiContextGroup APP_GROUPS[] = {
    { "NODES",      GRP_NODE_MEMBERS,  5 }, /* 0 */
    { "ORBIT",      GRP_ORBIT_MEMBERS, 4 }, /* 1 */
    { "WAVE",       GRP_WAVE_MEMBERS,  4 }, /* 2 */
    { "SATELLITES", GRP_SAT_MEMBERS,   4 }, /* 3 */
    { "COMBAT",     GRP_GAME_MEMBERS,  4 }, /* 4 */
    { "ARENA",      GRP_ARENA_MEMBERS, 6 }, /* 5 */
};

typedef struct {
    MarshalHandleHeader **config_ptr;
    float sim_time;
    int   sw, sh;
} HitCtx;

static int app_hit_test(Vector2 mouse, void *user)
{
    HitCtx *ctx = (HitCtx *)user;
    MarshalHandleHeader *h = *ctx->config_ptr;
    MarshalAccessReturnCode err;

    if (g.screen == SCREEN_GAME)
    {
        for (int i = 0; i < MAX_ENEMIES; i++)
            if (g.enemies[i].alive && hypotf(mouse.x - g.enemies[i].pos.x, mouse.y - g.enemies[i].pos.y) <= g.enemies[i].radius + 12.0f)
                return 4; /* Combat */
    }

    Vector2 center = (g.screen == SCREEN_GAME) ? g.player_pos : (Vector2){ ctx->sw * 0.5f, ctx->sh * 0.48f };
    float orbit_r  = marshal_real32_root_get(h, "orbit_radius", 140.0f, &err);
    float blade_sz = marshal_real32_root_get(h, "element_size", 16.0f, &err);
    float pulse    = marshal_real32_root_get(h, "pulse_amp", 14.0f, &err);
    int32 count    = marshal_int32_root_get(h, "count", 8, &err);
    float wave_amp = marshal_real32_root_get(h, "wave_amp", 72.0f, &err);
    int32 outer_s  = marshal_int32_root_get(h, "outer_count", 6, &err);
    float outer_r  = marshal_real32_root_get(h, "outer_radius", 230.0f, &err);
    if (count < 1) count = 1;
    if (count > 32) count = 32;

    if (g.screen == SCREEN_GAME && hypotf(mouse.x - center.x, mouse.y - center.y) <= 22.0f)
        return 4; /* Core ship combat stats */

    for (int i = 0; i < count; i++)
    {
        float frac = (float)i / (float)count;
        float ang  = ctx->sim_time + frac * 2.0f * PI;
        float r    = orbit_r + sinf(ctx->sim_time * 1.8f + frac * 4.0f * PI) * pulse;
        Vector2 np = { center.x + cosf(ang) * r, center.y + sinf(ang) * r };
        if (hypotf(mouse.x - np.x, mouse.y - np.y) <= fmaxf(blade_sz + 10.0f, 20.0f))
            return 0; /* Nodes */
    }

    float d = hypotf(mouse.x - center.x, mouse.y - center.y);
    if (outer_s > 0 && fabsf(d - outer_r) <= 18.0f) return 3; /* Satellites */
    if (d <= 24.0f || fabsf(d - orbit_r) <= 18.0f)  return 1; /* Orbit */
    if (d <= wave_amp + 20.0f)                      return 2; /* Wave */
    return 5; /* Arena */
}

/* ---------- Shared Drawing & Vector Helpers ---------- */

static float hash01(int n)
{
    unsigned int x = (unsigned int)n * 2654435761u;
    x ^= x >> 16;
    x *= 2246822519u;
    x ^= x >> 13;
    return (float)(x & 0xFFFFu) / 65535.0f;
}

static float randf01(void)
{
    return (float)GetRandomValue(0, 10000) / 10000.0f;
}

static void draw_star_poly(Vector2 c, int pts, float ro, float ri, float rot_deg, Color col)
{
    int tot = pts * 2;
    float step = (2.0f * PI) / (float)tot;
    float base = rot_deg * DEG2RAD;
    for (int i = 0; i < tot; i++)
    {
        float r1 = (i % 2 == 0) ? ro : ri;
        float r2 = ((i + 1) % 2 == 0) ? ro : ri;
        Vector2 p1 = { c.x + cosf(base + i * step) * r1, c.y + sinf(base + i * step) * r1 };
        Vector2 p2 = { c.x + cosf(base + (i + 1) * step) * r2, c.y + sinf(base + (i + 1) * step) * r2 };
        DrawTriangle(c, p2, p1, col);
    }
}

static void draw_dashed_line(Vector2 a, Vector2 b, float dash_len, float thickness, Color col)
{
    float dx = b.x - a.x, dy = b.y - a.y;
    float len = hypotf(dx, dy);
    if (len < 1.0f) return;
    float ux = dx / len, uy = dy / len;
    for (float d = 0.0f; d < len; d += dash_len * 2.0f)
    {
        float d2 = fminf(d + dash_len, len);
        DrawLineEx((Vector2){ a.x + ux * d, a.y + uy * d },
                   (Vector2){ a.x + ux * d2, a.y + uy * d2 }, thickness, col);
    }
}

static void draw_dashed_circle(Vector2 c, float r, int segments, float thickness, Color col)
{
    if (r < 2.0f) return;
    float step = (2.0f * PI) / (float)segments;
    for (int i = 0; i < segments; i += 2)
    {
        float a0 = (float)i * step;
        float a1 = (float)(i + 1) * step;
        DrawLineEx((Vector2){ c.x + cosf(a0) * r, c.y + sinf(a0) * r },
                   (Vector2){ c.x + cosf(a1) * r, c.y + sinf(a1) * r }, thickness, col);
    }
}

static void draw_vector_arrow(Vector2 from, Vector2 to, float thickness, Color col)
{
    DrawLineEx(from, to, thickness, col);
    float dx = to.x - from.x, dy = to.y - from.y;
    if (hypotf(dx, dy) < 6.0f) return;
    float ang = atan2f(dy, dx);
    Vector2 p1 = { to.x - cosf(ang - 0.45f) * 9.0f, to.y - sinf(ang - 0.45f) * 9.0f };
    Vector2 p2 = { to.x - cosf(ang + 0.45f) * 9.0f, to.y - sinf(ang + 0.45f) * 9.0f };
    DrawTriangle(to, p2, p1, col);
}

static void draw_live_pill(Vector2 pos, const char *text, Color accent)
{
    int tw = MeasureText(text, 13);
    Rectangle r = { pos.x + 14.0f, pos.y - 26.0f, (float)tw + 16.0f, 22.0f };
    DrawRectangleRounded(r, 0.3f, 6, (Color){ 12, 16, 24, 225 });
    DrawRectangleRoundedLinesEx(r, 0.3f, 6, 1.0f, accent);
    DrawText(text, (int)(r.x + 8.0f), (int)(r.y + 4.0f), 13, MRUI_COL_TEXT);
}

static bool draw_seduce_button(Rectangle r, const char *label, Color accent, bool blocked)
{
    Vector2 m = GetMousePosition();
    bool hov = !blocked && CheckCollisionPointRec(m, r);
    bool clicked = hov && IsMouseButtonPressed(MOUSE_BUTTON_LEFT);

    Color bg = hov ? (Color){ accent.r, accent.g, accent.b, 48 } : MRUI_COL_GLASS_HI;
    Color border = hov ? MRUI_COL_AMBER : accent;

    DrawRectangleRec(r, bg);
    DrawRectangleLinesEx(r, hov ? 1.8f : 1.2f, border);

    /* Seduce corner diamonds */
    DrawPoly((Vector2){ r.x, r.y + r.height * 0.5f }, 4, 4.5f, 45.0f, border);
    DrawPoly((Vector2){ r.x + r.width, r.y + r.height * 0.5f }, 4, 4.5f, 45.0f, border);

    mrui_draw_centered_text(label, r.x + r.width * 0.5f, r.y + r.height * 0.5f, 14, hov ? MRUI_COL_TEXT : border);
    return clicked;
}

/* ---------- Game Pools & Combat Logic ---------- */

static void spawn_particles(Vector2 pos, Color col, int count, float speed_max, float size_max)
{
    for (int k = 0; k < count; k++)
    {
        for (int i = 0; i < MAX_PARTICLES; i++)
        {
            if (!g.particles[i].alive)
            {
                float ang = randf01() * 2.0f * PI;
                float spd = (0.25f + randf01() * 0.75f) * speed_max;
                g.particles[i].alive = true;
                g.particles[i].pos = pos;
                g.particles[i].vel = (Vector2){ cosf(ang) * spd, sinf(ang) * spd };
                g.particles[i].max_life = 0.25f + randf01() * 0.45f;
                g.particles[i].life = g.particles[i].max_life;
                g.particles[i].size = 1.5f + randf01() * size_max;
                g.particles[i].col = col;
                break;
            }
        }
    }
}

static void spawn_float_text(Vector2 pos, const char *txt, Color col)
{
    for (int i = 0; i < MAX_FLOAT_TXT; i++)
    {
        if (!g.floats[i].alive)
        {
            g.floats[i].alive = true;
            g.floats[i].pos = pos;
            g.floats[i].life = 0.85f;
            snprintf(g.floats[i].text, sizeof(g.floats[i].text), "%s", txt);
            g.floats[i].col = col;
            break;
        }
    }
}

static void spawn_gem(Vector2 pos, int value, bool is_heal)
{
    for (int i = 0; i < MAX_GEMS; i++)
    {
        if (!g.gems[i].alive)
        {
            float ang = randf01() * 2.0f * PI;
            float spd = 30.0f + randf01() * 55.0f;
            g.gems[i].alive = true;
            g.gems[i].pos = pos;
            g.gems[i].vel = (Vector2){ cosf(ang) * spd, sinf(ang) * spd };
            g.gems[i].value = value;
            g.gems[i].is_heal = is_heal;
            g.gems[i].life = 18.0f;
            break;
        }
    }
}

static void spawn_bullet(Vector2 pos, Vector2 dir, float speed, float dmg, Color col)
{
    for (int i = 0; i < MAX_BULLETS; i++)
    {
        if (!g.bullets[i].alive)
        {
            g.bullets[i].alive = true;
            g.bullets[i].pos = pos;
            g.bullets[i].vel = (Vector2){ dir.x * speed, dir.y * speed };
            g.bullets[i].life = 1.6f;
            g.bullets[i].dmg = dmg;
            g.bullets[i].col = col;
            break;
        }
    }
}

static void spawn_ebullet(Vector2 pos, Vector2 dir, float speed, Color col)
{
    for (int i = 0; i < MAX_EBULLETS; i++)
    {
        if (!g.ebullets[i].alive)
        {
            g.ebullets[i].alive = true;
            g.ebullets[i].pos = pos;
            g.ebullets[i].vel = (Vector2){ dir.x * speed, dir.y * speed };
            g.ebullets[i].life = 3.2f;
            g.ebullets[i].dmg = 1.0f;
            g.ebullets[i].col = col;
            break;
        }
    }
}

static void spawn_enemy(EnemyKind kind, Vector2 pos, int wave)
{
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        if (!g.enemies[i].alive)
        {
            Enemy *e = &g.enemies[i];
            memset(e, 0, sizeof(*e));
            e->alive = true;
            e->kind = kind;
            e->pos = pos;
            float scale = 1.0f + (float)(wave - 1) * 0.16f;
            switch (kind)
            {
                case ENEMY_CHASER:   e->max_hp = 18.0f * scale;  e->radius = 12.0f; break;
                case ENEMY_SPLITTER: e->max_hp = 36.0f * scale;  e->radius = 18.0f; break;
                case ENEMY_SHOOTER:  e->max_hp = 26.0f * scale;  e->radius = 15.0f; e->shoot_cd = 1.1f + randf01() * 0.9f; break;
                case ENEMY_BOSS:     e->max_hp = 260.0f * scale; e->radius = 38.0f; e->shoot_cd = 1.4f; g.boss_active = true; break;
            }
            e->hp = e->max_hp;
            break;
        }
    }
}

static void start_new_run(AppState *state, bool reset_marshal)
{
    int prev_best = g.best_score;
    memset(&g, 0, sizeof(g));
    g.initialized = true;
    g.screen = SCREEN_GAME;
    g.best_score = prev_best;
    g.player_pos = (Vector2){ (float)GetScreenWidth() * 0.5f, (float)GetScreenHeight() * 0.5f };
    g.max_hp = 5.0f;
    g.hp = g.max_hp;
    g.level = 1;
    g.xp = 0;
    g.xp_next = 25;
    g.wave = 1;
    g.wave_timer = 18.0f;
    g.spawn_cd = 0.6f;

    if (reset_marshal && state->config != NULL)
    {
        marshal_handle_free(state->config);
        state->config = create_default_config();
    }
}

/* ---------- Seduce Radial Level-Up Upgrade Draft ---------- */

static const char *upgrade_title(UpgradeKind k)
{
    switch (k)
    {
        case UPG_BLADE_COUNT: return "+2 BLADES";
        case UPG_BLADE_SIZE:  return "GIANT BLADES";
        case UPG_FIRE_RATE:   return "OVERCLOCK FIRE";
        case UPG_OUTER_SAT:   return "+1 SATELLITE";
        case UPG_WAVE_LOBES:  return "HARMONIC PULSE";
        case UPG_SHIP_SPEED:  return "THRUSTERS";
        case UPG_PULSE_DEPTH: return "ORBIT SWEEP";
        case UPG_MAX_HP:      return "HULL + REPAIR";
        default:              return "UPGRADE";
    }
}

static const char *upgrade_sub(UpgradeKind k)
{
    switch (k)
    {
        case UPG_BLADE_COUNT: return "count +2";
        case UPG_BLADE_SIZE:  return "element_size +4";
        case UPG_FIRE_RATE:   return "fire_rate +1.6/s";
        case UPG_OUTER_SAT:   return "outer_count +1";
        case UPG_WAVE_LOBES:  return "wave_freq +2";
        case UPG_SHIP_SPEED:  return "ship_speed +40";
        case UPG_PULSE_DEPTH: return "pulse_amp +8";
        case UPG_MAX_HP:      return "+1 Max HP & Heal";
        default:              return "";
    }
}

static void apply_upgrade(MarshalHandleHeader *h, UpgradeKind k)
{
    MarshalAccessReturnCode err;
    switch (k)
    {
        case UPG_BLADE_COUNT: { int32 v = marshal_int32_root_get(h, "count", 8, &err); marshal_int32_root_set(h, "count", v + 2 > 32 ? 32 : v + 2); break; }
        case UPG_BLADE_SIZE:  { float v = marshal_real32_root_get(h, "element_size", 16.0f, &err); marshal_real32_root_set(h, "element_size", fminf(v + 4.0f, 44.0f)); break; }
        case UPG_FIRE_RATE:   { float v = marshal_real32_root_get(h, "fire_rate", 3.8f, &err); marshal_real32_root_set(h, "fire_rate", fminf(v + 1.6f, 16.0f)); break; }
        case UPG_OUTER_SAT:   { int32 v = marshal_int32_root_get(h, "outer_count", 6, &err); marshal_int32_root_set(h, "outer_count", v + 1 > 16 ? 16 : v + 1); break; }
        case UPG_WAVE_LOBES:  { int32 v = marshal_int32_root_get(h, "wave_freq", 5, &err); marshal_int32_root_set(h, "wave_freq", v + 2 > 12 ? 12 : v + 2); break; }
        case UPG_SHIP_SPEED:  { float v = marshal_real32_root_get(h, "ship_speed", 275.0f, &err); marshal_real32_root_set(h, "ship_speed", fminf(v + 40.0f, 520.0f)); break; }
        case UPG_PULSE_DEPTH: { float v = marshal_real32_root_get(h, "pulse_amp", 14.0f, &err); marshal_real32_root_set(h, "pulse_amp", fminf(v + 8.0f, 50.0f)); break; }
        case UPG_MAX_HP:      g.max_hp += 1.0f; g.hp = fminf(g.hp + 2.0f, g.max_hp); break;
        default: break;
    }
}

static void open_levelup_draft(void)
{
    g.levelup_open = true;
    g.levelup_anim = 0.0f;
    for (int i = 0; i < 3; i++)
    {
        UpgradeKind pick;
        bool dup;
        do {
            pick = (UpgradeKind)GetRandomValue(0, UPG_COUNT - 1);
            dup = false;
            for (int j = 0; j < i; j++)
                if (g.choices[j] == pick) dup = true;
        } while (dup);
        g.choices[i] = pick;
    }
}

static void damage_enemy(Enemy *e, float dmg, Vector2 knock_dir)
{
    if (!e->alive) return;
    e->hp -= dmg;
    e->hit_flash = 0.10f;
    e->pos.x += knock_dir.x * (e->kind == ENEMY_BOSS ? 1.5f : 5.0f);
    e->pos.y += knock_dir.y * (e->kind == ENEMY_BOSS ? 1.5f : 5.0f);

    if (e->hp <= 0.0f)
    {
        e->alive = false;
        g.kills++;
        int pts = (e->kind == ENEMY_BOSS) ? 500 : (e->kind == ENEMY_SPLITTER ? 45 : (e->kind == ENEMY_SHOOTER ? 35 : 20));
        g.score += pts;
        if (g.score > g.best_score) g.best_score = g.score;

        Color burst_col = (e->kind == ENEMY_BOSS) ? MRUI_COL_AMBER :
                          (e->kind == ENEMY_SPLITTER ? (Color){ 235, 95, 255, 255 } :
                          (e->kind == ENEMY_SHOOTER ? (Color){ 255, 195, 70, 255 } : (Color){ 255, 86, 106, 255 }));
        spawn_particles(e->pos, burst_col, e->kind == ENEMY_BOSS ? 45 : 14, e->kind == ENEMY_BOSS ? 260.0f : 150.0f, 3.8f);
        g.shake = fminf(g.shake + (e->kind == ENEMY_BOSS ? 14.0f : 3.2f), 16.0f);

        if (e->kind == ENEMY_BOSS)
        {
            g.boss_active = false;
            spawn_float_text(e->pos, "BOSS UNRAVELED +500", MRUI_COL_AMBER);
            for (int k = 0; k < 10; k++) spawn_gem(e->pos, 10, k == 0);
        }
        else if (e->kind == ENEMY_SPLITTER)
        {
            spawn_gem(e->pos, 8, false);
            for (int s = 0; s < 2; s++)
            {
                Vector2 off = { (s == 0 ? -14.0f : 14.0f), (s == 0 ? -10.0f : 10.0f) };
                spawn_enemy(ENEMY_CHASER, (Vector2){ e->pos.x + off.x, e->pos.y + off.y }, g.wave);
            }
        }
        else
        {
            spawn_gem(e->pos, e->kind == ENEMY_SHOOTER ? 8 : 5, randf01() < 0.05f);
        }
    }
}

static void damage_player(void)
{
    if (g.invuln_timer > 0.0f || g.dash_timer > 0.0f || g.game_over) return;
    g.hp -= 1.0f;
    g.invuln_timer = 1.0f;
    g.shake = 12.0f;
    g.hit_stop = 0.05f;
    spawn_particles(g.player_pos, (Color){ 255, 90, 90, 255 }, 22, 220.0f, 4.0f);
    spawn_float_text(g.player_pos, "-1 HP", (Color){ 255, 95, 95, 255 });
    if (g.hp <= 0.0f)
    {
        g.hp = 0.0f;
        g.game_over = true;
        spawn_particles(g.player_pos, MRUI_COL_CYAN, 50, 300.0f, 4.5f);
    }
}

/* ---------- Screen 1: Main Visualization + Bret Victor Direct Manipulation ---------- */

static void draw_visualizer_screen(AppState *state, int sw, int sh)
{
    MarshalHandleHeader *h = state->config;
    MarshalAccessReturnCode err;

    char   *title        = marshal_text_root_get(h, "title", "ORBITAL // UNRAVEL", &err);
    uint8   shape_mode   = marshal_enum_slot_root_get(h, "shape_mode", &err);
    int32   count        = marshal_int32_root_get(h, "count", 12, &err);
    int32   sides        = marshal_int32_root_get(h, "sides", 6, &err);
    float   orbit_radius = marshal_real32_root_get(h, "orbit_radius", 140.0f, &err);
    float   blade_size   = marshal_real32_root_get(h, "element_size", 16.0f, &err);
    float   orbit_speed  = marshal_real32_root_get(h, "speed", 1.4f, &err);
    float   pulse_amp    = marshal_real32_root_get(h, "pulse_amp", 14.0f, &err);
    boolean show_wave    = marshal_boolean_root_get(h, "show_wave", TRUE, &err);
    int32   wave_freq    = marshal_int32_root_get(h, "wave_freq", 5, &err);
    float   wave_amp     = marshal_real32_root_get(h, "wave_amp", 72.0f, &err);
    int32   outer_sats   = marshal_int32_root_get(h, "outer_count", 6, &err);
    float   outer_radius = marshal_real32_root_get(h, "outer_radius", 230.0f, &err);
    float   outer_speed  = marshal_real32_root_get(h, "outer_speed", -0.65f, &err);
    int32   star_count   = marshal_int32_root_get(h, "star_count", 75, &err);
    float   star_drift   = marshal_real32_root_get(h, "star_drift", 0.55f, &err);
    boolean rainbow      = marshal_boolean_root_get(h, "rainbow", TRUE, &err);
    boolean show_trails  = marshal_boolean_root_get(h, "show_trails", TRUE, &err);
    boolean show_grid    = marshal_boolean_root_get(h, "show_grid", TRUE, &err);

    float rgb[3] = { 0.28f, 0.84f, 1.0f };
    marshal_real32_root_vector_get(h, "color_rgb", rgb, 3);

    if (count < 1) count = 1;
    if (count > 128) count = 128;
    if (sides < 3) sides = 3;
    if (outer_sats < 0) outer_sats = 0;
    if (outer_sats > 64) outer_sats = 64;
    if (star_count < 0) star_count = 0;
    if (star_count > 256) star_count = 256;

    state->sim_time += GetFrameTime() * orbit_speed;

    Vector2 center = { sw * 0.5f, sh * 0.48f };
    float real_t = (float)GetTime();

    Color base_col = {
        (unsigned char)(mrui_clampf(rgb[0], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[1], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[2], 0.0f, 1.0f) * 255.0f),
        235
    };
    Vector3 base_hsv = ColorToHSV(base_col);

    /* 1. Ambient drifting starfield */
    for (int i = 0; i < star_count; i++)
    {
        float bx = hash01(i * 3 + 1), by = hash01(i * 3 + 2), bz = 0.35f + hash01(i * 3 + 3) * 0.85f;
        float sx = fmodf(bx * (float)sw + real_t * 14.0f * star_drift * bz, (float)sw);
        float sy = fmodf(by * (float)sh + sinf(real_t * 0.6f * star_drift + (float)i) * 16.0f + (float)sh, (float)sh);
        float tw = 0.35f + 0.65f * (0.5f + 0.5f * sinf(real_t * (1.5f + bz * 2.2f) * (0.4f + star_drift) + (float)i));
        Color sc = rainbow ? ColorFromHSV(fmodf(base_hsv.x + hash01(i * 7) * 90.0f, 360.0f), 0.45f, 0.95f) : base_col;
        sc.a = (unsigned char)(145.0f * tw * bz);
        DrawCircleV((Vector2){ sx, sy }, 1.0f + bz * 1.5f, sc);
    }

    /* 2. Polar radar grid (flashes subtly on snare/kick) */
    if (show_grid)
    {
        unsigned char ga = (unsigned char)mrui_clampf(135.0f + g_audio.snare * 75.0f + g_audio.kick * 40.0f, 0.0f, 255.0f);
        Color gc = { 28, 42, 62, ga };
        for (float rr = 60.0f; rr < fmaxf((float)sw, (float)sh) * 0.65f; rr += 60.0f)
            DrawCircleLines((int)center.x, (int)center.y, rr + g_audio.kick * 4.0f, gc);
        for (int a = 0; a < 12; a++)
        {
            float rad = (float)a * (PI / 6.0f);
            DrawLineEx((Vector2){ center.x + cosf(rad) * 36.0f, center.y + sinf(rad) * 36.0f },
                       (Vector2){ center.x + cosf(rad) * 560.0f, center.y + sinf(rad) * 560.0f }, 1.0f, gc);
        }
    }

    /* Expanding audio-reactive beat shockwave rings */
    update_and_draw_beat_rings(center, GetFrameTime());

    /* 3. Inner Harmonic Rose Wave (swells with lead & bass!) */
    if (show_wave && wave_freq > 0 && wave_amp > 2.0f)
    {
        const int segs = 140;
        float live_wave_amp = wave_amp * (1.0f + g_audio.lead * 0.26f + g_audio.kick * 0.14f);
        for (int layer = 0; layer < 2; layer++)
        {
            float phase = state->sim_time * (layer == 0 ? 1.4f : -0.9f);
            float scale = (layer == 0) ? 1.0f : 0.72f;
            Vector2 prev = { 0 };
            for (int s = 0; s <= segs; s++)
            {
                float t = (float)s / (float)segs;
                float theta = t * 2.0f * PI;
                float rr = live_wave_amp * scale * (0.62f + 0.38f * sinf((float)wave_freq * theta + phase));
                Vector2 pt = { center.x + cosf(theta) * rr, center.y + sinf(theta) * rr };
                if (s > 0)
                {
                    Color wc = rainbow ? ColorFromHSV(fmodf(base_hsv.x + t * 360.0f + layer * 120.0f + g_audio.section * 22.0f, 360.0f), 0.78f, 0.98f) : base_col;
                    wc.a = (unsigned char)mrui_clampf((layer == 0 ? 170.0f : 90.0f) + g_audio.lead * 85.0f, 0.0f, 255.0f);
                    DrawLineEx(prev, pt, (layer == 0 ? 1.8f + g_audio.lead * 1.8f : 1.1f + g_audio.arp * 0.8f), wc);
                }
                prev = pt;
            }
        }
    }

    /* 4. Primary Orbiting Nodes & Chord Web (pulses on kick, ripples on arp!) */
    float live_orbit_r = orbit_radius + g_audio.kick * 13.0f;
    Vector2 positions[128];
    Color   colors[128];
    for (int i = 0; i < count; i++)
    {
        float frac  = (float)i / (float)count;
        float angle = state->sim_time + frac * 2.0f * PI;
        float arp_bump = (i == (g_audio.step % count)) ? (g_audio.arp * 11.0f) : 0.0f;
        float r     = live_orbit_r + sinf(state->sim_time * 1.8f + frac * 4.0f * PI) * pulse_amp + arp_bump;
        positions[i] = (Vector2){ center.x + cosf(angle) * r, center.y + sinf(angle) * r };
        colors[i] = rainbow ? ColorFromHSV(fmodf(base_hsv.x + frac * 360.0f + g_audio.section * 18.0f, 360.0f), 0.78f, 0.96f) : base_col;
        colors[i].a = 230;
    }

    if (show_trails && count >= 2)
    {
        float snare_boost = g_audio.snare * 115.0f;
        for (int i = 0; i < count; i++)
        {
            int next  = (i + 1) % count;
            int chord = (i + count / 3) % count;
            Color c1 = colors[i];
            c1.a = (unsigned char)mrui_clampf(95.0f + snare_boost, 0.0f, 255.0f);
            DrawLineEx(positions[i], positions[next], 1.4f + g_audio.snare * 1.6f, c1);
            c1.a = (unsigned char)mrui_clampf(34.0f + snare_boost * 0.55f, 0.0f, 220.0f);
            DrawLineEx(positions[i], positions[chord], 1.0f + g_audio.kick * 0.6f, c1);
            c1.a = (unsigned char)mrui_clampf(22.0f + g_audio.kick * 45.0f, 0.0f, 180.0f);
            DrawLineEx(center, positions[i], 1.0f, c1);
        }
    }

    /* Live circular 8-bit oscilloscope hugging the orbit ring */
    Color scope_col = base_col;
    scope_col.a = (unsigned char)mrui_clampf(85.0f + g_audio.energy * 130.0f, 0.0f, 235.0f);
    draw_circular_oscilloscope(center, live_orbit_r, 26.0f + g_audio.kick * 14.0f, scope_col);

    Color orbit_glow = base_col; orbit_glow.a = (unsigned char)mrui_clampf(30.0f + g_audio.kick * 65.0f, 0.0f, 180.0f);
    mrui_draw_glow_ring(center, live_orbit_r, 1.2f + g_audio.kick * 1.4f, (Color){ 72, 102, 140, 110 }, orbit_glow);
    float core_r = 12.0f + g_audio.kick * 6.5f;
    DrawPoly(center, 6, core_r, real_t * 40.0f, base_col);
    DrawPolyLinesEx(center, 6, core_r + 3.0f, real_t * 40.0f, 1.4f + g_audio.snare, MRUI_COL_TEXT);

    /* 5. Outer Satellites (pulse on snare & hat) */
    if (outer_sats > 0)
    {
        float t_out = real_t * outer_speed;
        float live_outer_r = outer_radius + g_audio.snare * 10.0f;
        DrawCircleLines((int)center.x, (int)center.y, live_outer_r, (Color){ 56, 82, 118, (unsigned char)(95 + g_audio.hat * 70) });
        for (int i = 0; i < outer_sats; i++)
        {
            float frac = (float)i / (float)outer_sats;
            float ang  = t_out + frac * 2.0f * PI;
            float deg  = ang * RAD2DEG;
            Vector2 sp = { center.x + cosf(ang) * live_outer_r, center.y + sinf(ang) * live_outer_r };
            Color sc = rainbow ? ColorFromHSV(fmodf(base_hsv.x + frac * 360.0f + 180.0f, 360.0f), 0.72f, 0.96f) : MRUI_COL_AMBER;
            Color ac = sc; ac.a = (unsigned char)mrui_clampf(110.0f + g_audio.snare * 120.0f, 0.0f, 255.0f);
            DrawRing(center, live_outer_r - 1.5f, live_outer_r + 1.5f, deg - 9.0f - g_audio.snare * 5.0f, deg + 9.0f + g_audio.snare * 5.0f, 12, ac);
            if (show_trails) { Color tc = sc; tc.a = (unsigned char)(38 + g_audio.arp * 45); DrawLineEx(sp, positions[(int)(frac * count) % count], 1.0f, tc); }
            float sat_sz = 8.0f + g_audio.snare * 3.5f;
            DrawPoly(sp, 4, sat_sz, deg + 45.0f, sc);
            DrawPolyLinesEx(sp, 4, sat_sz + 3.0f, deg + 45.0f, 1.2f, MRUI_COL_TEXT);
        }
    }

    for (int i = 0; i < count; i++)
    {
        bool is_arp_step = (i == (g_audio.step % count));
        float rot = state->sim_time * 65.0f + (float)i * (360.0f / (float)count);
        float live_sz = blade_size * (1.0f + g_audio.kick * 0.16f + (is_arp_step ? g_audio.arp * 0.30f : 0.0f));
        Color glow = colors[i]; glow.a = (unsigned char)mrui_clampf(42.0f + (is_arp_step ? 75.0f : 0.0f) + g_audio.lead * 40.0f, 0.0f, 200.0f);
        DrawCircleV(positions[i], live_sz * 1.4f, glow);
        Color n_col = is_arp_step ? MRUI_COL_TEXT : colors[i];
        switch (shape_mode)
        {
            case 0: DrawCircleV(positions[i], live_sz, n_col); DrawCircleLines((int)positions[i].x, (int)positions[i].y, live_sz, MRUI_COL_TEXT); break;
            case 1: DrawPoly(positions[i], sides, live_sz, rot, n_col); DrawPolyLinesEx(positions[i], sides, live_sz, rot, 1.3f, MRUI_COL_TEXT); break;
            case 2: draw_star_poly(positions[i], sides, live_sz, live_sz * 0.45f, rot, n_col); break;
            default: DrawRing(positions[i], live_sz * 0.56f, live_sz, 0, 360, 22, n_col); break;
        }
    }

    /* 6. Title & "PLAY // LAUNCH GAME" Button */
    if (title && title[0])
        mrui_draw_centered_text(title, center.x, 36.0f, 26, MRUI_COL_TEXT);

    Rectangle play_btn = { (float)sw * 0.5f - 130.0f, (float)sh - 86.0f, 260.0f, 40.0f };
    bool ui_busy = (state->ui.active_widget != -1 || state->ui.pie_open || mrui_is_ctrl_down() ||
                    state->ui.ui_visible || state->ui.ctx_group_index >= 0);

    if (draw_seduce_button(play_btn, "PLAY  //  LAUNCH ROGUELIKE", MRUI_COL_CYAN, ui_busy))
    {
        start_new_run(state, false);
        return;
    }

    /* 7. Bret Victor Direct Manipulation on the Main Screen */
    Vector2 mouse = GetMousePosition();
    bool over_play = CheckCollisionPointRec(mouse, play_btn);
    if (!ui_busy && !over_play)
    {
        float v_ang = state->sim_time;
        Vector2 v_base = { center.x + cosf(v_ang) * orbit_radius, center.y + sinf(v_ang) * orbit_radius };
        Vector2 v_tan  = { -sinf(v_ang), cosf(v_ang) };
        Vector2 v_tip  = { v_base.x + v_tan.x * orbit_speed * 34.0f, v_base.y + v_tan.y * orbit_speed * 34.0f };

        g.dm_hover = DM_NONE;
        int hov_node = -1;
        Vector2 hov_node_pos = { 0 };

        if (g.dm_active == DM_NONE)
        {
            float dc = hypotf(mouse.x - center.x, mouse.y - center.y);
            if (hypotf(mouse.x - v_tip.x, mouse.y - v_tip.y) <= 16.0f)
                g.dm_hover = DM_ORBIT_SPEED;
            else
            {
                for (int i = 0; i < count; i++)
                {
                    float dn = hypotf(mouse.x - positions[i].x, mouse.y - positions[i].y);
                    if (dn <= fmaxf(blade_size + 8.0f, 18.0f))
                    {
                        hov_node = i;
                        hov_node_pos = positions[i];
                        bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
                        g.dm_hover = (shift || (blade_size >= 12.0f && dn >= blade_size * 0.58f)) ? DM_NODE_SIZE : DM_ORBIT_RADIUS;
                        break;
                    }
                }
                if (g.dm_hover == DM_NONE)
                {
                    if (dc <= 22.0f) g.dm_hover = DM_PULSE_AMP;
                    else if (fabsf(dc - orbit_radius) <= 14.0f) g.dm_hover = DM_ORBIT_RADIUS;
                    else if (outer_sats > 0 && fabsf(dc - outer_radius) <= 15.0f) g.dm_hover = DM_OUTER_RADIUS;
                    else if (wave_freq > 0 && dc <= wave_amp + 16.0f) g.dm_hover = DM_WAVE_AMP;
                }
            }

            float wheel = GetMouseWheelMove();
            if (fabsf(wheel) > 0.01f && g.dm_hover != DM_NONE)
            {
                int delta = (wheel > 0.0f) ? 1 : -1;
                int32 lo, hi;
                if (g.dm_hover == DM_NODE_SIZE)
                {
                    get_int_range(h, "sides", 3, 12, &lo, &hi);
                    marshal_int32_root_set(h, "sides", (int32)mrui_clampf((float)(sides + delta), (float)lo, (float)hi));
                }
                else if (g.dm_hover == DM_ORBIT_RADIUS)
                {
                    get_int_range(h, "count", 1, 64, &lo, &hi);
                    marshal_int32_root_set(h, "count", (int32)mrui_clampf((float)(count + delta), (float)lo, (float)hi));
                }
                else if (g.dm_hover == DM_WAVE_AMP)
                {
                    get_int_range(h, "wave_freq", 0, 12, &lo, &hi);
                    marshal_int32_root_set(h, "wave_freq", (int32)mrui_clampf((float)(wave_freq + delta), (float)lo, (float)hi));
                }
                else if (g.dm_hover == DM_OUTER_RADIUS)
                {
                    get_int_range(h, "outer_count", 0, 24, &lo, &hi);
                    marshal_int32_root_set(h, "outer_count", (int32)mrui_clampf((float)(outer_sats + delta), (float)lo, (float)hi));
                }
            }

            if (g.dm_hover != DM_NONE && IsMouseButtonPressed(MOUSE_BUTTON_LEFT))
            {
                g.dm_active = g.dm_hover;
                g.dm_node_idx = hov_node;
                g.dm_anchor = (hov_node >= 0) ? hov_node_pos : center;
            }
        }

        if (g.dm_active != DM_NONE)
        {
            if (IsMouseButtonDown(MOUSE_BUTTON_LEFT))
            {
                float dc = hypotf(mouse.x - center.x, mouse.y - center.y);
                float lo, hi;
                switch (g.dm_active)
                {
                    case DM_ORBIT_RADIUS:
                        get_float_range(h, "orbit_radius", 42.0f, 260.0f, &lo, &hi);
                        orbit_radius = mrui_clampf(dc, lo, hi);
                        marshal_real32_root_set(h, "orbit_radius", orbit_radius);
                        break;
                    case DM_NODE_SIZE:
                    {
                        Vector2 np = (g.dm_node_idx >= 0 && g.dm_node_idx < count) ? positions[g.dm_node_idx] : g.dm_anchor;
                        g.dm_anchor = np;
                        get_float_range(h, "element_size", 6.0f, 44.0f, &lo, &hi);
                        blade_size = mrui_clampf(hypotf(mouse.x - np.x, mouse.y - np.y), lo, hi);
                        marshal_real32_root_set(h, "element_size", blade_size);
                        break;
                    }
                    case DM_ORBIT_SPEED:
                    {
                        float proj = (mouse.x - v_base.x) * v_tan.x + (mouse.y - v_base.y) * v_tan.y;
                        get_float_range(h, "speed", -6.0f, 6.0f, &lo, &hi);
                        orbit_speed = mrui_clampf(proj / 34.0f, lo, hi);
                        marshal_real32_root_set(h, "speed", orbit_speed);
                        v_tip = (Vector2){ v_base.x + v_tan.x * orbit_speed * 34.0f, v_base.y + v_tan.y * orbit_speed * 34.0f };
                        break;
                    }
                    case DM_PULSE_AMP:
                        get_float_range(h, "pulse_amp", 0.0f, 50.0f, &lo, &hi);
                        pulse_amp = mrui_clampf(dc * 0.45f, lo, hi);
                        marshal_real32_root_set(h, "pulse_amp", pulse_amp);
                        break;
                    case DM_WAVE_AMP:
                        get_float_range(h, "wave_amp", 12.0f, 150.0f, &lo, &hi);
                        wave_amp = mrui_clampf(dc, lo, hi);
                        marshal_real32_root_set(h, "wave_amp", wave_amp);
                        break;
                    case DM_OUTER_RADIUS:
                        get_float_range(h, "outer_radius", 100.0f, 340.0f, &lo, &hi);
                        outer_radius = mrui_clampf(dc, lo, hi);
                        marshal_real32_root_set(h, "outer_radius", outer_radius);
                        break;
                    default: break;
                }
            }
            else g.dm_active = DM_NONE;
        }

        Color vc = (g.dm_active == DM_ORBIT_SPEED || g.dm_hover == DM_ORBIT_SPEED) ? MRUI_COL_AMBER : (Color){ 72, 206, 255, 135 };
        draw_vector_arrow(v_base, v_tip, (g.dm_active == DM_ORBIT_SPEED) ? 2.5f : 1.5f, vc);
        DrawCircleV(v_tip, (g.dm_active == DM_ORBIT_SPEED || g.dm_hover == DM_ORBIT_SPEED) ? 5.5f : 3.5f, vc);

        DirectManipMode shown = (g.dm_active != DM_NONE) ? g.dm_active : g.dm_hover;
        Color gc = (g.dm_active != DM_NONE) ? MRUI_COL_AMBER : MRUI_COL_CYAN;
        switch (shown)
        {
            case DM_ORBIT_RADIUS:
                draw_dashed_line(center, mouse, 6, 1.4f, gc);
                draw_dashed_circle(center, orbit_radius, 72, 1.5f, gc);
                draw_live_pill(mouse, TextFormat("orbit_radius: %.0f  (wheel: blades=%d)", orbit_radius, count), gc);
                break;
            case DM_NODE_SIZE:
                draw_dashed_circle((g.dm_active == DM_NODE_SIZE) ? g.dm_anchor : hov_node_pos, blade_size, 32, 1.5f, gc);
                draw_live_pill(mouse, TextFormat("element_size: %.1f  (wheel: sides=%d)", blade_size, sides), gc);
                break;
            case DM_ORBIT_SPEED:
                draw_live_pill(v_tip, TextFormat("orbit_speed: %.2f rad/s", orbit_speed), gc);
                break;
            case DM_PULSE_AMP:
                draw_dashed_circle(center, fmaxf(orbit_radius - pulse_amp, 4.0f), 64, 1.3f, gc);
                draw_dashed_circle(center, orbit_radius + pulse_amp, 64, 1.3f, gc);
                draw_live_pill(mouse, TextFormat("pulse_amp: +/- %.1f", pulse_amp), gc);
                break;
            case DM_WAVE_AMP:
                draw_dashed_line(center, mouse, 5, 1.4f, gc);
                draw_dashed_circle(center, wave_amp, 64, 1.3f, gc);
                draw_live_pill(mouse, TextFormat("wave_amp: %.0f  (wheel: %d lobes)", wave_amp, wave_freq), gc);
                break;
            case DM_OUTER_RADIUS:
                draw_dashed_line(center, mouse, 6, 1.4f, gc);
                draw_dashed_circle(center, outer_radius, 80, 1.5f, gc);
                draw_live_pill(mouse, TextFormat("outer_radius: %.0f  (wheel: sats=%d)", outer_radius, outer_sats), gc);
                break;
            default: break;
        }
    }
    else
    {
        g.dm_active = DM_NONE;
    }
}

/* ---------- Screen 2: Roguelike Simulation & Rendering ---------- */

static void update_game(AppState *state, float dt, int sw, int sh)
{
    if (g.hit_stop > 0.0f) { g.hit_stop -= dt; return; }
    if (g.shake > 0.0f) g.shake = fmaxf(0.0f, g.shake - dt * 28.0f);

    MarshalHandleHeader *h = state->config;
    MarshalAccessReturnCode err;

    int32   blade_count  = marshal_int32_root_get(h, "count", 8, &err);
    float   orbit_radius = marshal_real32_root_get(h, "orbit_radius", 140.0f, &err);
    float   blade_size   = marshal_real32_root_get(h, "element_size", 16.0f, &err);
    float   orbit_speed  = marshal_real32_root_get(h, "speed", 1.4f, &err);
    float   ship_speed   = marshal_real32_root_get(h, "ship_speed", 275.0f, &err);
    float   fire_rate    = marshal_real32_root_get(h, "fire_rate", 3.8f, &err);
    int32   outer_sats   = marshal_int32_root_get(h, "outer_count", 6, &err);
    float   outer_radius = marshal_real32_root_get(h, "outer_radius", 230.0f, &err);
    float   outer_speed  = marshal_real32_root_get(h, "outer_speed", -0.65f, &err);
    boolean show_wave    = marshal_boolean_root_get(h, "show_wave", TRUE, &err);
    int32   wave_freq    = marshal_int32_root_get(h, "wave_freq", 5, &err);
    float   wave_amp     = marshal_real32_root_get(h, "wave_amp", 72.0f, &err);
    float   pulse_amp    = marshal_real32_root_get(h, "pulse_amp", 14.0f, &err);
    float   enemy_speed  = marshal_real32_root_get(h, "enemy_speed", 92.0f, &err);
    boolean auto_fire    = marshal_boolean_root_get(h, "auto_fire", TRUE, &err);

    float rgb[3] = { 0.28f, 0.84f, 1.0f };
    marshal_real32_root_vector_get(h, "color_rgb", rgb, 3);
    Color ship_col = {
        (unsigned char)(mrui_clampf(rgb[0], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[1], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[2], 0.0f, 1.0f) * 255.0f),
        255
    };

    state->sim_time += dt * orbit_speed;

    Vector2 move = { 0, 0 };
    if (state->ui.active_text_member == -1)
    {
        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    move.y -= 1.0f;
        if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  move.y += 1.0f;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  move.x -= 1.0f;
        if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) move.x += 1.0f;
    }
    float mlen = hypotf(move.x, move.y);
    if (mlen > 0.01f) { move.x /= mlen; move.y /= mlen; }

    if (g.dash_cd > 0.0f) g.dash_cd -= dt;
    if (g.dash_timer > 0.0f) g.dash_timer -= dt;
    if (g.invuln_timer > 0.0f) g.invuln_timer -= dt;

    if ((IsKeyPressed(KEY_LEFT_SHIFT) || IsKeyPressed(KEY_RIGHT_SHIFT)) &&
        g.dash_cd <= 0.0f && state->ui.active_text_member == -1)
    {
        g.dash_timer = 0.16f;
        g.dash_cd = 1.15f;
        Vector2 ddir = (mlen > 0.01f) ? move : (Vector2){ 1.0f, 0.0f };
        g.player_vel = (Vector2){ ddir.x * ship_speed * 3.1f, ddir.y * ship_speed * 3.1f };
        spawn_particles(g.player_pos, ship_col, 14, 180.0f, 3.0f);
    }

    if (g.dash_timer <= 0.0f)
    {
        g.player_vel.x = mrui_lerpf(g.player_vel.x, move.x * ship_speed, dt * 11.0f);
        g.player_vel.y = mrui_lerpf(g.player_vel.y, move.y * ship_speed, dt * 11.0f);
    }
    else spawn_particles(g.player_pos, ship_col, 2, 40.0f, 2.6f);

    g.player_pos.x = mrui_clampf(g.player_pos.x + g.player_vel.x * dt, 24.0f, (float)sw - 24.0f);
    g.player_pos.y = mrui_clampf(g.player_pos.y + g.player_vel.y * dt, 58.0f, (float)sh - 34.0f);

    g.fire_cd -= dt;
    bool want_fire = auto_fire || IsKeyDown(KEY_SPACE) ||
                     (IsMouseButtonDown(MOUSE_BUTTON_LEFT) && state->ui.active_widget == -1 && !state->ui.ui_visible && state->ui.ctx_group_index < 0);
    if (want_fire && g.fire_cd <= 0.0f && fire_rate > 0.1f)
    {
        Vector2 aim = { 0, 0 };
        bool has_aim = false;
        if (auto_fire)
        {
            float best_d = 1e9f;
            for (int i = 0; i < MAX_ENEMIES; i++)
            {
                if (!g.enemies[i].alive) continue;
                float d = hypotf(g.enemies[i].pos.x - g.player_pos.x, g.enemies[i].pos.y - g.player_pos.y);
                if (d < best_d)
                {
                    best_d = d;
                    aim = (Vector2){ (g.enemies[i].pos.x - g.player_pos.x) / fmaxf(d, 1.0f),
                                     (g.enemies[i].pos.y - g.player_pos.y) / fmaxf(d, 1.0f) };
                    has_aim = true;
                }
            }
        }
        else
        {
            Vector2 m = GetMousePosition();
            float d = hypotf(m.x - g.player_pos.x, m.y - g.player_pos.y);
            if (d > 1.0f) { aim = (Vector2){ (m.x - g.player_pos.x) / d, (m.y - g.player_pos.y) / d }; has_aim = true; }
        }

        if (has_aim)
        {
            g.fire_cd = 1.0f / fire_rate;
            spawn_bullet(g.player_pos, aim, 560.0f, 12.0f, ship_col);
            float t_out = (float)GetTime() * outer_speed;
            int ns = outer_sats > 64 ? 64 : outer_sats;
            for (int s = 0; s < ns; s++)
            {
                float ang = t_out + ((float)s / (float)ns) * 2.0f * PI;
                Vector2 sp = { g.player_pos.x + cosf(ang) * outer_radius, g.player_pos.y + sinf(ang) * outer_radius };
                spawn_bullet(sp, aim, 520.0f, 7.0f, MRUI_COL_AMBER);
            }
        }
    }

    g.wave_timer -= dt;
    if (g.wave_timer <= 0.0f && !g.boss_active)
    {
        g.wave++;
        g.wave_timer = 20.0f;
        spawn_float_text((Vector2){ sw * 0.5f, sh * 0.25f }, TextFormat("WAVE %d", g.wave), MRUI_COL_CYAN);
        if (g.wave % 5 == 0)
        {
            spawn_enemy(ENEMY_BOSS, (Vector2){ sw * 0.5f, 80.0f }, g.wave);
            spawn_float_text((Vector2){ sw * 0.5f, sh * 0.32f }, "SENTINEL CORE DETECTED", MRUI_COL_AMBER);
        }
    }

    g.spawn_cd -= dt;
    if (g.spawn_cd <= 0.0f)
    {
        g.spawn_cd = fmaxf(0.32f, 1.35f - (float)g.wave * 0.08f);
        int edge = GetRandomValue(0, 3);
        Vector2 sp = (edge == 0) ? (Vector2){ randf01() * sw, -20.0f } :
                     (edge == 1) ? (Vector2){ randf01() * sw, (float)sh + 20.0f } :
                     (edge == 2) ? (Vector2){ -20.0f, randf01() * sh } :
                                   (Vector2){ (float)sw + 20.0f, randf01() * sh };
        float roll = randf01();
        EnemyKind k = ENEMY_CHASER;
        if (g.wave >= 3 && roll < 0.22f) k = ENEMY_SHOOTER;
        else if (g.wave >= 2 && roll < 0.44f) k = ENEMY_SPLITTER;
        spawn_enemy(k, sp, g.wave);
    }

    Vector2 blade_pos[128];
    int nb = (blade_count < 1) ? 1 : (blade_count > 128 ? 128 : blade_count);
    for (int b = 0; b < nb; b++)
    {
        float frac = (float)b / (float)nb;
        float ang  = state->sim_time + frac * 2.0f * PI;
        float r    = orbit_radius + sinf(state->sim_time * 1.8f + frac * 4.0f * PI) * pulse_amp;
        blade_pos[b] = (Vector2){ g.player_pos.x + cosf(ang) * r, g.player_pos.y + sinf(ang) * r };
    }

    g.wave_hit_cd -= dt;
    bool aura_tick = (show_wave && wave_freq > 0 && wave_amp > 2.0f && g.wave_hit_cd <= 0.0f);
    if (aura_tick) g.wave_hit_cd = 0.22f;

    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &g.enemies[i];
        if (!e->alive) continue;
        if (e->hit_flash > 0.0f) e->hit_flash -= dt;
        e->rot += dt * (e->kind == ENEMY_BOSS ? 40.0f : 90.0f);

        float dx = g.player_pos.x - e->pos.x, dy = g.player_pos.y - e->pos.y;
        float d  = fmaxf(hypotf(dx, dy), 1.0f);
        Vector2 dir = { dx / d, dy / d };

        float spd = enemy_speed * (1.0f + (float)(g.wave - 1) * 0.05f);
        if (e->kind == ENEMY_SPLITTER) spd *= 0.78f;
        else if (e->kind == ENEMY_BOSS) spd *= 0.55f;

        if (e->kind == ENEMY_SHOOTER && d < 230.0f)
        {
            e->pos.x += (-dir.y) * spd * 0.75f * dt;
            e->pos.y += ( dir.x) * spd * 0.75f * dt;
        }
        else
        {
            e->pos.x += dir.x * spd * dt;
            e->pos.y += dir.y * spd * dt;
        }

        if (e->kind == ENEMY_SHOOTER || e->kind == ENEMY_BOSS)
        {
            e->shoot_cd -= dt;
            if (e->shoot_cd <= 0.0f)
            {
                if (e->kind == ENEMY_SHOOTER) { e->shoot_cd = 2.0f; spawn_ebullet(e->pos, dir, 220.0f, MRUI_COL_AMBER); }
                else
                {
                    e->shoot_cd = 1.65f;
                    for (int k = 0; k < 10; k++)
                    {
                        float a = e->rot * DEG2RAD + ((float)k / 10.0f) * 2.0f * PI;
                        spawn_ebullet(e->pos, (Vector2){ cosf(a), sinf(a) }, 195.0f, (Color){ 255, 110, 80, 255 });
                    }
                }
            }
        }

        for (int b = 0; b < nb && e->alive; b++)
        {
            if (hypotf(e->pos.x - blade_pos[b].x, e->pos.y - blade_pos[b].y) <= e->radius + blade_size)
                damage_enemy(e, 48.0f * dt + 4.0f * (e->hit_flash <= 0.0f ? 1.0f : 0.0f), (Vector2){ -dir.x, -dir.y });
        }

        if (aura_tick && e->alive && d <= wave_amp + e->radius)
            damage_enemy(e, 4.0f + (float)wave_freq * 0.8f, (Vector2){ -dir.x, -dir.y });

        if (e->alive && d <= e->radius + 13.0f)
            damage_player();
    }

    for (int i = 0; i < MAX_BULLETS; i++)
    {
        Bullet *b = &g.bullets[i];
        if (!b->alive) continue;
        b->pos.x += b->vel.x * dt;
        b->pos.y += b->vel.y * dt;
        b->life -= dt;
        if (b->life <= 0.0f || b->pos.x < -20 || b->pos.x > sw + 20 || b->pos.y < -20 || b->pos.y > sh + 20)
        {
            b->alive = false;
            continue;
        }
        for (int e = 0; e < MAX_ENEMIES; e++)
        {
            if (!g.enemies[e].alive) continue;
            if (hypotf(b->pos.x - g.enemies[e].pos.x, b->pos.y - g.enemies[e].pos.y) <= g.enemies[e].radius + 5.0f)
            {
                float bl = fmaxf(hypotf(b->vel.x, b->vel.y), 1.0f);
                damage_enemy(&g.enemies[e], b->dmg, (Vector2){ b->vel.x / bl, b->vel.y / bl });
                spawn_particles(b->pos, b->col, 4, 90.0f, 2.0f);
                b->alive = false;
                break;
            }
        }
    }

    for (int i = 0; i < MAX_EBULLETS; i++)
    {
        Bullet *b = &g.ebullets[i];
        if (!b->alive) continue;
        b->pos.x += b->vel.x * dt;
        b->pos.y += b->vel.y * dt;
        b->life -= dt;
        if (b->life <= 0.0f) { b->alive = false; continue; }
        if (hypotf(b->pos.x - g.player_pos.x, b->pos.y - g.player_pos.y) <= 14.0f)
        {
            b->alive = false;
            damage_player();
        }
    }

    for (int i = 0; i < MAX_GEMS; i++)
    {
        Gem *gm = &g.gems[i];
        if (!gm->alive) continue;
        gm->life -= dt;
        if (gm->life <= 0.0f) { gm->alive = false; continue; }
        gm->vel.x *= (1.0f - dt * 4.0f);
        gm->vel.y *= (1.0f - dt * 4.0f);

        float dx = g.player_pos.x - gm->pos.x, dy = g.player_pos.y - gm->pos.y;
        float d  = fmaxf(hypotf(dx, dy), 1.0f);
        if (d < 150.0f)
        {
            float pull = (1.0f - d / 150.0f) * 520.0f;
            gm->pos.x += (dx / d) * pull * dt;
            gm->pos.y += (dy / d) * pull * dt;
        }
        gm->pos.x += gm->vel.x * dt;
        gm->pos.y += gm->vel.y * dt;

        if (d < 18.0f)
        {
            gm->alive = false;
            if (gm->is_heal)
            {
                g.hp = fminf(g.hp + 1.0f, g.max_hp);
                spawn_float_text(g.player_pos, "+1 HP", MRUI_COL_OK);
            }
            else
            {
                g.xp += gm->value;
                g.score += gm->value;
                if (g.score > g.best_score) g.best_score = g.score;
                if (g.xp >= g.xp_next)
                {
                    g.xp -= g.xp_next;
                    g.level++;
                    g.xp_next = (int)((float)g.xp_next * 1.38f) + 12;
                    open_levelup_draft();
                }
            }
        }
    }

    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        Particle *p = &g.particles[i];
        if (!p->alive) continue;
        p->life -= dt;
        if (p->life <= 0.0f) { p->alive = false; continue; }
        p->pos.x += p->vel.x * dt;
        p->pos.y += p->vel.y * dt;
        p->vel.x *= (1.0f - dt * 3.5f);
        p->vel.y *= (1.0f - dt * 3.5f);
    }
    for (int i = 0; i < MAX_FLOAT_TXT; i++)
    {
        FloatText *f = &g.floats[i];
        if (!f->alive) continue;
        f->life -= dt;
        f->pos.y -= 28.0f * dt;
        if (f->life <= 0.0f) f->alive = false;
    }
}

static void draw_levelup_pie(MarshalHandleHeader *h, int sw, int sh)
{
    if (!g.levelup_open) return;
    g.levelup_anim = mrui_lerpf(g.levelup_anim, 1.0f, GetFrameTime() * 14.0f);
    DrawRectangle(0, 0, sw, sh, (Color){ 6, 9, 14, 155 });

    Vector2 c = { sw * 0.5f, sh * 0.5f };
    float open = g.levelup_anim;
    float r_in = 42.0f * open, r_out = 165.0f * open, slice = 120.0f;

    Vector2 m = GetMousePosition();
    float dist = hypotf(m.x - c.x, m.y - c.y);
    int hovered = -1;
    if (dist > 36.0f && dist < 210.0f)
    {
        float ang = atan2f(m.y - c.y, m.x - c.x) * RAD2DEG;
        if (ang < 0.0f) ang += 360.0f;
        hovered = (int)(fmodf(ang + 90.0f + slice * 0.5f, 360.0f) / slice) % 3;
    }

    for (int i = 0; i < 3; i++)
    {
        float mid_deg = -90.0f + (float)i * slice;
        bool sel = (i == hovered);
        Color fill = sel ? (Color){ 255, 178, 64, 170 } : MRUI_COL_GLASS_HI;
        DrawRing(c, r_in, r_out, mid_deg - slice * 0.5f + 3.0f, mid_deg + slice * 0.5f - 3.0f, 28, fill);
        DrawRingLines(c, r_in, r_out, mid_deg - slice * 0.5f + 3.0f, mid_deg + slice * 0.5f - 3.0f, 28, sel ? MRUI_COL_AMBER : MRUI_COL_CYAN);

        float rad = mid_deg * DEG2RAD;
        Vector2 lp = { c.x + cosf(rad) * (r_in + r_out) * 0.52f, c.y + sinf(rad) * (r_in + r_out) * 0.52f };
        mrui_draw_centered_text(upgrade_title(g.choices[i]), lp.x, lp.y - 8.0f, 15, sel ? MRUI_COL_VOID : MRUI_COL_TEXT);
        mrui_draw_centered_text(upgrade_sub(g.choices[i]), lp.x, lp.y + 10.0f, 11, sel ? MRUI_COL_VOID : MRUI_COL_CYAN);
    }

    DrawCircleV(c, r_in - 3.0f, MRUI_COL_GLASS);
    mrui_draw_centered_text(TextFormat("LVL %d", g.level), c.x, c.y - 6.0f, 14, MRUI_COL_AMBER);
    mrui_draw_centered_text("PICK 1", c.x, c.y + 10.0f, 10, MRUI_COL_TEXT_DIM);

    int chosen = -1;
    if (hovered >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) chosen = hovered;
    if (IsKeyPressed(KEY_ONE)) chosen = 0;
    if (IsKeyPressed(KEY_TWO)) chosen = 1;
    if (IsKeyPressed(KEY_THREE)) chosen = 2;

    if (chosen >= 0)
    {
        apply_upgrade(h, g.choices[chosen]);
        spawn_float_text(g.player_pos, upgrade_title(g.choices[chosen]), MRUI_COL_OK);
        spawn_particles(g.player_pos, MRUI_COL_AMBER, 24, 220.0f, 3.5f);
        g.levelup_open = false;
    }
}

static void draw_game_screen(AppState *state, int sw, int sh)
{
    MarshalHandleHeader *h = state->config;
    MarshalAccessReturnCode err;

    char   *title        = marshal_text_root_get(h, "title", "ORBITAL // UNRAVEL", &err);
    uint8   shape_mode   = marshal_enum_slot_root_get(h, "shape_mode", &err);
    int32   blade_count  = marshal_int32_root_get(h, "count", 12, &err);
    int32   sides        = marshal_int32_root_get(h, "sides", 6, &err);
    float   orbit_radius = marshal_real32_root_get(h, "orbit_radius", 140.0f, &err);
    float   blade_size   = marshal_real32_root_get(h, "element_size", 16.0f, &err);
    int32   outer_sats   = marshal_int32_root_get(h, "outer_count", 6, &err);
    float   outer_radius = marshal_real32_root_get(h, "outer_radius", 230.0f, &err);
    float   outer_speed  = marshal_real32_root_get(h, "outer_speed", -0.65f, &err);
    boolean show_wave    = marshal_boolean_root_get(h, "show_wave", TRUE, &err);
    int32   wave_freq    = marshal_int32_root_get(h, "wave_freq", 5, &err);
    float   wave_amp     = marshal_real32_root_get(h, "wave_amp", 72.0f, &err);
    float   pulse_amp    = marshal_real32_root_get(h, "pulse_amp", 14.0f, &err);
    int32   star_count   = marshal_int32_root_get(h, "star_count", 75, &err);
    float   star_drift   = marshal_real32_root_get(h, "star_drift", 0.55f, &err);
    boolean rainbow      = marshal_boolean_root_get(h, "rainbow", TRUE, &err);
    boolean show_trails  = marshal_boolean_root_get(h, "show_trails", TRUE, &err);
    boolean show_grid    = marshal_boolean_root_get(h, "show_grid", TRUE, &err);

    if (sides < 3) sides = 3;
    if (star_count < 0) star_count = 0;
    if (star_count > 256) star_count = 256;

    float rgb[3] = { 0.28f, 0.84f, 1.0f };
    marshal_real32_root_vector_get(h, "color_rgb", rgb, 3);
    Color ship_col = {
        (unsigned char)(mrui_clampf(rgb[0], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[1], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[2], 0.0f, 1.0f) * 255.0f),
        255
    };
    Vector3 ship_hsv = ColorToHSV(ship_col);
    float real_t = (float)GetTime();

    Vector2 shake_off = { 0, 0 };
    if (g.shake > 0.1f)
    {
        shake_off.x = (randf01() * 2.0f - 1.0f) * g.shake;
        shake_off.y = (randf01() * 2.0f - 1.0f) * g.shake;
    }
    Vector2 ppos = { g.player_pos.x + shake_off.x, g.player_pos.y + shake_off.y };

    /* Starfield */
    for (int i = 0; i < star_count; i++)
    {
        float bx = hash01(i * 3 + 1), by = hash01(i * 3 + 2), bz = 0.35f + hash01(i * 3 + 3) * 0.85f;
        float sx = fmodf(bx * (float)sw + real_t * 14.0f * star_drift * bz, (float)sw);
        float sy = fmodf(by * (float)sh + sinf(real_t * 0.6f * star_drift + (float)i) * 16.0f + (float)sh, (float)sh);
        Color sc = rainbow ? ColorFromHSV(fmodf(ship_hsv.x + hash01(i * 7) * 90.0f, 360.0f), 0.45f, 0.95f) : ship_col;
        sc.a = (unsigned char)(110.0f * bz);
        DrawCircleV((Vector2){ sx, sy }, 1.0f + bz * 1.4f, sc);
    }

    if (show_grid)
    {
        Vector2 c = { sw * 0.5f + shake_off.x * 0.25f, sh * 0.5f + shake_off.y * 0.25f };
        Color gc = { 24, 36, 54, (unsigned char)mrui_clampf(130.0f + g_audio.snare * 70.0f, 0.0f, 240.0f) };
        for (float rr = 80.0f; rr < fmaxf((float)sw, (float)sh) * 0.7f; rr += 80.0f)
            DrawCircleLines((int)c.x, (int)c.y, rr + g_audio.kick * 3.5f, gc);
        for (int a = 0; a < 12; a++)
        {
            float rad = (float)a * (PI / 6.0f);
            DrawLineEx((Vector2){ c.x + cosf(rad) * 40.0f, c.y + sinf(rad) * 40.0f },
                       (Vector2){ c.x + cosf(rad) * 700.0f, c.y + sinf(rad) * 700.0f }, 1.0f, gc);
        }
    }

    update_and_draw_beat_rings(ppos, GetFrameTime());

    for (int i = 0; i < MAX_GEMS; i++)
    {
        if (!g.gems[i].alive) continue;
        Vector2 gp = { g.gems[i].pos.x + shake_off.x, g.gems[i].pos.y + shake_off.y };
        DrawPoly(gp, 4, g.gems[i].is_heal ? 7.0f : 5.0f, (float)GetTime() * 140.0f,
                 g.gems[i].is_heal ? MRUI_COL_OK : (Color){ 90, 235, 255, 230 });
    }

    if (show_wave && wave_freq > 0 && wave_amp > 2.0f)
    {
        const int segs = 96;
        Vector2 prev = { 0 };
        float live_wamp = wave_amp * (1.0f + g_audio.lead * 0.20f + g_audio.kick * 0.10f);
        for (int s = 0; s <= segs; s++)
        {
            float t = (float)s / (float)segs;
            float theta = t * 2.0f * PI;
            float r = live_wamp * (0.76f + 0.24f * sinf((float)wave_freq * theta + state->sim_time * 1.5f));
            Vector2 pt = { ppos.x + cosf(theta) * r, ppos.y + sinf(theta) * r };
            if (s > 0)
            {
                Color wc = rainbow ? ColorFromHSV(fmodf(ship_hsv.x + t * 360.0f, 360.0f), 0.75f, 0.95f) : ship_col;
                wc.a = (unsigned char)mrui_clampf(95.0f + g_audio.lead * 95.0f, 0.0f, 240.0f);
                DrawLineEx(prev, pt, 1.4f + g_audio.lead * 1.4f, wc);
            }
            prev = pt;
        }
    }

    Color gscope = ship_col; gscope.a = (unsigned char)mrui_clampf(55.0f + g_audio.energy * 95.0f, 0.0f, 180.0f);
    draw_circular_oscilloscope(ppos, orbit_radius + g_audio.kick * 8.0f, 16.0f + g_audio.kick * 8.0f, gscope);
    DrawCircleLines((int)ppos.x, (int)ppos.y, orbit_radius + g_audio.kick * 8.0f, (Color){ 60, 88, 124, 90 });
    int nb = (blade_count < 1) ? 1 : (blade_count > 128 ? 128 : blade_count);
    Vector2 bpos[128];
    Color   bcol[128];
    for (int b = 0; b < nb; b++)
    {
        float frac = (float)b / (float)nb;
        float ang  = state->sim_time + frac * 2.0f * PI;
        float r    = orbit_radius + sinf(state->sim_time * 1.8f + frac * 4.0f * PI) * pulse_amp;
        bpos[b] = (Vector2){ ppos.x + cosf(ang) * r, ppos.y + sinf(ang) * r };
        bcol[b] = rainbow ? ColorFromHSV(fmodf(ship_hsv.x + frac * 360.0f, 360.0f), 0.78f, 0.96f) : ship_col;
    }
    if (show_trails && nb >= 2)
    {
        for (int b = 0; b < nb; b++)
        {
            Color tc = bcol[b]; tc.a = 80;
            DrawLineEx(bpos[b], bpos[(b + 1) % nb], 1.2f, tc);
        }
    }
    for (int b = 0; b < nb; b++)
    {
        float frac = (float)b / (float)nb;
        Color glow = bcol[b]; glow.a = 45;
        DrawCircleV(bpos[b], blade_size * 1.35f, glow);
        float rot = state->sim_time * 90.0f + frac * 360.0f;
        switch (shape_mode)
        {
            case 0: DrawCircleV(bpos[b], blade_size, bcol[b]); break;
            case 1: DrawPoly(bpos[b], sides, blade_size, rot, bcol[b]); DrawPolyLinesEx(bpos[b], sides, blade_size, rot, 1.2f, MRUI_COL_TEXT); break;
            case 2: draw_star_poly(bpos[b], sides, blade_size, blade_size * 0.45f, rot, bcol[b]); break;
            default: DrawRing(bpos[b], blade_size * 0.55f, blade_size, 0, 360, 18, bcol[b]); break;
        }
    }

    if (outer_sats > 0)
    {
        DrawCircleLines((int)ppos.x, (int)ppos.y, outer_radius, (Color){ 60, 76, 104, 65 });
        float t_out = real_t * outer_speed;
        int ns = outer_sats > 64 ? 64 : outer_sats;
        for (int s = 0; s < ns; s++)
        {
            float ang = t_out + ((float)s / (float)ns) * 2.0f * PI;
            Vector2 sp = { ppos.x + cosf(ang) * outer_radius, ppos.y + sinf(ang) * outer_radius };
            DrawPoly(sp, 4, 8.0f, ang * RAD2DEG + 45.0f, MRUI_COL_AMBER);
            DrawPolyLinesEx(sp, 4, 11.0f, ang * RAD2DEG + 45.0f, 1.2f, MRUI_COL_TEXT);
        }
    }

    if (!g.game_over)
    {
        bool blink = (g.invuln_timer > 0.0f && ((int)(GetTime() * 18.0) % 2 == 0));
        if (!blink)
        {
            Color glow = ship_col; glow.a = 65;
            DrawCircleV(ppos, 20.0f, glow);
            DrawPoly(ppos, 6, 13.0f, (float)GetTime() * 45.0f, ship_col);
            DrawPolyLinesEx(ppos, 6, 15.0f, (float)GetTime() * 45.0f, 1.6f, MRUI_COL_TEXT);
        }
        float dash_ready = 1.0f - mrui_clampf(g.dash_cd / 1.15f, 0.0f, 1.0f);
        DrawRing(ppos, 20.0f, 22.0f, -90.0f, -90.0f + dash_ready * 360.0f, 28,
                 dash_ready >= 0.99f ? MRUI_COL_CYAN : MRUI_COL_RING_DIM);
    }

    Enemy *boss_ptr = NULL;
    for (int i = 0; i < MAX_ENEMIES; i++)
    {
        Enemy *e = &g.enemies[i];
        if (!e->alive) continue;
        Vector2 ep = { e->pos.x + shake_off.x, e->pos.y + shake_off.y };
        Color col = (e->hit_flash > 0.0f) ? WHITE :
                    (e->kind == ENEMY_BOSS ? MRUI_COL_AMBER :
                    (e->kind == ENEMY_SPLITTER ? (Color){ 235, 95, 255, 255 } :
                    (e->kind == ENEMY_SHOOTER ? (Color){ 255, 190, 68, 255 } : (Color){ 255, 76, 102, 255 })));
        int ps = (e->kind == ENEMY_CHASER) ? 3 : (e->kind == ENEMY_SPLITTER ? 6 : (e->kind == ENEMY_SHOOTER ? 4 : 8));
        Color eg = col; eg.a = 45;
        DrawCircleV(ep, e->radius * 1.35f, eg);
        DrawPoly(ep, ps, e->radius, e->rot, col);
        DrawPolyLinesEx(ep, ps, e->radius, e->rot, 1.5f, MRUI_COL_TEXT);
        if (e->kind == ENEMY_BOSS)
        {
            boss_ptr = e;
            DrawRing(ep, e->radius + 7.0f, e->radius + 10.0f, -90.0f, -90.0f + (e->hp / e->max_hp) * 360.0f, 40, MRUI_COL_AMBER);
        }
        else if (e->hp < e->max_hp)
        {
            float bw = e->radius * 2.0f;
            DrawRectangle((int)(ep.x - bw * 0.5f), (int)(ep.y - e->radius - 8), (int)bw, 3, MRUI_COL_GLASS);
            DrawRectangle((int)(ep.x - bw * 0.5f), (int)(ep.y - e->radius - 8), (int)(bw * (e->hp / e->max_hp)), 3, col);
        }
    }

    for (int i = 0; i < MAX_BULLETS; i++)
    {
        if (!g.bullets[i].alive) continue;
        Vector2 bp = { g.bullets[i].pos.x + shake_off.x, g.bullets[i].pos.y + shake_off.y };
        DrawCircleV(bp, 4.2f, g.bullets[i].col);
        DrawCircleV(bp, 2.0f, WHITE);
    }
    for (int i = 0; i < MAX_EBULLETS; i++)
    {
        if (!g.ebullets[i].alive) continue;
        Vector2 bp = { g.ebullets[i].pos.x + shake_off.x, g.ebullets[i].pos.y + shake_off.y };
        DrawCircleV(bp, 5.5f, g.ebullets[i].col);
        DrawCircleV(bp, 2.5f, WHITE);
    }
    for (int i = 0; i < MAX_PARTICLES; i++)
    {
        Particle *p = &g.particles[i];
        if (!p->alive) continue;
        Color c = p->col; c.a = (unsigned char)(230.0f * (p->life / p->max_life));
        DrawCircleV((Vector2){ p->pos.x + shake_off.x, p->pos.y + shake_off.y }, p->size, c);
    }
    for (int i = 0; i < MAX_FLOAT_TXT; i++)
    {
        FloatText *f = &g.floats[i];
        if (!f->alive) continue;
        Color c = f->col; c.a = (unsigned char)(255.0f * mrui_clampf(f->life / 0.85f, 0.0f, 1.0f));
        mrui_draw_centered_text(f->text, f->pos.x, f->pos.y, 13, c);
    }

    /* HUD */
    for (int i = 0; i < (int)g.max_hp; i++)
    {
        Vector2 hp_p = { 26.0f + (float)i * 22.0f, 24.0f };
        if (i < (int)g.hp) DrawPoly(hp_p, 4, 8.0f, 45.0f, MRUI_COL_OK);
        else               DrawPolyLinesEx(hp_p, 4, 8.0f, 45.0f, 1.4f, MRUI_COL_RING_DIM);
    }
    Rectangle xp_bg = { 18, 40, 190, 8 };
    DrawRectangleRec(xp_bg, MRUI_COL_GLASS_HI);
    DrawRectangle(18, 40, (int)(190.0f * mrui_clampf((float)g.xp / (float)g.xp_next, 0.0f, 1.0f)), 8, MRUI_COL_CYAN);
    DrawRectangleLinesEx(xp_bg, 1.0f, MRUI_COL_RING_DIM);
    DrawText(TextFormat("LVL %d   WAVE %d", g.level, g.wave), 18, 54, 13, MRUI_COL_TEXT);

    bool ui_busy = (state->ui.active_widget != -1 || state->ui.pie_open || mrui_is_ctrl_down());
    if (draw_seduce_button((Rectangle){ 18, 76, 138, 26 }, "BACK TO VISUAL", MRUI_COL_RING_DIM, ui_busy))
    {
        g.screen = SCREEN_VISUALIZER;
        g.paused = false;
        g.levelup_open = false;
        return;
    }

    if (boss_ptr != NULL)
    {
        Rectangle br = { sw * 0.5f - 180.0f, 16.0f, 360.0f, 14.0f };
        DrawRectangleRec(br, MRUI_COL_GLASS_HI);
        DrawRectangle((int)br.x, (int)br.y, (int)(br.width * (boss_ptr->hp / boss_ptr->max_hp)), (int)br.height, MRUI_COL_AMBER);
        DrawRectangleLinesEx(br, 1.0f, MRUI_COL_AMBER);
        mrui_draw_centered_text("SENTINEL CORE", sw * 0.5f, 40.0f, 12, MRUI_COL_AMBER);
    }
    else if (title && title[0])
    {
        mrui_draw_centered_text(title, sw * 0.5f, 24.0f, 18, (Color){ 200, 220, 245, 190 });
    }

    DrawText(TextFormat("SCORE %d   BEST %d   KILLS %d", g.score, g.best_score, g.kills), sw - 340, 18, 13, MRUI_COL_TEXT);

    if (g.paused && !g.game_over && !g.levelup_open)
        mrui_draw_centered_text("PAUSED  (P: RESUME  |  CTRL+RMB: EDIT MARSHAL)", sw * 0.5f, 56.0f, 13, MRUI_COL_AMBER);

    if (g.game_over)
    {
        DrawRectangle(0, 0, sw, sh, (Color){ 8, 10, 16, 175 });
        mrui_draw_centered_text("CORE UNRAVELED", sw * 0.5f, sh * 0.40f, 36, (Color){ 255, 86, 106, 255 });
        mrui_draw_centered_text(TextFormat("WAVE %d  |  LEVEL %d  |  SCORE %d  |  BEST %d", g.wave, g.level, g.score, g.best_score),
                                sw * 0.5f, sh * 0.48f, 16, MRUI_COL_TEXT);
        if (draw_seduce_button((Rectangle){ sw * 0.5f - 230.0f, sh * 0.55f, 210.0f, 36.0f }, "RETRY RUN (R)", MRUI_COL_CYAN, ui_busy))
            start_new_run(state, false);
        if (draw_seduce_button((Rectangle){ sw * 0.5f + 20.0f, sh * 0.55f, 210.0f, 36.0f }, "MAIN VISUALIZER", MRUI_COL_AMBER, ui_busy))
        {
            g.screen = SCREEN_VISUALIZER;
            g.game_over = false;
        }
    }

    draw_levelup_pie(h, sw, sh);
}

/* ---------- Compositional Multi-Section 5-Channel Chiptune Engine ---------- */

#define CHIP_SAMPLE_RATE 44100
#define CHIP_BUF_SAMPLES 1024
#define CHIP_DELAY_LEN   11025  /* ~250ms chiptune echo ring buffer */

typedef struct {
    int root;      /* bass root MIDI note */
    int notes[4];  /* voice-led 7th/9th chord tones */
    bool dominant; /* uses G# harmonic minor leading tone */
} ChipChord;

typedef struct {
    bool         ready;
    AudioStream  stream;
    short        pcm[CHIP_BUF_SAMPLES];
    float        echo_buf[CHIP_DELAY_LEN];
    int          echo_pos;

    /* Sequencer & song form */
    double       step_phase;
    int          step_in_section;  /* 0..63 (4 bars of 16th notes) */
    int          form_pos;         /* position in song form */
    int          section;          /* 0=Verse A, 1=Verse A', 2=Chorus B, 3=Bridge C */
    int          arp_mode;         /* 0=Up, 1=UpDown, 2=Broken, 3=Shimmer */
    int          fill_style;       /* 0..2 randomized phrase-end drum fill */
    int          pass_count;

    /* Channel 1: Expressive Pulse Lead (variable duty + delayed vibrato + glide) */
    float        lead_phase;
    float        lead_freq;
    float        lead_target_freq;
    float        lead_env;
    float        lead_age;         /* seconds since note trigger (for delayed vibrato) */
    float        lead_duty;

    /* Channel 2: Voice-led Counter-Melody / Arp */
    float        arp_phase;
    float        arp_freq;
    float        arp_env;
    float        arp_duty;

    /* Channel 3: Walking NES 4-bit Triangle Bass */
    float        bass_phase;
    float        bass_freq;
    float        bass_env;

    /* Channel 4: Drums + Toms + Crash */
    float        kick_phase;
    float        kick_env;
    float        snare_env;
    float        snare_tone_phase;
    float        hat_env;
    float        crash_env;
    float        tom_phase;
    float        tom_freq;
    float        tom_env;

    /* PRNG & LFSR noise */
    unsigned int lfsr;
    unsigned int rng;
} ChiptuneSynth;

static ChiptuneSynth g_chip = { 0 };

static float midi_to_hz(int note)
{
    return 440.0f * powf(2.0f, (float)(note - 69) / 12.0f);
}

static unsigned int chip_rand(void)
{
    if (g_chip.rng == 0) g_chip.rng = 0x13579BDFu;
    g_chip.rng ^= g_chip.rng << 13;
    g_chip.rng ^= g_chip.rng >> 17;
    g_chip.rng ^= g_chip.rng << 5;
    return g_chip.rng;
}

static float chip_randf(void)
{
    return (float)(chip_rand() & 0xFFFFu) / 65535.0f;
}

static float chip_lfsr_next(void)
{
    if (g_chip.lfsr == 0) g_chip.lfsr = 0x7FFFu;
    unsigned int bit = ((g_chip.lfsr ^ (g_chip.lfsr >> 1)) & 1u);
    g_chip.lfsr = (g_chip.lfsr >> 1) | (bit << 14);
    return (g_chip.lfsr & 1u) ? 1.0f : -1.0f;
}

/* Snap any MIDI note to the active A natural minor (or harmonic minor on V7) scale */
static int snap_to_a_minor(int note, bool harmonic_dominant)
{
    static const int NAT_MINOR[7]  = { 0, 2, 3, 5, 7, 8, 10 };
    static const int HARM_MINOR[7] = { 0, 2, 3, 5, 7, 8, 11 };
    const int *scale = harmonic_dominant ? HARM_MINOR : NAT_MINOR;
    int rel = note - 57; /* A3 = 57 */
    int oct = (rel >= 0) ? (rel / 12) : ((rel - 11) / 12);
    int pc  = rel - oct * 12;
    int best = scale[0], best_d = 99;
    for (int i = 0; i < 7; i++)
    {
        int d = abs(pc - scale[i]);
        if (d < best_d) { best_d = d; best = scale[i]; }
    }
    return 57 + oct * 12 + best;
}

static void update_chiptune_audio(MarshalHandleHeader *h)
{
    MarshalAccessReturnCode err;
    boolean enabled = marshal_boolean_root_get(h, "music_enabled", TRUE, &err);
    float   volume  = marshal_real32_root_get(h, "music_volume", 0.38f, &err);
    volume = mrui_clampf(volume, 0.0f, 1.0f);

    if (!IsAudioDeviceReady())
        InitAudioDevice();

    if (!g_chip.ready && IsAudioDeviceReady())
    {
        SetAudioStreamBufferSizeDefault(CHIP_BUF_SAMPLES);
        g_chip.stream = LoadAudioStream(CHIP_SAMPLE_RATE, 16, 1);
        PlayAudioStream(g_chip.stream);
        g_chip.lfsr = 0x5A3Cu;
        g_chip.rng  = 0x2468ACE1u ^ (unsigned int)GetRandomValue(1, 99999);
        g_chip.lead_duty = 0.25f;
        g_chip.arp_duty  = 0.125f;
        g_chip.ready = true;
    }

    if (!g_chip.ready || !IsAudioStreamProcessed(g_chip.stream))
        return;

    if (!enabled || volume <= 0.001f)
    {
        memset(g_chip.pcm, 0, sizeof(g_chip.pcm));
        UpdateAudioStream(g_chip.stream, g_chip.pcm, CHIP_BUF_SAMPLES);
        g_audio.kick *= 0.85f; g_audio.snare *= 0.85f; g_audio.lead *= 0.85f;
        g_audio.arp *= 0.85f;  g_audio.bass *= 0.85f;  g_audio.energy *= 0.85f;
        memset(g_audio.scope, 0, sizeof(g_audio.scope));
        return;
    }

    /*
     * 4 Harmonically Distinct Sections (8 half-bar chord slots each = 4 bars):
     * Voice-led 7th & 9th voicings around A3-E5 for smooth harmonic motion.
     */
    static const ChipChord PROG[4][8] = {
        /* Section 0 — Verse A: Am7 -> Fmaj7 -> Dm9 -> E7 (classic minor turnaround) */
        {
            { 45, { 57, 60, 64, 67 }, false }, { 45, { 57, 60, 64, 67 }, false },
            { 41, { 57, 60, 64, 65 }, false }, { 41, { 57, 60, 64, 65 }, false },
            { 38, { 57, 60, 62, 64 }, false }, { 38, { 57, 60, 62, 64 }, false },
            { 40, { 56, 59, 62, 64 }, true  }, { 40, { 56, 59, 64, 68 }, true  }
        },
        /* Section 1 — Verse A': Am7 -> Cadd9 -> G6 -> Fmaj7 / E7 (brighter lift) */
        {
            { 45, { 57, 60, 64, 67 }, false }, { 45, { 57, 60, 64, 69 }, false },
            { 48, { 55, 60, 62, 64 }, false }, { 48, { 55, 60, 64, 67 }, false },
            { 43, { 55, 59, 62, 64 }, false }, { 43, { 55, 59, 62, 67 }, false },
            { 41, { 57, 60, 64, 65 }, false }, { 40, { 56, 59, 62, 68 }, true  }
        },
        /* Section 2 — Chorus B: "Royal Road" Fmaj7 -> G6 -> Em7 -> Am7 (soaring climax) */
        {
            { 41, { 57, 60, 64, 69 }, false }, { 41, { 57, 60, 65, 69 }, false },
            { 43, { 59, 62, 64, 67 }, false }, { 43, { 59, 62, 67, 71 }, false },
            { 40, { 59, 62, 64, 67 }, false }, { 40, { 59, 64, 67, 71 }, false },
            { 45, { 57, 60, 64, 69 }, false }, { 45, { 60, 64, 67, 72 }, false }
        },
        /* Section 3 — Cosmic Bridge C: Circle of Fifths Dm7 -> G13 -> Cmaj7 -> Bdim7 / E7 */
        {
            { 38, { 57, 60, 62, 65 }, false }, { 38, { 57, 60, 65, 69 }, false },
            { 43, { 57, 59, 62, 65 }, false }, { 43, { 59, 62, 64, 67 }, false },
            { 48, { 55, 59, 60, 64 }, false }, { 48, { 59, 60, 64, 67 }, false },
            { 47, { 56, 59, 62, 65 }, true  }, { 40, { 56, 59, 62, 68 }, true  }
        }
    };

    /* 4 Distinct Composed Melodic Motifs (call-and-response, 0 = rest, -1 = sustain) */
    static const int MOTIFS[4][64] = {
        /* Verse A: moody rhythmic call-and-response */
        {
            69, -1, 72,  0, 76, -1, 74, 72,   74, -1, 72,  0, 69, -1,  0,  0,
            69, -1, 72,  0, 77, -1, 76, 72,   76, -1,  0, 74, 72, -1,  0,  0,
            74, -1, 77,  0, 81, -1, 79, 77,   76, -1, 74,  0, 72, -1, 74,  0,
            76, -1,  0, 74, 72, -1, 71, -1,   68, -1, 71,  0, 76, -1,  0,  0
        },
        /* Verse A': brighter upward answer */
        {
            76, -1, 72,  0, 69,  0, 72, 74,   76, -1, 79, -1, 76, -1,  0,  0,
            79, -1, 76,  0, 72,  0, 74, 76,   74, -1, 72, -1, 74, -1,  0,  0,
            74, -1, 79,  0, 76, -1, 74, 71,   72, -1, 74,  0, 76, -1,  0,  0,
            77, -1, 76,  0, 74,  0, 72,  0,   71, -1, 74,  0, 76, -1, 80,  0
        },
        /* Chorus B: heroic soaring arc */
        {
            81, -1,  0, 79, 77, -1, 76, 74,   76, -1, 79, -1, 81, -1,  0,  0,
            83, -1,  0, 81, 79, -1, 76, 74,   76, -1,  0, 79, 83, -1,  0,  0,
            84, -1, 83,  0, 79, -1, 76, -1,   79, -1, 83,  0, 84, -1, 86,  0,
            88, -1, 84,  0, 81, -1, 79, 76,   81, -1,  0, 79, 76, -1,  0,  0
        },
        /* Bridge C: crystalline cosmic arpeggiated melody */
        {
            77, -1, 74,  0, 72,  0, 69, -1,   74, -1, 77,  0, 81, -1,  0,  0,
            79, -1, 76,  0, 74,  0, 71, -1,   74, -1, 79,  0, 83, -1,  0,  0,
            84, -1, 81,  0, 79,  0, 76, -1,   79, -1, 84,  0, 83, -1, 79,  0,
            77, -1, 74,  0, 71,  0, 68, -1,   71, -1, 74,  0, 76, -1, 80, -1
        }
    };

    /* Song Form sequence: A -> A' -> B -> A' -> B -> C */
    static const int SONG_FORM[6] = { 0, 1, 2, 1, 2, 3 };

    bool in_game = (g.screen == SCREEN_GAME && !g.game_over);
    bool is_boss = (in_game && g.boss_active);
    float bpm = is_boss ? 148.0f : (in_game ? 136.0f : 112.0f);
    double samples_per_step = ((double)CHIP_SAMPLE_RATE * 60.0) / ((double)bpm * 4.0);
    const float inv_sr = 1.0f / (float)CHIP_SAMPLE_RATE;

    /* Dotted-8th echo tap length synced to BPM */
    int delay_samples = (int)(samples_per_step * 3.0);
    if (delay_samples < 1000) delay_samples = 1000;
    if (delay_samples >= CHIP_DELAY_LEN) delay_samples = CHIP_DELAY_LEN - 1;

    float peak_kick = 0.0f, peak_snare = 0.0f, peak_hat = 0.0f, peak_lead = 0.0f, peak_arp = 0.0f, peak_crash = 0.0f;
    bool  kick_triggered = false, crash_triggered = false;

    for (int i = 0; i < CHIP_BUF_SAMPLES; i++)
    {
        if (g_chip.step_phase <= 0.0)
        {
            /* Section boundary: pick next section, duty cycle, arp pattern & fill style */
            if (g_chip.step_in_section == 0)
            {
                if (is_boss)
                    g_chip.section = (g_chip.pass_count & 1) ? 3 : 2; /* Boss alternates Chorus & Bridge */
                else
                    g_chip.section = SONG_FORM[g_chip.form_pos % 6];

                /* Occasional probabilistic detour to Bridge or Chorus so it never feels rigid */
                if (!is_boss && g_chip.pass_count > 1 && chip_randf() < 0.18f)
                    g_chip.section = (int)(chip_rand() % 4);

                g_chip.arp_mode   = (g_chip.section + (int)(chip_rand() % 2)) & 3;
                g_chip.fill_style = (int)(chip_rand() % 3);
                g_chip.lead_duty  = (g_chip.section == 2 || is_boss) ? 0.125f : (g_chip.section == 3 ? 0.50f : 0.25f);
                g_chip.arp_duty   = (g_chip.section == 3) ? 0.25f : 0.125f;

                /* Crash cymbal on Chorus or Bridge downbeat in combat */
                if (in_game && (g_chip.section == 2 || g_chip.section == 3))
                {
                    g_chip.crash_env = 0.85f;
                    crash_triggered = true;
                }
                else if (!in_game && g_chip.section == 2)
                {
                    crash_triggered = true;
                }
            }

            int sec  = g_chip.section;
            int s    = g_chip.step_in_section;
            int slot = (s >> 3) & 7;      /* half-bar chord slot 0..7 */
            int sub  = s & 15;            /* 16th-note within bar */
            bool last_bar = (s >= 48);
            const ChipChord *ch = &PROG[sec][slot];
            const ChipChord *next_ch = &PROG[sec][(slot + 1) & 7];

            /* ---- 1. Expressive Lead with Musical Variations ---- */
            int mnote = MOTIFS[sec][s];
            if (mnote > 0)
            {
                int play_note = mnote;
                /* Subtle probabilistic ornamentation on repeats (never out of key!) */
                if (g_chip.pass_count > 0)
                {
                    float r = chip_randf();
                    if (r < 0.12f)
                        play_note = snap_to_a_minor(mnote + 2, ch->dominant);   /* upper neighbor */
                    else if (r < 0.20f)
                        play_note = snap_to_a_minor(mnote - 2, ch->dominant);   /* lower neighbor */
                    else if (r < 0.25f && sec == 2)
                        play_note = mnote + 12;                                 /* octave lift in chorus */
                }
                /* In visualizer mode, keep the bridge/verse spacious & dreamy */
                bool play_it = in_game || (sec == 2) || (sub % 2 == 0) || (chip_randf() < 0.7f);
                if (play_it)
                {
                    float hz = midi_to_hz(play_note + (is_boss && sec == 2 ? 0 : 0));
                    if (g_chip.lead_freq < 20.0f) g_chip.lead_freq = hz;
                    g_chip.lead_target_freq = hz;
                    /* Instant snap on most notes, occasional smooth portamento glide */
                    if (chip_randf() > 0.22f) g_chip.lead_freq = hz;
                    g_chip.lead_env = in_game ? 1.0f : 0.72f;
                    g_chip.lead_age = 0.0f;
                }
            }
            else if (mnote == 0)
            {
                /* Occasional subtle 16th-note passing grace note in combat */
                if (in_game && (sub == 7 || sub == 15) && chip_randf() < 0.24f)
                {
                    int grace = ch->notes[chip_rand() % 4] + 12;
                    g_chip.lead_freq = g_chip.lead_target_freq = midi_to_hz(grace);
                    g_chip.lead_env  = 0.55f;
                    g_chip.lead_age  = 0.0f;
                }
            }
            /* Note: mnote == -1 sustains the previous note smoothly! */

            /* ---- 2. Voice-Led Chiptune Arpeggio ---- */
            int arp_idx = 0;
            switch (g_chip.arp_mode)
            {
                case 0: arp_idx = s & 3; break;                                     /* Up: 0 1 2 3 */
                case 1: { static const int ud[6] = {0,1,2,3,2,1}; arp_idx = ud[s % 6]; } break;
                case 2: { static const int br[4] = {0,2,1,3}; arp_idx = br[s & 3]; } break;
                default: arp_idx = (3 - (s & 3)); break;                            /* Down shimmer */
            }
            int arp_oct = ((sec == 2 || is_boss) && (sub >= 8) && (s & 1)) ? 12 : 0;
            g_chip.arp_freq = midi_to_hz(ch->notes[arp_idx] + arp_oct);
            g_chip.arp_env  = (sub % 4 == 0) ? 0.90f : 0.62f;

            /* ---- 3. Melodic Walking / Syncopated Triangle Bass ---- */
            int bass_n = ch->root;
            if (sub == 0 || sub == 8)
                bass_n = ch->root;
            else if (sub == 4 || sub == 12)
                bass_n = ch->root + 7;                  /* perfect 5th */
            else if (sub == 6 || sub == 10)
                bass_n = ch->root + 12;                 /* octave bounce */
            else if (sub == 14 || sub == 15)
            {
                /* Chromatic / diatonic approach note leading into next bar's root! */
                int step_dir = (next_ch->root >= ch->root) ? -1 : 1;
                bass_n = next_ch->root + step_dir;
            }
            else if (sub == 2)
                bass_n = ch->root + (in_game ? 12 : 0);

            if (in_game || (sub % 2 == 0))
            {
                g_chip.bass_freq = midi_to_hz(bass_n);
                g_chip.bass_env  = (sub % 4 == 0) ? 1.0f : 0.78f;
            }

            /* ---- 4. Dynamic Percussion + Phrase-End Drum Fills ---- */
            bool is_fill = (last_bar && sub >= 8 && (in_game || sec == 3));
            if (is_fill)
            {
                /* Descending 8-bit tom / snare fill into next section */
                if (g_chip.fill_style == 0)
                {
                    if (sub == 8 || sub == 10 || sub == 12 || sub == 14)
                    {
                        g_chip.tom_freq = 260.0f - (float)(sub - 8) * 22.0f;
                        g_chip.tom_env  = 0.95f;
                    }
                    if (sub == 15) g_chip.snare_env = 0.9f;
                }
                else if (g_chip.fill_style == 1)
                {
                    if (sub >= 12) { g_chip.snare_env = 0.55f + (float)(sub - 12) * 0.14f; }
                    if (sub == 8 || sub == 11) { g_chip.kick_env = 0.95f; g_chip.kick_phase = 0.0f; }
                }
                else
                {
                    if ((sub & 1) == 0)
                    {
                        g_chip.tom_freq = 220.0f - (float)(sub - 8) * 18.0f;
                        g_chip.tom_env  = 0.85f;
                    }
                    else g_chip.snare_env = 0.65f;
                }
            }
            else if (in_game)
            {
                if (sub == 0 || sub == 8 || (sec == 2 && sub == 10) || (is_boss && sub == 6))
                {
                    g_chip.kick_env = 1.0f;
                    g_chip.kick_phase = 0.0f;
                    kick_triggered = true;
                }
                if (sub == 4 || sub == 12)
                    g_chip.snare_env = 1.0f;
                else if ((sub == 15 || sub == 7) && chip_randf() < 0.25f)
                    g_chip.snare_env = 0.35f; /* ghost snare */

                if ((sub & 1) == 1 || is_boss)
                    g_chip.hat_env = (sub % 4 == 2) ? 0.72f : 0.42f;
            }
            else
            {
                /* Visualizer: gentle pulse; Bridge breaks down to pure airy arps + bass */
                if (sec != 3)
                {
                    if (sub == 0 || (sec == 2 && sub == 8)) { g_chip.kick_env = 0.48f; g_chip.kick_phase = 0.0f; kick_triggered = true; }
                    if (sub == 2 || sub == 6 || sub == 10 || sub == 14) g_chip.hat_env = 0.26f;
                }
            }

            g_chip.step_in_section++;
            if (g_chip.step_in_section >= 64)
            {
                g_chip.step_in_section = 0;
                g_chip.form_pos++;
                g_chip.pass_count++;
            }
            g_chip.step_phase += samples_per_step;
        }
        g_chip.step_phase -= 1.0;

        /* ---- Audio Sample Synthesis ---- */
        /* Smooth lead portamento + delayed vibrato (swells in after 90ms) */
        g_chip.lead_freq += (g_chip.lead_target_freq - g_chip.lead_freq) * 0.008f;
        g_chip.lead_age  += inv_sr;
        float vib_depth = mrui_clampf((g_chip.lead_age - 0.09f) * 3.5f, 0.0f, 1.0f) * 0.0075f;
        float vib = 1.0f + vib_depth * sinf(g_chip.lead_age * 36.0f);
        g_chip.lead_phase = fmodf(g_chip.lead_phase + g_chip.lead_freq * vib * inv_sr, 1.0f);
        float s_lead = ((g_chip.lead_phase < g_chip.lead_duty) ? 1.0f : -1.0f) * g_chip.lead_env * 0.21f;

        /* Dotted-8th chiptune echo on Lead */
        int read_idx = (g_chip.echo_pos - delay_samples + CHIP_DELAY_LEN) % CHIP_DELAY_LEN;
        float echo_out = g_chip.echo_buf[read_idx];
        g_chip.echo_buf[g_chip.echo_pos] = s_lead + echo_out * 0.34f;
        g_chip.echo_pos = (g_chip.echo_pos + 1) % CHIP_DELAY_LEN;

        /* Voice-led Arp */
        g_chip.arp_phase = fmodf(g_chip.arp_phase + g_chip.arp_freq * inv_sr, 1.0f);
        float s_arp = ((g_chip.arp_phase < g_chip.arp_duty) ? 1.0f : -1.0f) * g_chip.arp_env * 0.12f;

        /* 4-bit quantized NES Triangle Bass */
        g_chip.bass_phase = fmodf(g_chip.bass_phase + g_chip.bass_freq * inv_sr, 1.0f);
        float tri = 4.0f * fabsf(g_chip.bass_phase - 0.5f) - 1.0f;
        tri = roundf(tri * 7.5f) / 7.5f;
        float s_bass = tri * g_chip.bass_env * 0.28f;

        /* Drums: Kick, Snare (noise + body), Hat, Tom, Crash */
        float kick_hz = 42.0f + 130.0f * g_chip.kick_env * g_chip.kick_env;
        g_chip.kick_phase = fmodf(g_chip.kick_phase + kick_hz * inv_sr, 1.0f);
        float s_kick = sinf(g_chip.kick_phase * 2.0f * PI) * g_chip.kick_env * 0.34f;

        float tom_hz = g_chip.tom_freq * (0.55f + 0.45f * g_chip.tom_env);
        g_chip.tom_phase = fmodf(g_chip.tom_phase + tom_hz * inv_sr, 1.0f);
        float s_tom = sinf(g_chip.tom_phase * 2.0f * PI) * g_chip.tom_env * 0.24f;

        g_chip.snare_tone_phase = fmodf(g_chip.snare_tone_phase + 195.0f * inv_sr, 1.0f);
        float noise = chip_lfsr_next();
        float s_snare = (noise * 0.72f + sinf(g_chip.snare_tone_phase * 2.0f * PI) * 0.28f) * g_chip.snare_env * 0.22f;
        float s_hat   = noise * g_chip.hat_env * 0.09f;
        float s_crash = noise * g_chip.crash_env * 0.14f;

        /* Envelopes */
        g_chip.lead_env  *= 0.99990f;
        g_chip.arp_env   *= 0.99945f;
        g_chip.bass_env  *= 0.99988f;
        g_chip.kick_env  *= 0.99900f;
        g_chip.tom_env   *= 0.99925f;
        g_chip.snare_env *= 0.99915f;
        g_chip.hat_env   *= 0.99770f;
        g_chip.crash_env *= 0.99985f;

        /* Mix + gentle soft saturation */
        float mix = (s_lead + echo_out * 0.36f + s_arp + s_bass + s_kick + s_tom + s_snare + s_hat + s_crash) * volume;
        mix = tanhf(mix);
        g_chip.pcm[i] = (short)(mix * 31000.0f);

        if (g_chip.kick_env  > peak_kick)  peak_kick  = g_chip.kick_env;
        if (g_chip.snare_env > peak_snare) peak_snare = g_chip.snare_env;
        if (g_chip.hat_env   > peak_hat)   peak_hat   = g_chip.hat_env;
        if (g_chip.lead_env  > peak_lead)  peak_lead  = g_chip.lead_env;
        if (g_chip.arp_env   > peak_arp)   peak_arp   = g_chip.arp_env;
        if (g_chip.crash_env > peak_crash) peak_crash = g_chip.crash_env;
    }

    UpdateAudioStream(g_chip.stream, g_chip.pcm, CHIP_BUF_SAMPLES);

    /* Publish smooth audio-reactive envelopes & live 128-point oscilloscope to visuals */
    g_audio.kick    = mrui_lerpf(g_audio.kick,  peak_kick,  0.55f);
    g_audio.snare   = mrui_lerpf(g_audio.snare, peak_snare, 0.55f);
    g_audio.hat     = mrui_lerpf(g_audio.hat,   peak_hat,   0.50f);
    g_audio.lead    = mrui_lerpf(g_audio.lead,  peak_lead,  0.40f);
    g_audio.arp     = mrui_lerpf(g_audio.arp,   peak_arp,   0.50f);
    g_audio.bass    = mrui_lerpf(g_audio.bass,  g_chip.bass_env, 0.40f);
    g_audio.crash   = mrui_lerpf(g_audio.crash, peak_crash, 0.45f);
    g_audio.energy  = mrui_clampf(g_audio.kick * 0.45f + g_audio.snare * 0.35f + g_audio.lead * 0.35f, 0.0f, 1.0f);
    g_audio.step    = g_chip.step_in_section;
    g_audio.section = g_chip.section;

    int stride = CHIP_BUF_SAMPLES / AUDIO_SCOPE_N;
    float norm_v = (volume > 0.05f) ? (1.0f / volume) : 1.0f;
    for (int k = 0; k < AUDIO_SCOPE_N; k++)
    {
        float s = ((float)g_chip.pcm[k * stride] / 31000.0f) * norm_v;
        g_audio.scope[k] = mrui_lerpf(g_audio.scope[k], mrui_clampf(s, -1.0f, 1.0f), 0.65f);
    }

    if (kick_triggered)
        spawn_beat_ring(24.0f, 360.0f, 2.2f, MRUI_COL_CYAN);
    if (crash_triggered)
        spawn_beat_ring(30.0f, 540.0f, 4.0f, MRUI_COL_AMBER);
}

/* ---------- Auto-Save (every 5s, atomic rename + live timing) ---------- */

#define AUTOSAVE_INTERVAL_SEC 5.0f

static float  g_autosave_timer = 0.0f;
static float  g_autosave_flash = 0.0f;
static double g_last_save_us   = -1.0;

static bool autosave_config(MarshalHandleHeader *h, const MarshalUiState *ui, double *out_us)
{
    if (h == NULL || ui == NULL || ui->config_filename[0] == '\0')
        return false;

    char cfg_path[512];
    char tmp_path[520];
    snprintf(cfg_path, sizeof(cfg_path), "%s%s", GetApplicationDirectory(), ui->config_filename);
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", cfg_path);

    double t0 = GetTime();
    bool ok = marshal_handle_write_to_file(h, tmp_path) ? true : false;
    if (ok && rename(tmp_path, cfg_path) != 0)
        ok = marshal_handle_write_to_file(h, cfg_path) ? true : false;
    double elapsed_us = (GetTime() - t0) * 1e6;

    if (ok && out_us != NULL)
        *out_us = elapsed_us;
    return ok;
}

/* ---------- Hot-Reloadable Entrypoints ---------- */

void app_init(AppState *state)
{
    mrui_init(&state->ui, "orbital_config.marshal");
    state->config = mrui_load_or_create(&state->ui, create_default_config);
    ensure_config_members(state->config);
    memset(&g, 0, sizeof(g));
    g.initialized = true;
    g.screen = SCREEN_VISUALIZER;
}

void app_frame(AppState *state)
{
    MarshalAccessReturnCode err;
    marshal_real32_root_get(state->config, "music_volume", 0.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        ensure_config_members(state->config);

    if (!g.initialized)
    {
        memset(&g, 0, sizeof(g));
        g.initialized = true;
        g.screen = SCREEN_VISUALIZER;
    }

    /* M: quick mute/unmute chiptune music */
    if (state->ui.active_text_member == -1 && IsKeyPressed(KEY_M))
    {
        boolean cur = marshal_boolean_root_get(state->config, "music_enabled", TRUE, &err);
        marshal_boolean_root_set(state->config, "music_enabled", !cur);
        mrui_set_status(&state->ui, !cur ? "Chiptune: ON" : "Chiptune: MUTED");
    }

    update_chiptune_audio(state->config);

    int sw = GetScreenWidth();
    int sh = GetScreenHeight();
    float dt = fminf(GetFrameTime(), 0.05f);

    /* Periodic auto-save every 5 seconds */
    g_autosave_timer += dt;
    if (g_autosave_flash > 0.0f)
        g_autosave_flash = fmaxf(0.0f, g_autosave_flash - dt);
    if (g_autosave_timer >= AUTOSAVE_INTERVAL_SEC)
    {
        g_autosave_timer = 0.0f;
        if (autosave_config(state->config, &state->ui, &g_last_save_us))
            g_autosave_flash = 0.8f;
    }

    if (g.screen == SCREEN_GAME && state->ui.active_text_member == -1)
    {
        if (IsKeyPressed(KEY_P) && !g.game_over && !g.levelup_open)
            g.paused = !g.paused;
        if (IsKeyPressed(KEY_R) && (g.game_over || g.paused))
            start_new_run(state, IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT));
    }

    if (g.screen == SCREEN_GAME)
    {
        bool sim_paused = g.paused || g.game_over || g.levelup_open || state->ui.ui_visible || state->ui.ctx_group_index >= 0;
        if (!sim_paused)
            update_game(state, dt, sw, sh);
    }

    HitCtx hit_ctx = { &state->config, state->sim_time, sw, sh };

    BeginDrawing();
    ClearBackground(MRUI_COL_VOID);

    if (g.screen == SCREEN_VISUALIZER)
        draw_visualizer_screen(state, sw, sh);
    else
        draw_game_screen(state, sw, sh);

    mrui_update_and_draw(
        &state->config, &state->ui, create_default_config,
        app_hit_test, &hit_ctx,
        APP_GROUPS, (int)(sizeof(APP_GROUPS) / sizeof(APP_GROUPS[0])),
        sw, sh
    );

    const char *right_hud = (g_last_save_us >= 0.0)
        ? ((g_last_save_us >= 1000.0)
            ? TextFormat("SAVED %.2fms | M: Music | HOT #%d (F6)", g_last_save_us * 0.001, state->reload_count)
            : TextFormat("SAVED %.0fus | M: Music | HOT #%d (F6)", g_last_save_us, state->reload_count))
        : TextFormat("M: Music | HOT #%d (F6)", state->reload_count);
    Color hud_col = (g_autosave_flash > 0.0f) ? MRUI_COL_OK : MRUI_COL_TEXT_DIM;
    int rh_w = MeasureText(right_hud, 12);
    DrawText(right_hud, sw - rh_w - 16, sh - 22, 12, hud_col);

    EndDrawing();
}

void app_shutdown(AppState *state)
{
    if (g_chip.ready)
    {
        UnloadAudioStream(g_chip.stream);
        g_chip.ready = false;
    }
    if (IsAudioDeviceReady())
        CloseAudioDevice();

    if (state->config != NULL)
    {
        autosave_config(state->config, &state->ui, NULL);
        marshal_handle_free(state->config);
        state->config = NULL;
    }
}
