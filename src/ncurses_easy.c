#include "ncurses_easy.h"

#include <ncurses.h>

#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ARRAY_SIZE
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#endif

#ifndef UNUSED
#define UNUSED(x) (void)(x)
#endif

#define NE_MAX(a, b) ((a) > (b) ? (a) : (b))
#define NE_MIN(a, b) ((a) < (b) ? (a) : (b))

struct ne_window;

typedef struct ne_focus_entry {
    struct ne_window *window;
    struct ne_widget *widget;
} ne_focus_entry;

typedef struct ne_widget_vtable {
    void (*draw)(struct ne_widget *widget, struct ne_window *window, bool focused);
    void (*handle_input)(struct ne_widget *widget, ne_app *app, int ch);
    void (*destroy)(struct ne_widget *widget);
    bool (*is_focusable)(const struct ne_widget *widget);
} ne_widget_vtable;

struct ne_widget {
    const ne_widget_vtable *vtable;
    struct ne_window *owner;
    int y_offset;
    int height;
    struct ne_widget *next;
};

typedef struct ne_menu_entry {
    char *label;
    void *userdata;
} ne_menu_entry;

struct ne_window {
    ne_app *app;
    char *title;
    int requested_width;
    int requested_height;
    int requested_x;
    int requested_y;

    int actual_width;
    int actual_height;
    int actual_x;
    int actual_y;

    int padding_top;
    int padding_right;
    int padding_bottom;
    int padding_left;
    int row_spacing;

    int next_y;
    int content_height;
    int required_content_width;

    bool dirty;

    WINDOW *handle;

    struct ne_widget *widgets_head;
    struct ne_widget *widgets_tail;
};

struct ne_app {
    struct ne_window **windows;
    size_t window_count;
    size_t window_capacity;

    ne_focus_entry *focus_entries;
    size_t focus_count;
    size_t focused_index;

    bool running;
    bool should_quit;
    bool redraw_requested;
};

struct ne_label {
    struct ne_widget base;
    char *text;
};

struct ne_button {
    struct ne_widget base;
    char *label;
    ne_button_handler handler;
    void *userdata;
};

struct ne_checkbox {
    struct ne_widget base;
    char *label;
    bool checked;
    ne_checkbox_handler handler;
    void *userdata;
};

struct ne_menu {
    struct ne_widget base;
    ne_menu_entry *entries;
    size_t count;
    size_t selected;
    ne_menu_handler handler;
    void *userdata;
};

static void *ne_xcalloc(size_t count, size_t size);
static char *ne_dup_string(const char *src);
static void ne_window_append_widget(struct ne_window *window, struct ne_widget *widget, int height, int required_width);
static void ne_window_mark_dirty(struct ne_window *window);
static void ne_app_mark_redraw(ne_app *app);
static void ne_app_build_focus_list(ne_app *app);
static void ne_app_layout(ne_app *app);
static void ne_app_draw(ne_app *app, bool force);
static void ne_focus_set(ne_app *app, size_t index);
static void ne_focus_next(ne_app *app);
static void ne_focus_prev(ne_app *app);
static int ne_window_content_origin_y(const struct ne_window *window);
static int ne_window_content_origin_x(const struct ne_window *window);
static int ne_window_content_width(const struct ne_window *window);
static void ne_window_blank_line(struct ne_window *window, int row);
static void ne_limit_window_bounds(int *value, int max, int size);

static void ne_label_draw(struct ne_widget *widget, struct ne_window *window, bool focused);
static void ne_label_destroy(struct ne_widget *widget);
static bool ne_label_focusable(const struct ne_widget *widget);

static void ne_button_draw(struct ne_widget *widget, struct ne_window *window, bool focused);
static void ne_button_handle_input(struct ne_widget *widget, ne_app *app, int ch);
static void ne_button_destroy(struct ne_widget *widget);
static bool ne_button_focusable(const struct ne_widget *widget);

static void ne_checkbox_draw(struct ne_widget *widget, struct ne_window *window, bool focused);
static void ne_checkbox_handle_input(struct ne_widget *widget, ne_app *app, int ch);
static void ne_checkbox_destroy(struct ne_widget *widget);
static bool ne_checkbox_focusable(const struct ne_widget *widget);

