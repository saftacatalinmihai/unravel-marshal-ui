# Marshal + `marshal_raylib_ui.h` API Reference & Gotchas

## 1. Header Include Rules

`marshal.h` has **no include guard**, defines `typedef void FILE;` if `EOF` is not defined, and uses `size_t` without including `<stddef.h>`.

Always include headers in this order (handled automatically if you include `marshal_raylib_ui.h` or `marshal_hot_api.h`):

```c
#include <stdio.h>
#include <stddef.h>
#include <stdbool.h>
#include "raylib.h"
#ifndef MARSHAL_TYPE_ROOT_STRUCT
#include "marshal.h"
#endif
```

In **exactly one** `.c` file (typically the reloadable app `.c` file), define:
```c
#define MARSHAL_RAYLIB_UI_IMPLEMENTATION
#include "marshal_hot_api.h"   /* includes marshal_raylib_ui.h */
```

---

## 2. `marshal_raylib_ui.h` Public API

### Structs

```c
typedef struct {
    const char        *label;        /* Contextual pod title, e.g. "NODE" */
    const char *const *members;      /* Array of Marshal root struct member names */
    int                member_count;
} MarshalUiContextGroup;
```

`MarshalUiState` holds widget springs, radial drag state, command pie state, contextual pod state, view toggles (`ui_visible`, `show_schema_hud`), and inline `char config_filename[128]` / `char status_msg[192]` buffers.

### Lifecycle & Per-Frame Functions

- `void mrui_init(MarshalUiState *ui, const char *config_filename);`
  Initializes UI state hidden by default (`ui_visible = false`). Copies `config_filename` inline.
- `MarshalHandleHeader *mrui_load_or_create(MarshalUiState *ui, MarshalHandleHeader *(*create_default_fn)(void));`
  Loads `<GetApplicationDirectory()><config_filename>` with `8192` bytes growth headroom and `MARSHAL_VL_VERIFY`; falls back to `create_default_fn()` if missing or invalid.
- `void mrui_set_status(MarshalUiState *ui, const char *msg);`
  Displays a 3-second status toast at the top center of the viewport.
- `bool mrui_is_ctrl_down(void);`
  Returns `true` if `KEY_LEFT_CONTROL` or `KEY_RIGHT_CONTROL` is held.
- `void mrui_update_and_draw(MarshalHandleHeader **config_ptr, MarshalUiState *ui, MarshalHandleHeader *(*reset_fn)(void), int (*hit_test_fn)(Vector2 mouse, void *user), void *hit_user, const MarshalUiContextGroup *groups, int group_count, int screen_w, int screen_h);`
  All-in-one per-frame pass: handles `Tab` (constellation toggle), `Esc` (dismiss pod), `Ctrl + Right-Click` (contextual pod + hover reticle), plain `Right-Click` (command pie), schema HUD, and footer.

### Composable Lower-Level Drawing Helpers

- `mrui_draw_constellation(h, ui, sw, sh)`
- `mrui_draw_contextual_pod(h, ui, hit_test_fn, hit_user, groups, group_count, sw, sh)`
- `mrui_draw_ctrl_reticle(pos, target_label)`
- `mrui_draw_schema_hud(h, sw, sh)`
- `mrui_draw_command_pie(config_ptr, ui, reset_fn)`
- `mrui_draw_hud_footer(h, ui, sw, sh)`
- `mrui_draw_glow_ring(c, r, thickness, col, glow)`
- `mrui_draw_centered_text(txt, cx, cy, font_size, col)`

---

## 3. Marshal Schema Creation Patterns

### Creating Root Members

