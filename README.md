# ncurses-easy

`ncurses-easy` is a lightweight C library that wraps ncurses behind a tiny, high-level API for building rich terminal user interfaces. Focus on your widgets and behaviours, not on boilerplate init/teardown, window sizing, or input plumbing.

## Highlights
- **Zero-hassle lifecycle** – `ne_app_run()` performs all ncurses setup and cleanup.
- **Composable widgets** – stack labels, buttons, checkboxes, menus, and spacers in any window.
- **Callback-driven** – use plain C callbacks with your own userdata to react to user actions.
- **Opinionated layout** – automatic vertical layout with padding and spacing that you can tweak.
- **Ready to extend** – widget system is modular to support radio buttons, dialogs, and more.

## Quickstart
Build the static library and a demo:

```sh
make            # builds libncurses_easy.a
make demo       # builds examples/demo
./examples/demo  # run the interactive sample
```

Usage from C:

```c
#include "ncurses_easy.h"

static void on_button(ne_app *app, void *userdata) {
    (void)userdata;
    ne_app_quit(app);
}

static void on_toggle(ne_app *app, bool checked, void *userdata) {
    (void)userdata;
    if (checked) {
        ne_log("Checkbox turned on!\n");
    }
}

static void on_menu(ne_app *app, int index, void *item_userdata, void *userdata) {
    (void)app; (void)userdata;
    ne_log("Selected menu item %d (%s)\n", index, (const char *)item_userdata);
}

int main(void) {
    ne_app *app = ne_app_create();

    ne_window *main = ne_window_create(app, "Hello", 40, 14, NE_CENTERED, NE_CENTERED);
    ne_window_add_label(main, "ncurses without the ceremony.");
    ne_window_add_spacer(main, 1);
    ne_window_add_checkbox(main, "Enable sparkle", false, on_toggle, NULL);
    ne_window_add_button(main, "Done", on_button, NULL);

    const ne_menu_item items[] = {
        {"First option", "alpha"},
        {"Second option", "beta"},
        {"Third option", "gamma"},
    };
    ne_window_add_menu(main, items, 3, 0, on_menu, NULL);

    ne_app_run(app);
    ne_app_destroy(app);
    return 0;
}
```

During runtime press `Tab`/`Shift+Tab` to move focus between widgets; widgets handle their own arrow keys.

## Roadmap
This first cut focuses on core scaffolding: lifecycle, windows, a few widgets, and a clear extension story. Upcoming milestones include radio groups, text inputs, modal dialogs, and scrollable containers.

## Project Layout
- `include/` – public headers (`ncurses_easy.h`).
- `src/` – library implementation.
- `examples/` – ready-to-build demos.
- `docs/` – design notes and widget extension guides.

See `docs/ARCHITECTURE.md` for the widget model, event loop, and extension guidelines.

## License
MIT