static void ne_menu_draw(struct ne_widget *widget, struct ne_window *window, bool focused);
static void ne_menu_handle_input(struct ne_widget *widget, ne_app *app, int ch);
static void ne_menu_destroy(struct ne_widget *widget);
static bool ne_menu_focusable(const struct ne_widget *widget);

static const ne_widget_vtable NE_LABEL_VTABLE = {
    .draw = ne_label_draw,
    .handle_input = NULL,
    .destroy = ne_label_destroy,
    .is_focusable = ne_label_focusable,
};

static const ne_widget_vtable NE_BUTTON_VTABLE = {
    .draw = ne_button_draw,
    .handle_input = ne_button_handle_input,
    .destroy = ne_button_destroy,
    .is_focusable = ne_button_focusable,
};

static const ne_widget_vtable NE_CHECKBOX_VTABLE = {
    .draw = ne_checkbox_draw,
    .handle_input = ne_checkbox_handle_input,
    .destroy = ne_checkbox_destroy,
    .is_focusable = ne_checkbox_focusable,
};

static const ne_widget_vtable NE_MENU_VTABLE = {
    .draw = ne_menu_draw,
    .handle_input = ne_menu_handle_input,
    .destroy = ne_menu_destroy,
    .is_focusable = ne_menu_focusable,
};

static void *ne_xcalloc(size_t count, size_t size) {
    void *ptr = calloc(count, size);
    if (!ptr) {
        fprintf(stderr, "ncurses-easy: out of memory (%zu bytes)\n", count * size);
        abort();
    }
    return ptr;
}

static char *ne_dup_string(const char *src) {
    if (!src) {
        src = "";
    }
    size_t len = strlen(src);
    char *copy = malloc(len + 1);
    if (!copy) {
        fprintf(stderr, "ncurses-easy: out of memory duplicating string\n");
        abort();
    }
    memcpy(copy, src, len + 1);
    return copy;
}

static void ne_window_mark_dirty(struct ne_window *window) {
    if (!window) {
        return;
    }
    window->dirty = true;
    if (window->app) {
        ne_app_mark_redraw(window->app);
    }
}

static void ne_app_mark_redraw(ne_app *app) {
    if (!app) {
        return;
    }
    app->redraw_requested = true;
}

static void ne_window_append_widget(struct ne_window *window,
                                    struct ne_widget *widget,
                                    int height,
                                    int required_width) {
    if (!window || !widget || height <= 0) {
        return;
    }

    if (window->widgets_head) {
        window->next_y += window->row_spacing;
    }

    widget->owner = window;
    widget->y_offset = window->next_y;
    widget->height = height;
    widget->next = NULL;

    if (!window->widgets_head) {
        window->widgets_head = widget;
        window->widgets_tail = widget;
    } else if (window->widgets_tail) {
        window->widgets_tail->next = widget;
        window->widgets_tail = widget;
    }

    window->next_y += height;
    window->content_height = window->next_y;
    window->required_content_width = NE_MAX(window->required_content_width, required_width);
    ne_window_mark_dirty(window);
}

static int ne_window_content_origin_y(const struct ne_window *window) {
    return 1 + window->padding_top;
}

static int ne_window_content_origin_x(const struct ne_window *window) {
    return 1 + window->padding_left;
}

static int ne_window_content_width(const struct ne_window *window) {
    int width = window->actual_width - 2 - window->padding_left - window->padding_right;
    return width < 0 ? 0 : width;
}

static void ne_window_blank_line(struct ne_window *window, int row) {
    int origin_x = ne_window_content_origin_x(window);
    int width = ne_window_content_width(window);
    if (width <= 0) {
        return;
    }
    mvwhline(window->handle, row, origin_x, ' ', width);
}

static void ne_limit_window_bounds(int *value, int max, int size) {
    if (*value == NE_CENTERED) {
        *value = (max - size) / 2;
    }
    if (*value < 0) {
        *value = 0;
    }
    if (*value + size > max) {
        *value = NE_MAX(0, max - size);
    }
}

ne_app *ne_app_create(void) {
    return ne_xcalloc(1, sizeof(ne_app));
}

