---
name: marshal-raylib-ui
description: >-
  Build interactive, hot-reloadable C applications, visualizers, tools, and games
  with Eskil Steenberg's Marshal schema backend and the single-header Seduce-style
  raylib UI library (marshal_raylib_ui.h). Use when creating or extending a live
  Marshal-driven config UI, adding contextual Ctrl+Right-Click radial controls,
  implementing Bret Victor-style direct manipulation on canvas elements, wiring
  Marshal schema types/ranges/enums/persistence, or building hot-reloadable raylib
  modules.
---

# Marshal + Raylib Radial UI Skill

Build live, directly manipulable C applications backed by **Marshal** (self-describing binary schema + runtime reflection) and **`marshal_raylib_ui.h`** (an stb-style single-header Seduce-inspired radial UI for raylib).

## Core Design Principles

1. **Marshal is the single source of truth.** Never duplicate config fields in a parallel C struct unless transiently unpacked for the current frame. Read values from `MarshalHandleHeader *` every frame and write back directly when the user manipulates an element.
2. **UI is hidden by default, contextual on demand.** Keep the viewport clean:
   - `Ctrl + Right-Click` on a visual element opens a radial contextual pod (`MarshalUiContextGroup`) exposing only that element's Marshal parameters.
   - `Right-Click` anywhere opens the command pie (`SAVE`, `LOAD`, `RESET`, `SCHEMA`, `TOGGLE UI`).
   - `Tab` toggles the full constellation view of all root struct members.
3. **Seduce-style radial controls.** Every numeric member automatically gets an expanding radial dial (drag radially outward for finer precision) with editable **`MIN`/`MAX` satellite dials** that mutate Marshal's schema live. Enums become radial pies; `float[3]` RGB vectors become HSV color wheels; booleans become animated orbs.
4. **Bret Victor-style direct manipulation.** Whenever possible, let the user drag visual geometry directly on the canvas (radii, positions, angles, tangent velocity vectors, scroll-wheel counts) and write those edits straight into Marshal — no panel required.
5. **Hot-reload safe.** Keep host-owned `AppState` free of `.so` pointers (no `const char *` pointing into `.so` `.rodata`, no function-pointer audio callbacks).

---

## Step-by-Step Workflow

### 1. Define the Marshal Schema & Migration Helper

Create a `create_default_config(void)` function that allocates a `MarshalHandleHeader *` with `marshal_handle_create(4096, FALSE)` and populates the root struct using `marshal_*_root_set_create_detailed(...)`.

Always pair it with an idempotent `ensure_config_members(MarshalHandleHeader *h)` function that checks for newly added members (`MARSHAL_ARC_ERROR_NO_SUCH_STRUCT_MEMBER`) and appends them with defaults. This guarantees older saved `.marshal` files upgrade cleanly on load and across hot reloads.

**Type-to-Widget Mapping** (automatic via Marshal reflection in `marshal_raylib_ui.h`):

| Marshal Member Type | Rendered Widget |
| :--- | :--- |
| `int32` / `real32` (with range) | Expanding radial dial + editable `MIN`/`MAX` satellite dials |
| `boolean` | Animated toggle orb |
| `float[3]` (`vector = 3`) | HSV radial color wheel + brightness ring |
| `enum` (unordered, explicit values) | Radial pie selector |
| `text` | Inline vector text editor |

See [references/api-and-gotchas.md](./references/api-and-gotchas.md) for exact signatures and critical Marshal traps (enum allocation, text defaults, range updates, header include order).

### 2. Define Contextual Groups & Hit-Testing

Group related Marshal member names into `MarshalUiContextGroup` entries so `Ctrl + Right-Click` inspects only the clicked element:

```c
static const char *const GRP_NODE[] = { "shape_mode", "count", "sides", "element_size", "color_rgb" };
static const char *const GRP_ORBIT[] = { "orbit_radius", "speed", "pulse_amp", "show_trails" };

static const MarshalUiContextGroup APP_GROUPS[] = {
    { "NODE",  GRP_NODE,  5 },
    { "ORBIT", GRP_ORBIT, 4 },
};
```

Write an `app_hit_test(Vector2 mouse, void *user)` callback returning an index into `APP_GROUPS` (or `-1` for background/global). Order hit tests from smallest/innermost element to largest/background so overlapping elements resolve intuitively.

### 3. Wire Direct Manipulation (Canvas -> Marshal)

Before letting the UI consume input, guard canvas drags with:
```c
bool ui_busy = (state->ui.active_widget != -1)
            || (state->ui.active_text_member != -1)
            || state->ui.pie_open
            || state->ui.ui_visible
            || (state->ui.ctx_group_index >= 0)
            || mrui_is_ctrl_down();
```
When `!ui_busy`, handle direct drags/scrolls on your visual elements, clamp to sensible bounds, and write directly via `marshal_int32_root_set`, `marshal_real32_root_set`, etc. Render subtle hover affordances (glowing ring, dashed radius line, live numeric readout badge) so interactive handles are discoverable without clutter.

### 4. Integrate Persistence & Optional Auto-Save

- Initialize with `mrui_init(&state->ui, "my_config.marshal");`
- Load on startup with `state->config = mrui_load_or_create(&state->ui, create_default_config);`
- Always resolve file paths via `GetApplicationDirectory()` (never bare relative paths).
- For auto-save (e.g. every 5 seconds + on `app_shutdown`), write atomically to `<path>.tmp` via `marshal_handle_write_to_file()` then `rename()` over `<path>`. A ~1–2 KB Marshal config saves in ~20–80 µs.

### 5. Implement the Hot-Reload Entrypoints

In the reloadable `.c` module (`#define MARSHAL_RAYLIB_UI_IMPLEMENTATION` + `#include "marshal_hot_api.h"`), export:
- `void app_init(AppState *state)` — init UI, load/create Marshal config, run `ensure_config_members`.
- `void app_frame(AppState *state)` — update simulation, draw scene, call `mrui_update_and_draw(...)`.
- `void app_shutdown(AppState *state)` — save config, close audio/resources, `marshal_handle_free(state->config)`.

Use [examples/minimal_app.c](./examples/minimal_app.c) as a starting template.

---

## Build & Validation

1. **Syntax & warning check** (must compile with zero warnings):
   ```bash
   gcc -Wall -Wextra -I. -fsyntax-only marshal_raylib_demo.c
   ```
2. **Hot-reload rebuild** (when `AppState` and `MarshalUiState` layouts did NOT change):
   ```bash
   make hot
   ```
   A running `build/marshal_raylib_ui` host detects the new `build/libmarshal_app.so` mtime within 0.2s and reloads live (or press `F6` inside the window).
3. **Full rebuild** (required if `marshal_hot_api.h` or `MarshalUiState` struct layout changed):
   ```bash
   make -j ui
   ```
   Restart `build/marshal_raylib_ui` once after a struct layout change.
4. **Verify**:
   - Confirm every declared Marshal member actually affects rendering/behavior on every frame.
   - Test `Ctrl + Right-Click` on each visual element, drag a radial dial + its `MIN`/`MAX` satellites, save via command pie (or auto-save), restart, and verify values + custom ranges persist.

---

## Additional References

- [API Reference & Marshal/Hot-Reload Gotchas](./references/api-and-gotchas.md)
- [Minimal Starter Template](./examples/minimal_app.c)
