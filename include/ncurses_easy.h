#ifndef NCURSES_EASY_H
#define NCURSES_EASY_H

#include <stdbool.h>
#include <stddef.h>
#include <limits.h>

#ifdef __cplusplus
extern "C" {
#endif

#define NE_CENTERED INT_MIN

#if defined(__GNUC__) || defined(__clang__)
#define NE_PRINTF(fmt_index, arg_index) __attribute__((format(printf, fmt_index, arg_index)))
#else
#define NE_PRINTF(fmt_index, arg_index)
#endif

typedef struct ne_app ne_app;
typedef struct ne_window ne_window;
typedef struct ne_widget ne_widget;
typedef struct ne_button ne_button;
typedef struct ne_checkbox ne_checkbox;
typedef struct ne_menu ne_menu;

typedef struct {
    const char *label;
    void *userdata;
} ne_menu_item;

typedef void (*ne_button_handler)(ne_app *app, void *userdata);
typedef void (*ne_checkbox_handler)(ne_app *app, bool checked, void *userdata);
typedef void (*ne_menu_handler)(ne_app *app, int index, void *item_userdata, void *userdata);

ne_app *ne_app_create(void);
void ne_app_destroy(ne_app *app);
void ne_app_run(ne_app *app);
void ne_app_quit(ne_app *app);
bool ne_app_is_running(const ne_app *app);

void ne_log(const char *fmt, ...) NE_PRINTF(1, 2);

ne_window *ne_window_create(ne_app *app,
                            const char *title,
                            int width,
                            int height,
                            int startx,
                            int starty);
void ne_window_set_padding(ne_window *window, int top, int right, int bottom, int left);
void ne_window_set_row_spacing(ne_window *window, int spacing);
void ne_window_add_spacer(ne_window *window, int lines);

void ne_window_add_label(ne_window *window, const char *text);
ne_button *ne_window_add_button(ne_window *window,
                                const char *label,
                                ne_button_handler handler,
                                void *userdata);
ne_checkbox *ne_window_add_checkbox(ne_window *window,
                                    const char *label,
                                    bool checked,
                                    ne_checkbox_handler handler,
                                    void *userdata);
ne_menu *ne_window_add_menu(ne_window *window,
                            const ne_menu_item *items,
                            size_t count,
                            size_t initial_index,
                            ne_menu_handler handler,
                            void *userdata);

bool ne_checkbox_is_checked(const ne_checkbox *checkbox);
void ne_checkbox_set_checked(ne_checkbox *checkbox, bool checked, bool notify);
size_t ne_menu_selected_index(const ne_menu *menu);
void ne_menu_set_selected_index(ne_menu *menu, size_t index, bool notify);

#ifdef __cplusplus
}
#endif

#endif