static void ne_window_free(struct ne_window *window) {
    if (!window) {
        return;
    }
    if (window->handle) {
        delwin(window->handle);
        window->handle = NULL;
    }
    free(window->title);
    struct ne_widget *widget = window->widgets_head;
    while (widget) {
        struct ne_widget *next = widget->next;
        if (widget->vtable && widget->vtable->destroy) {
            widget->vtable->destroy(widget);
        }
        free(widget);
        widget = next;
    }
    free(window);
}

void ne_app_destroy(ne_app *app) {
    if (!app) {
        return;
    }
    if (app->running) {
        ne_app_quit(app);
    }
    for (size_t i = 0; i < app->window_count; ++i) {
        ne_window_free(app->windows[i]);
    }
    free(app->windows);
    free(app->focus_entries);
    free(app);
}

bool ne_app_is_running(const ne_app *app) {
    return app && app->running;
}

void ne_app_quit(ne_app *app) {
    if (!app) {
        return;
    }
    app->should_quit = true;
}

static void ne_window_ensure_capacity(ne_app *app) {
    if (app->window_count < app->window_capacity) {
        return;
    }
    size_t new_capacity = app->window_capacity == 0 ? 4 : app->window_capacity * 2;
    struct ne_window **resized = realloc(app->windows, new_capacity * sizeof(struct ne_window *));
    if (!resized) {
        fprintf(stderr, "ncurses-easy: failed to grow window array\n");
        abort();
    }
    app->windows = resized;
    app->window_capacity = new_capacity;
}

static struct ne_window *ne_window_alloc(ne_app *app,
                                         const char *title,
                                         int width,
                                         int height,
                                         int startx,
                                         int starty) {
    struct ne_window *window = ne_xcalloc(1, sizeof(*window));
    window->app = app;
    window->title = ne_dup_string(title ? title : "");
    window->requested_width = width;
    window->requested_height = height;
    window->requested_x = startx;
    window->requested_y = starty;

    window->padding_top = 1;
    window->padding_bottom = 1;
    window->padding_left = 2;
    window->padding_right = 2;
    window->row_spacing = 1;
    window->dirty = true;

    return window;
}

ne_window *ne_window_create(ne_app *app,
                            const char *title,
                            int width,
                            int height,
                            int startx,
                            int starty) {
    if (!app) {
        return NULL;
    }
    ne_window_ensure_capacity(app);
    struct ne_window *window = ne_window_alloc(app, title, width, height, startx, starty);
    app->windows[app->window_count++] = window;
    ne_app_mark_redraw(app);
    return window;
}

void ne_window_set_padding(ne_window *window, int top, int right, int bottom, int left) {
    if (!window) {
        return;
    }
    window->padding_top = NE_MAX(0, top);
    window->padding_right = NE_MAX(0, right);
    window->padding_bottom = NE_MAX(0, bottom);
    window->padding_left = NE_MAX(0, left);
    ne_window_mark_dirty(window);
}

void ne_window_set_row_spacing(ne_window *window, int spacing) {
    if (!window) {
        return;
    }
    window->row_spacing = spacing < 0 ? 0 : spacing;
}

void ne_window_add_spacer(ne_window *window, int lines) {
    if (!window || lines <= 0) {
        return;
    }
    window->next_y += lines;
    window->content_height = window->next_y;
    ne_window_mark_dirty(window);
}

void ne_window_add_label(ne_window *window, const char *text) {
    if (!window) {
        return;
    }
    struct ne_label *label = ne_xcalloc(1, sizeof(*label));
    label->base.vtable = &NE_LABEL_VTABLE;
    label->text = ne_dup_string(text);
    size_t width = strlen(label->text);
    ne_window_append_widget(window, &label->base, 1, (int)width);
}

ne_button *ne_window_add_button(ne_window *window,
                                const char *label,
                                ne_button_handler handler,
                                void *userdata) {
    if (!window) {
        return NULL;
    }
    struct ne_button *button = ne_xcalloc(1, sizeof(*button));
    button->base.vtable = &NE_BUTTON_VTABLE;
    button->label = ne_dup_string(label);
    button->handler = handler;
    button->userdata = userdata;
    int required_width = (int)strlen(button->label) + 4; /* [ ] */
    ne_window_append_widget(window, &button->base, 1, required_width);
    return button;
}

