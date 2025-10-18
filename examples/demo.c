#include "ncurses_easy.h"

static void on_done(ne_app *app, void *userdata) {
    (void)userdata;
    ne_app_quit(app);
}

static void on_toggle(ne_app *app, bool checked, void *userdata) {
    (void)app;
    (void)userdata;
    ne_log("Checkbox toggled: %s\n", checked ? "on" : "off");
}

static void on_menu(ne_app *app, int index, void *item_userdata, void *userdata) {
    (void)app;
    (void)userdata;
    const char *name = item_userdata ? (const char *)item_userdata : "(null)";
    ne_log("Menu selected %d -> %s\n", index, name);
}

int main(void) {
    ne_app *app = ne_app_create();

    ne_window *main_window = ne_window_create(app, "ncurses-easy demo", 50, 18, NE_CENTERED, NE_CENTERED);
    ne_window_add_label(main_window, "ncurses without the ceremonies.");
    ne_window_add_spacer(main_window, 1);
    ne_window_add_checkbox(main_window, "Enable logs", true, on_toggle, NULL);
    ne_window_add_button(main_window, "Done", on_done, NULL);

    const ne_menu_item items[] = {
        {"First option", "alpha"},
        {"Second option", "beta"},
        {"Third option", "gamma"},
    };
    ne_window_add_menu(main_window, items, sizeof(items) / sizeof(items[0]), 0, on_menu, NULL);

    ne_app_run(app);
    ne_app_destroy(app);
    return 0;
}
