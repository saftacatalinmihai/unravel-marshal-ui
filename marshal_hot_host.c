#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dlfcn.h>

#include "marshal_hot_api.h"

#define APP_SO_NAME "libmarshal_app.so"

typedef struct {
    void         *dl;
    char          live_path[512];
    time_t        mtime;
    AppInitFn     init;
    AppFrameFn    frame;
    AppShutdownFn shutdown;
} HotModule;

static bool copy_file_bytes(const char *src, const char *dst)
{
    FILE *in = fopen(src, "rb");
    if (!in) return false;
    FILE *out = fopen(dst, "wb");
    if (!out) { fclose(in); return false; }

    unsigned char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
    {
        if (fwrite(buf, 1, n, out) != n)
        {
            fclose(in);
            fclose(out);
            return false;
        }
    }
    fclose(in);
    fclose(out);
    return true;
}

static time_t get_file_mtime(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return st.st_mtime;
}

static void hot_unload(HotModule *mod)
{
    if (mod->dl)
    {
        dlclose(mod->dl);
        mod->dl = NULL;
    }
    if (mod->live_path[0] != '\0')
    {
        unlink(mod->live_path);
        mod->live_path[0] = '\0';
    }
    mod->init = NULL;
    mod->frame = NULL;
    mod->shutdown = NULL;
}

static bool hot_load(HotModule *mod, const char *so_path, int gen)
{
    char tmp_path[512];
    snprintf(tmp_path, sizeof(tmp_path), "%s.libmarshal_app_live_%d_%d.so",
             GetApplicationDirectory(), (int)getpid(), gen);

    if (!copy_file_bytes(so_path, tmp_path))
    {
        fprintf(stderr, "[hot] failed to copy %s -> %s\n", so_path, tmp_path);
        return false;
    }

    void *dl = dlopen(tmp_path, RTLD_NOW | RTLD_LOCAL);
    if (!dl)
    {
        fprintf(stderr, "[hot] dlopen failed: %s\n", dlerror());
        unlink(tmp_path);
        return false;
    }

    AppInitFn     init_fn     = (AppInitFn)dlsym(dl, "app_init");
    AppFrameFn    frame_fn    = (AppFrameFn)dlsym(dl, "app_frame");
    AppShutdownFn shutdown_fn = (AppShutdownFn)dlsym(dl, "app_shutdown");

    if (!init_fn || !frame_fn || !shutdown_fn)
    {
        fprintf(stderr, "[hot] missing app_init/app_frame/app_shutdown symbols\n");
        dlclose(dl);
        unlink(tmp_path);
        return false;
    }

    hot_unload(mod);
    mod->dl = dl;
    snprintf(mod->live_path, sizeof(mod->live_path), "%s", tmp_path);
    mod->mtime    = get_file_mtime(so_path);
    mod->init     = init_fn;
    mod->frame    = frame_fn;
    mod->shutdown = shutdown_fn;
    return true;
}

int main(void)
{
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 780, "Marshal // Seduce-Style Contextual Config [Hot Reload]");
    SetExitKey(KEY_NULL);
    SetTargetFPS(60);

    char so_path[512];
    snprintf(so_path, sizeof(so_path), "%s%s", GetApplicationDirectory(), APP_SO_NAME);

    HotModule mod = { 0 };
    AppState state = { 0 };

    if (!hot_load(&mod, so_path, 0))
    {
        fprintf(stderr, "[hot] initial load of %s failed\n", so_path);
        CloseWindow();
        return 1;
    }

    mod.init(&state);

    double last_poll = GetTime();

    while (!WindowShouldClose())
    {
        /* F6: trigger an in-place rebuild of libmarshal_app.so from the repo root */
        if (IsKeyPressed(KEY_F6) && state.ui.active_text_member == -1)
        {
            char cmd[640];
            snprintf(cmd, sizeof(cmd), "make -C \"%s..\" hot", GetApplicationDirectory());
            int rc = system(cmd);
            if (rc != 0)
            {
                snprintf(state.ui.status_msg, sizeof(state.ui.status_msg), "Hot rebuild failed (see terminal)");
                state.ui.status_timer = 3.0f;
            }
            last_poll = 0.0; /* force immediate reload check */
        }

        /* Poll libmarshal_app.so mtime every 0.2s */
        double now = GetTime();
        if (now - last_poll >= 0.20)
        {
            last_poll = now;
            time_t cur_mtime = get_file_mtime(so_path);
            if (cur_mtime != 0 && cur_mtime != mod.mtime)
            {
                int next_gen = state.reload_count + 1;
                if (hot_load(&mod, so_path, next_gen))
                {
                    state.reload_count = next_gen;
                    snprintf(state.ui.status_msg, sizeof(state.ui.status_msg), "Hot reloaded #%d", state.reload_count);
                    state.ui.status_timer = 2.5f;
                    printf("[hot] reloaded #%d\n", state.reload_count);
                }
            }
        }

        if (mod.frame)
            mod.frame(&state);
    }

    if (mod.shutdown)
        mod.shutdown(&state);

    hot_unload(&mod);
    CloseWindow();
    return 0;
}