ne_checkbox *ne_window_add_checkbox(ne_window *window,
                                    const char *label,
                                    bool checked,
                                    ne_checkbox_handler handler,
                                    void *userdata) {
    if (!window) {
        return NULL;
    }
    struct ne_checkbox *checkbox = ne_xcalloc(1, sizeof(*checkbox));
    checkbox->base.vtable = &NE_CHECKBOX_VTABLE;
    checkbox->label = ne_dup_string(label);
    checkbox->checked = checked;
    checkbox->handler = handler;
    checkbox->userdata = userdata;
    int required_width = (int)strlen(checkbox->label) + 6; /* [x] */
    ne_window_append_widget(window, &checkbox->base, 1, required_width);
    return checkbox;
}

ne_menu *ne_window_add_menu(ne_window *window,
                            const ne_menu_item *items,
                            size_t count,
                            size_t initial_index,
                            ne_menu_handler handler,
                            void *userdata) {
    if (!window || !items || count == 0) {
        return NULL;
    }
    struct ne_menu *menu = ne_xcalloc(1, sizeof(*menu));
    menu->base.vtable = &NE_MENU_VTABLE;
    menu->entries = ne_xcalloc(count, sizeof(ne_menu_entry));
    menu->count = count;
    menu->handler = handler;
    menu->userdata = userdata;
    size_t max_width = 0;
    for (size_t i = 0; i < count; ++i) {
        menu->entries[i].label = ne_dup_string(items[i].label);
        menu->entries[i].userdata = items[i].userdata;
        size_t len = items[i].label ? strlen(items[i].label) : 0;
        if (len > max_width) {
            max_width = len;
        }
    }
    if (initial_index >= count) {
        initial_index = 0;
    }
    menu->selected = initial_index;
    int required_width = (int)max_width + 4; /* marker + spaces */
    ne_window_append_widget(window, &menu->base, (int)count, required_width);
    return menu;
}

bool ne_checkbox_is_checked(const ne_checkbox *checkbox) {
    return checkbox ? checkbox->checked : false;
}

static void ne_checkbox_notify(struct ne_checkbox *checkbox, ne_app *app) {
    if (checkbox->handler) {
        checkbox->handler(app, checkbox->checked, checkbox->userdata);
    }
}

void ne_checkbox_set_checked(ne_checkbox *checkbox, bool checked, bool notify) {
    if (!checkbox) {
        return;
    }
    if (checkbox->checked == checked) {
        return;
    }
    checkbox->checked = checked;
    ne_window_mark_dirty(checkbox->base.owner);
    if (notify && checkbox->base.owner && checkbox->base.owner->app) {
        ne_checkbox_notify(checkbox, checkbox->base.owner->app);
    }
}

size_t ne_menu_selected_index(const ne_menu *menu) {
    return menu ? menu->selected : 0;
}

static void ne_menu_notify(struct ne_menu *menu, ne_app *app) {
    if (!menu || !menu->handler || menu->count == 0) {
        return;
    }
    ne_menu_entry *entry = &menu->entries[menu->selected];
    menu->handler(app, (int)menu->selected, entry->userdata, menu->userdata);
}

void ne_menu_set_selected_index(ne_menu *menu, size_t index, bool notify) {
    if (!menu || menu->count == 0) {
        return;
    }
    if (index >= menu->count) {
        index = menu->count - 1;
    }
    if (menu->selected == index) {
        return;
    }
    menu->selected = index;
    ne_window_mark_dirty(menu->base.owner);
    if (notify && menu->base.owner && menu->base.owner->app) {
        ne_menu_notify(menu, menu->base.owner->app);
    }
}

void ne_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fflush(stderr);
}

static void ne_app_build_focus_list(ne_app *app) {
    free(app->focus_entries);
    app->focus_entries = NULL;
    app->focus_count = 0;
    size_t count = 0;
    for (size_t i = 0; i < app->window_count; ++i) {
        struct ne_window *window = app->windows[i];
        for (struct ne_widget *widget = window->widgets_head; widget; widget = widget->next) {
            if (widget->vtable && widget->vtable->is_focusable && widget->vtable->is_focusable(widget)) {
                ++count;
            }
        }
    }
    if (count == 0) {
        return;
    }
    app->focus_entries = ne_xcalloc(count, sizeof(ne_focus_entry));
    app->focus_count = count;
    size_t index = 0;
    for (size_t i = 0; i < app->window_count; ++i) {
        struct ne_window *window = app->windows[i];
        for (struct ne_widget *widget = window->widgets_head; widget; widget = widget->next) {
            if (widget->vtable && widget->vtable->is_focusable && widget->vtable->is_focusable(widget)) {
                app->focus_entries[index].window = window;
                app->focus_entries[index].widget = widget;
                ++index;
            }
        }
    }
    if (app->focused_index >= app->focus_count) {
        app->focused_index = 0;
    }
    if (app->focus_count > 0) {
        ne_focus_set(app, app->focused_index);
    }
}