```c
MarshalHandleHeader *h = marshal_handle_create(4096, FALSE);

/* Integer with range -> radial dial + MIN/MAX satellites */
int32 count_range[2] = { 1, 64 };
marshal_int32_root_set_create_detailed(h, "count", 8, 8, count_range, "Orbiting nodes", MARSHAL_UNIT_NONE);

/* Float with range -> radial dial + MIN/MAX satellites */
float speed_range[2] = { -4.0f, 4.0f };
marshal_real32_root_set_create_detailed(h, "speed", 1.2f, 1.2f, speed_range, "Angular speed", MARSHAL_UNIT_NONE);

/* Boolean -> animated orb */
marshal_boolean_root_set_create_detailed(h, "show_trails", TRUE, TRUE, "Draw chord trails");

/* float[3] RGB -> HSV radial color wheel */
float rgb[3] = { 0.28f, 0.81f, 1.0f };
float rgb_range[2] = { 0.0f, 1.0f };
marshal_real32_vector_root_set_create_detailed(h, "color_rgb", 3, rgb, rgb, rgb_range, "Primary RGB", MARSHAL_UNIT_NONE);

/* Text -> inline vector text editor (ALWAYS pass NULL for default_text_string!) */
marshal_text_root_set_create_detailed(h, "title", "ORBITAL", NULL, "Display title");

/* Unordered Enum -> radial pie selector (ALWAYS pass explicit values array!) */
char *shape_names[4] = { "Circle", "Polygon", "Star", "Ring" };
int32 shape_vals[4]  = { 0, 1, 2, 3 };
uint shape_enum = marshal_enum_allocate(h, "ShapeMode", 4, shape_names, shape_vals, MARSHAL_TYPE_INT32, "Node shape");
marshal_enum_root_set_create_detailed(h, "shape_mode", shape_enum, 1, 1, "Active shape");
```

### Reading & Writing Values Per Frame

```c
MarshalAccessReturnCode err;
int32   count = marshal_int32_root_get(h, "count", 8, &err);
float   speed = marshal_real32_root_get(h, "speed", 1.2f, &err);
boolean show  = marshal_boolean_root_get(h, "show_trails", TRUE, &err);
float   rgb[3] = { 0.28f, 0.81f, 1.0f };
marshal_real32_vector_root_get(h, "color_rgb", rgb, 3, &err);

/* Write back from direct manipulation */
marshal_real32_root_set(h, "speed", new_speed);
```

---

## 4. Critical Marshal & Hot-Reload Gotchas

1. **Ordered enums (`values == NULL`) hang/corrupt `marshal_print`:**
   Always pass an explicit `int32 values[]` array to `marshal_enum_allocate(...)`.
2. **`marshal_text_root_set_create_detailed` default string over-read:**
   Always pass `NULL` for `default_text_string` to avoid reading past short string literals.
3. **`marshal_struct_member_lookup_by_name(..., NULL, ...)` aliasing bug:**
   Passing `NULL` for multiple out-params aliases internal `&u32` storage and corrupts unpacked ranges. Enumerate members via `marshal_struct_get` + `marshal_struct_members` instead.
4. **`marshal_struct_member_redefines` mutates the passed struct:**
   Always pass a local copy `MarshalStructMember updated = *m;` and re-fetch `members[]` afterward.
5. **Never store `.so` pointers in host-owned `AppState`:**
   When `dlclose()` unloads the old `.so`, any `const char *` pointing to a `.so` string literal or any function pointer callback (like raylib's `SetAudioStreamCallback`) becomes a dangling pointer and segfaults.
   - Store strings inline (`char buf[128]`).
   - For audio, use `IsAudioStreamProcessed()` + `UpdateAudioStream()` polling inside `app_frame()`.
6. **File paths must be anchored to `GetApplicationDirectory()`:**
   Relative paths break depending on whether the binary is launched from repo root (`./build/marshal_raylib_ui`) or `build/` (`make run-ui`).
7. **Persistence verification & growth headroom:**
   Always load with `marshal_handle_read_file(path, 8192, MARSHAL_VL_VERIFY)`. Do not fall back to `MARSHAL_VL_NONE` on corrupt files — reset to defaults instead.
8. **Linking requirements (host binary):**
   Link both `marshal_generated_convert.c` and `marshal_generated_convert2.c`, exclude `marshal_test.c` (requires missing `imagine.h`), and link the host with `-rdynamic -lraylib -ldl -lm`.
