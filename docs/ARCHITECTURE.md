# Architecture

## Overview
`ncurses-easy` is organised into three layers:

1. **Application runtime (`ne_app`)** – Owns all windows, initializes and tears down ncurses, drives the main input/render loop, and keeps the focus chain.
2. **Windows (`ne_window`)** – Lightweight containers that provide borders, titles, padding, and automatic vertical layout for child widgets.
3. **Widgets** – Individually focusable or passive UI elements that implement a tiny virtual interface for drawing, input, and cleanup.

Each layer is intentionally small to keep the public API approachable and the implementation extensible.

## Core Types
- `ne_app`
  - Holds a dynamic array of windows and a flat focus list (`window + widget` pairs).
  - Exposes `ne_app_run()` which internally calls `initscr()`, configures curses modes, and enters the main loop until `ne_app_quit()` is requested.
- `ne_window`
  - Created with `ne_window_create()`. Stores requested size/position, title, layout padding, and a singly linked list of widgets.
  - During `ne_app_run()` each window turns into an ncurses `WINDOW *` and keeps track of actual on-screen coordinates, clamped to the current terminal size.
- `ne_widget`
  - The base struct embedded in every widget implementation. Supplies `draw`, `handle_input`, `destroy`, and `is_focusable` hooks via a shared vtable.
  - Widgets provide their own payload data (text, callbacks, state) while the runtime handles layout, focus, and redraw scheduling.

## Event Loop
1. `ne_app_run()` materializes windows, builds the focus list, draws once, and then drops into a `while (!quit)` loop reading `getch()`.
2. Navigation keys (`TAB`, `KEY_BTAB`) rotate through the focus list. `KEY_RESIZE` triggers a relayout.
3. Any other key is forwarded to the currently focused widget (if it accepts focus).
4. After handling input the runtime redraws only the windows marked dirty (currently we mark the whole window, which keeps the logic simple).

Callbacks always receive the owning `ne_app *` and the user-supplied `userdata` pointer. Widgets can synchronously invoke `ne_app_quit(app)` to terminate the loop.

## Adding Widgets
To create a new widget type:

1. Define a struct with `ne_widget` as the first member.
2. Implement vtable callbacks for drawing, input, destruction, and focus capability.
3. Provide an `ne_window_add_*` helper that allocates the widget, fills its configuration, and appends it to the window's widget list.

Refer to the source for the button, checkbox, or menu implementations for a template.

## Future Extensions
- **Layout managers** – add horizontal stacks or grids alongside the current vertical stack.
- **Theming** – centralize color pairs and attributes to allow runtime theme selection.
- **Async input** – optional timer hooks for animations or background work.

The current code aims to keep these evolutions straightforward by keeping the widget contract small and focusing on composable, testable modules.