static void ne_window_realize(struct ne_window *window) {
    if (!window) {
        return;
    }
    int term_cols = COLS > 0 ? COLS : 80;
    int term_lines = LINES > 0 ? LINES : 24;

    int min_width = 2 + window->padding_left + window->padding_right + NE_MAX(1, window->required_content_width);
    int min_height = 2 + window->padding_top + window->padding_bottom + NE_MAX(0, window->content_height);

    int width = window->requested_width > 0 ? window->requested_width : min_width;
    int height = window->requested_height > 0 ? window->requested_height : min_height;

    width = NE_MAX(width, min_width);
    height = NE_MAX(height, min_height);

    width = NE_MIN(width, term_cols);
    height = NE_MIN(height, term_lines);

    if (width < 4) {
        width = 4;
    }
    if (height < 3) {
        height = 3;
    }

    int startx = window->requested_x;
    int starty = window->requested_y;
    ne_limit_window_bounds(&startx, term_cols, width);
    ne_limit_window_bounds(&starty, term_lines, height);

    if (window->handle) {
        delwin(window->handle);
        window->handle = NULL;
    }

    window->handle = newwin(height, width, starty, startx);
    if (window->handle) {
        keypad(window->handle, TRUE);
    }

    window->actual_width = width;
    window->actual_height = height;
    window->actual_x = startx;
    window->actual_y = starty;
    ne_window_mark_dirty(window);
}

static void ne_app_layout(ne_app *app) {
    for (size_t i = 0; i < app->window_count; ++i) {
        ne_window_realize(app->windows[i]);
    }
    ne_app_mark_redraw(app);
}

static void ne_app_draw(ne_app *app, bool force) {
    if (!app) {
        return;
    }
    if (!force && !app->redraw_requested) {
        return;
    }
    struct ne_widget *focused_widget = NULL;
    if (app->focus_count > 0 && app->focused_index < app->focus_count) {
        focused_widget = app->focus_entries[app->focused_index].widget;
    }

    for (size_t i = 0; i < app->window_count; ++i) {
        struct ne_window *window = app->windows[i];
        if (!window->handle) {
            continue;
        }
        if (!force && !window->dirty) {
            continue;
        }
        werase(window->handle);
        box(window->handle, 0, 0);
        if (window->title && window->title[0]) {
            int title_len = (int)strlen(window->title);
            int usable = window->actual_width - 2;
            if (usable > 0) {
                if (title_len > usable) {
                    title_len = usable;
                }
                int title_x = (window->actual_width - title_len) / 2;
                mvwaddnstr(window->handle, 0, title_x, window->title, title_len);
            }
        }
        for (struct ne_widget *widget = window->widgets_head; widget; widget = widget->next) {
            bool focused = (widget == focused_widget);
            if (widget->vtable && widget->vtable->draw) {
                widget->vtable->draw(widget, window, focused);
            }
        }
        wnoutrefresh(window->handle);
        window->dirty = false;
    }
    doupdate();
    app->redraw_requested = false;
}

static void ne_focus_set(ne_app *app, size_t index) {
    if (!app || app->focus_count == 0) {
        return;
    }
    size_t clamped = index % app->focus_count;
    if (app->focused_index == clamped && app->focus_entries) {
        return;
    }
    struct ne_window *prev_window = NULL;
    struct ne_widget *prev_widget = NULL;
    if (app->focus_entries && app->focused_index < app->focus_count) {
        prev_window = app->focus_entries[app->focused_index].window;
        prev_widget = app->focus_entries[app->focused_index].widget;
    }
    app->focused_index = clamped;
    struct ne_focus_entry *entry = &app->focus_entries[app->focused_index];
    if (entry->window) {
        ne_window_mark_dirty(entry->window);
    }
    if (prev_window && prev_window != entry->window) {
        ne_window_mark_dirty(prev_window);
    } else if (prev_widget && prev_widget != entry->widget && entry->window) {
        ne_window_mark_dirty(entry->window);
    }
}

