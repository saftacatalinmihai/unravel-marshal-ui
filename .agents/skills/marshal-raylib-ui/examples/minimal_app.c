/*
 * minimal_app.c - Minimal hot-reloadable Marshal + marshal_raylib_ui.h starter
 *
 * Build into build/libmarshal_app.so with:
 *   gcc -g -O0 -w -I. -fPIC -shared minimal_app.c -o build/libmarshal_app.so -lm
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"

/* ---------- 1. Schema & Migration ---------- */

static void ensure_config_members(MarshalHandleHeader *h)
{
    MarshalAccessReturnCode err;

    marshal_int32_root_get(h, "count", 8, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        int32 r[2] = { 1, 48 };
        marshal_int32_root_set_create_detailed(h, "count", 8, 8, r, "Node count", MARSHAL_UNIT_NONE);
    }

    marshal_real32_root_get(h, "radius", 160.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 40.0f, 340.0f };
        marshal_real32_root_set_create_detailed(h, "radius", 160.0f, 160.0f, r, "Ring radius", MARSHAL_UNIT_NONE);
    }

    marshal_real32_root_get(h, "speed", 1.0f, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { -4.0f, 4.0f };
        marshal_real32_root_set_create_detailed(h, "speed", 1.0f, 1.0f, r, "Orbit speed", MARSHAL_UNIT_NONE);
    }

    float rgb[3] = { 0.28f, 0.81f, 1.0f };
    marshal_real32_vector_root_get(h, "color_rgb", rgb, 3, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
    {
        float r[2] = { 0.0f, 1.0f };
        marshal_real32_vector_root_set_create_detailed(h, "color_rgb", 3, rgb, rgb, r, "Node color", MARSHAL_UNIT_NONE);
    }

    marshal_boolean_root_get(h, "show_links", TRUE, &err);
    if (err == MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER)
        marshal_boolean_root_set_create_detailed(h, "show_links", TRUE, TRUE, "Connect nodes");
}

static MarshalHandleHeader *create_default_config(void)
{
    MarshalHandleHeader *h = marshal_handle_create(4096, FALSE);
    ensure_config_members(h);
    return h;
}

/* ---------- 2. Contextual Groups & Hit-Test ---------- */

static const char *const GRP_RING[]  = { "radius", "speed", "show_links" };
static const char *const GRP_NODES[] = { "count", "color_rgb" };

static const MarshalUiContextGroup APP_GROUPS[] = {
    { "NODES", GRP_NODES, 2 },
    { "RING",  GRP_RING,  3 },
};

typedef struct {
    MarshalHandleHeader *h;
    int sw, sh;
} HitCtx;

static int app_hit_test(Vector2 mouse, void *user)
{
    HitCtx *ctx = (HitCtx *)user;
    MarshalAccessReturnCode err;
    float radius = marshal_real32_root_get(ctx->h, "radius", 160.0f, &err);
    Vector2 c = { ctx->sw * 0.5f, ctx->sh * 0.5f };
    float d = hypotf(mouse.x - c.x, mouse.y - c.y);

    if (fabsf(d - radius) < 22.0f) return 0; /* NODES */
    if (d < radius + 40.0f)        return 1; /* RING */
    return -1;
}

/* ---------- 3. Atomic Auto-Save ---------- */

static float  g_save_timer = 0.0f;
static bool   g_drag_ring  = false;

static bool autosave_config(MarshalHandleHeader *h, const MarshalUiState *ui)
{
    char cfg_path[512], tmp_path[520];
    snprintf(cfg_path, sizeof(cfg_path), "%s%s", GetApplicationDirectory(), ui->config_filename);
    snprintf(tmp_path, sizeof(tmp_path), "%s.tmp", cfg_path);
    bool ok = marshal_handle_write_to_file(h, tmp_path) ? true : false;
    if (ok && rename(tmp_path, cfg_path) != 0)
        ok = marshal_handle_write_to_file(h, cfg_path) ? true : false;
    return ok;
}

/* ---------- 4. Hot-Reload Entrypoints ---------- */