static void ne_focus_next(ne_app *app) {
    if (!app || app->focus_count == 0) {
        return;
    }
    ne_focus_set(app, (app->focused_index + 1) % app->focus_count);
}

static void ne_focus_prev(ne_app *app) {
    if (!app || app->focus_count == 0) {
        return;
    }
    size_t next = (app->focused_index + app->focus_count - 1) % app->focus_count;
    ne_focus_set(app, next);
}

static void ne_dispatch_to_focused(ne_app *app, int ch) {
    if (!app || app->focus_count == 0) {
        return;
    }
    if (app->focused_index >= app->focus_count) {
        return;
    }
    ne_focus_entry *entry = &app->focus_entries[app->focused_index];
    if (!entry->widget || !entry->widget->vtable || !entry->widget->vtable->handle_input) {
        return;
    }
    entry->widget->vtable->handle_input(entry->widget, app, ch);
}

void ne_app_run(ne_app *app) {
    if (!app || app->running) {
        return;
    }

    app->should_quit = false;
    app->running = true;

    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(1, COLOR_WHITE, COLOR_BLUE);
        init_pair(2, COLOR_YELLOW, -1);
    }

    ne_app_layout(app);
    ne_app_build_focus_list(app);
    ne_app_draw(app, true);

    while (!app->should_quit) {
        int ch = getch();
        if (ch == ERR) {
            continue;
        }
        switch (ch) {
            case '\t':
                ne_focus_next(app);
                break;
            case KEY_BTAB:
                ne_focus_prev(app);
                break;
            case KEY_RESIZE:
                ne_app_layout(app);
                break;
            default:
                ne_dispatch_to_focused(app, ch);
                break;
        }
        ne_app_draw(app, false);
    }

    for (size_t i = 0; i < app->window_count; ++i) {
        if (app->windows[i]->handle) {
            delwin(app->windows[i]->handle);
            app->windows[i]->handle = NULL;
        }
    }
    endwin();
    app->running = false;
}

static void ne_label_draw(struct ne_widget *widget, struct ne_window *window, bool focused) {
    UNUSED(focused);
    struct ne_label *label = (struct ne_label *)widget;
    int row = ne_window_content_origin_y(window) + widget->y_offset;
    ne_window_blank_line(window, row);
    int origin_x = ne_window_content_origin_x(window);
    int width = ne_window_content_width(window);
    if (width <= 0) {
        return;
    }
    if (!label->text) {
        return;
    }
    mvwaddnstr(window->handle, row, origin_x, label->text, width);
}

static void ne_label_destroy(struct ne_widget *widget) {
    struct ne_label *label = (struct ne_label *)widget;
    free(label->text);
}

static bool ne_label_focusable(const struct ne_widget *widget) {
    UNUSED(widget);
    return false;
}

static void ne_button_draw(struct ne_widget *widget, struct ne_window *window, bool focused) {
    struct ne_button *button = (struct ne_button *)widget;
    int row = ne_window_content_origin_y(window) + widget->y_offset;
    ne_window_blank_line(window, row);
    int origin_x = ne_window_content_origin_x(window);
    int width = ne_window_content_width(window);
    if (width <= 0) {
        return;
    }
    char buffer[512];
    snprintf(buffer, sizeof(buffer), "[ %s ]", button->label);
    int len = (int)strlen(buffer);
    if (len > width) {
        buffer[width] = '\0';
        len = width;
    }
    if (focused) {
        wattron(window->handle, A_REVERSE);
    }
    mvwaddnstr(window->handle, row, origin_x, buffer, len);
    if (focused) {
        wattroff(window->handle, A_REVERSE);
    }
}

static void ne_button_handle_input(struct ne_widget *widget, ne_app *app, int ch) {
    struct ne_button *button = (struct ne_button *)widget;
    if (ch == '\n' || ch == '\r' || ch == KEY_ENTER || ch == ' ') {
        if (button->handler) {
            button->handler(app, button->userdata);
        }
    }
}

static void ne_button_destroy(struct ne_widget *widget) {
    struct ne_button *button = (struct ne_button *)widget;
    free(button->label);
}

static bool ne_button_focusable(const struct ne_widget *widget) {
    UNUSED(widget);
    return true;
}

static void ne_checkbox_draw(struct ne_widget *widget, struct ne_window *window, bool focused) {
    struct ne_checkbox *checkbox = (struct ne_checkbox *)widget;
    int row = ne_window_content_origin_y(window) + widget->y_offset;
    ne_window_blank_line(window, row);
    int origin_x = ne_window_content_origin_x(window);
    int width = ne_window_content_width(window);
    if (width <= 0) {
        return;
    }
    char buffer[512];
    snprintf(buffer, sizeof(buffer), "[%c] %s", checkbox->checked ? 'x' : ' ', checkbox->label);
    int len = (int)strlen(buffer);
    if (len > width) {
        buffer[width] = '\0';
        len = width;
    }
    if (focused) {
        wattron(window->handle, A_REVERSE);
    }
    mvwaddnstr(window->handle, row, origin_x, buffer, len);
    if (focused) {
        wattroff(window->handle, A_REVERSE);
    }
}

static void ne_checkbox_handle_input(struct ne_widget *widget, ne_app *app, int ch) {
    struct ne_checkbox *checkbox = (struct ne_checkbox *)widget;
    if (ch == ' ' || ch == '\n' || ch == '\r' || ch == KEY_ENTER) {
        checkbox->checked = !checkbox->checked;
        ne_window_mark_dirty(checkbox->base.owner);
        ne_checkbox_notify(checkbox, app);
    }
}

static void ne_checkbox_destroy(struct ne_widget *widget) {
    struct ne_checkbox *checkbox = (struct ne_checkbox *)widget;
    free(checkbox->label);
}

static bool ne_checkbox_focusable(const struct ne_widget *widget) {
    UNUSED(widget);
    return true;
}

static void ne_menu_draw(struct ne_widget *widget, struct ne_window *window, bool focused) {
    struct ne_menu *menu = (struct ne_menu *)widget;
    int origin_y = ne_window_content_origin_y(window) + widget->y_offset;
    int origin_x = ne_window_content_origin_x(window);
    int width = ne_window_content_width(window);
    if (width <= 0) {
        return;
    }
    for (size_t i = 0; i < menu->count; ++i) {
        int row = origin_y + (int)i;
        ne_window_blank_line(window, row);
        bool selected = (i == menu->selected);
        if (selected && focused) {
            wattron(window->handle, A_REVERSE);
        } else if (selected) {
            wattron(window->handle, A_BOLD);
        }
        char marker = selected ? '>' : ' ';
        char buffer[512];
        snprintf(buffer, sizeof(buffer), "%c %s", marker, menu->entries[i].label ? menu->entries[i].label : "");
        mvwaddnstr(window->handle, row, origin_x, buffer, width);
        if (selected && focused) {
            wattroff(window->handle, A_REVERSE);
        } else if (selected) {
            wattroff(window->handle, A_BOLD);
        }
    }
}

static void ne_menu_handle_input(struct ne_widget *widget, ne_app *app, int ch) {
    struct ne_menu *menu = (struct ne_menu *)widget;
    if (menu->count == 0) {
        return;
    }
    size_t prev = menu->selected;
    switch (ch) {
        case KEY_UP:
        case 'k':
            if (menu->selected == 0) {
                menu->selected = menu->count - 1;
            } else {
                menu->selected--;
            }
            break;
        case KEY_DOWN:
        case 'j':
            menu->selected = (menu->selected + 1) % menu->count;
            break;
        case '\n':
        case '\r':
        case KEY_ENTER:
        case ' ':
            ne_menu_notify(menu, app);
            return;
        default:
            return;
    }
    if (prev != menu->selected) {
        ne_window_mark_dirty(menu->base.owner);
    }
}

static void ne_menu_destroy(struct ne_widget *widget) {
    struct ne_menu *menu = (struct ne_menu *)widget;
    if (!menu->entries) {
        return;
    }
    for (size_t i = 0; i < menu->count; ++i) {
        free(menu->entries[i].label);
    }
    free(menu->entries);
}

static bool ne_menu_focusable(const struct ne_widget *widget) {
    UNUSED(widget);
    return true;
}