void app_init(AppState *state)
{
    mrui_init(&state->ui, "minimal_config.marshal");
    state->config = mrui_load_or_create(&state->ui, create_default_config);
    ensure_config_members(state->config);
}

void app_frame(AppState *state)
{
    MarshalHandleHeader *h = state->config;
    MarshalAccessReturnCode err;
    int sw = GetScreenWidth();
    int sh = GetScreenHeight();
    float dt = fminf(GetFrameTime(), 0.05f);

    /* Periodic auto-save every 5s */
    g_save_timer += dt;
    if (g_save_timer >= 5.0f)
    {
        g_save_timer = 0.0f;
        autosave_config(h, &state->ui);
    }

    int32   count      = marshal_int32_root_get(h, "count", 8, &err);
    float   radius     = marshal_real32_root_get(h, "radius", 160.0f, &err);
    float   speed      = marshal_real32_root_get(h, "speed", 1.0f, &err);
    boolean show_links = marshal_boolean_root_get(h, "show_links", TRUE, &err);
    float   rgb[3]     = { 0.28f, 0.81f, 1.0f };
    marshal_real32_vector_root_get(h, "color_rgb", rgb, 3, &err);

    state->sim_time += dt * speed;

    Vector2 center = { sw * 0.5f, sh * 0.5f };
    Vector2 mouse  = GetMousePosition();
    float   mdist  = hypotf(mouse.x - center.x, mouse.y - center.y);

    /* Direct manipulation (Bret Victor style): drag ring radius, scroll wheel for count */
    bool ui_busy = (state->ui.active_widget != -1) || (state->ui.active_text_member != -1)
                || state->ui.pie_open || state->ui.ui_visible
                || (state->ui.ctx_group_index >= 0) || mrui_is_ctrl_down();

    if (!ui_busy)
    {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && fabsf(mdist - radius) < 18.0f)
            g_drag_ring = true;
        if (g_drag_ring && IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        {
            radius = mrui_clampf(mdist, 40.0f, 340.0f);
            marshal_real32_root_set(h, "radius", radius);
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT))
            g_drag_ring = false;

        float wheel = GetMouseWheelMove();
        if (fabsf(wheel) > 0.01f && fabsf(mdist - radius) < 28.0f)
        {
            count = (int32)mrui_clampf((float)count + (wheel > 0 ? 1.0f : -1.0f), 1.0f, 48.0f);
            marshal_int32_root_set(h, "count", count);
        }
    }
    else
    {
        g_drag_ring = false;
    }

    Color col = {
        (unsigned char)(mrui_clampf(rgb[0], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[1], 0.0f, 1.0f) * 255.0f),
        (unsigned char)(mrui_clampf(rgb[2], 0.0f, 1.0f) * 255.0f),
        255
    };

    BeginDrawing();
    ClearBackground(MRUI_COL_VOID);

    DrawCircleLines((int)center.x, (int)center.y, radius, g_drag_ring ? MRUI_COL_AMBER : MRUI_COL_RING_DIM);

    int n = (count < 1) ? 1 : (count > 48 ? 48 : count);
    Vector2 pts[48];
    for (int i = 0; i < n; i++)
    {
        float ang = state->sim_time + ((float)i / (float)n) * 2.0f * PI;
        pts[i] = (Vector2){ center.x + cosf(ang) * radius, center.y + sinf(ang) * radius };
    }
    if (show_links && n >= 2)
    {
        Color lc = col; lc.a = 90;
        for (int i = 0; i < n; i++)
            DrawLineEx(pts[i], pts[(i + 1) % n], 1.4f, lc);
    }
    for (int i = 0; i < n; i++)
        DrawCircleV(pts[i], 10.0f, col);

    HitCtx hit_ctx = { h, sw, sh };
    mrui_update_and_draw(
        &state->config, &state->ui, create_default_config,
        app_hit_test, &hit_ctx,
        APP_GROUPS, (int)(sizeof(APP_GROUPS) / sizeof(APP_GROUPS[0])),
        sw, sh
    );

    EndDrawing();
}

void app_shutdown(AppState *state)
{
    if (state->config != NULL)
    {
        autosave_config(state->config, &state->ui);
        marshal_handle_free(state->config);
        state->config = NULL;
    }
}
