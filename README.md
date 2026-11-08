# Plainroot Calculator

Plainroot Calculator is a keyboard-friendly desktop calculator built with
Plainroot Toolkit and [libqalculate](https://github.com/Qalculate/libqalculate).
It evaluates calculations with libqalculate. Use the on-screen keypad or the
matching keyboard keys, then press **Enter**, **=**, or **Ctrl+Enter** to
calculate. The expression and result stay together in the display.

The calculator keeps its controls together in one view. The number and basic
arithmetic keypad stays on the right, while advanced functions, angle units,
and memory stay in the scrollable panel on the left. Trigonometry starts in
degrees; the angle button switches to radians. Memory can store a result, add
to or subtract from it, and insert it back into the calculation.

The keypad uses a period as its decimal separator in every interface language.
The scientific controls include libqalculate functions and constants.
**Backspace** and **Delete** remove the last entered character; **Escape** clears
the calculation. Arabic and Persian digits are accepted from the keyboard.

The application is localized in English, German, Russian, Arabic, and Hebrew.
The interface uses Material 3 semantic color roles and follows locale text
direction.

## Function graphs

The Graph view plots `y = f(x)` using bounded samples from libqalculate. It
accepts 2–257 samples per plot, limits function expressions to 256 bytes, and
applies an 8 ms per-sample timeout within a 350 ms overall evaluation budget.
Undefined or non-real values become gaps. A failed plot request leaves the last
successful graph visible. Blank both y limits to fit the vertical domain
automatically; set both to choose an explicit range.

Focus the plot to inspect samples with Left/Right, Home, and End. Shift+Arrow
pans, plus/minus and the zoom buttons change scale, and Reset restores the
initial range. Drag to pan with the pointer, click near a segment to select its
nearest sample, or use the scroll wheel to zoom.

From the `plainroot-desktop` workspace root, run the Calculator tests with:

```sh
meson test -C build/plainroot-calculator --print-errorlogs
```

The suite covers bounded function sampling and the graph view's layout at
phone, tablet, and laptop widths. It checks RTL range-field ordering and
keyboard and pointer sample inspection. Interactive compositor review is still
needed for theme changes, resizing, pointer placement, and visual legibility.

## Build and run

From `plainroot-desktop`, use its locale selector:

```sh
just build-calculator
just --set locale en run-calculator
```

Supported locale values are `system`, `en`, `de`, `ru`, `ar`, and `he`.
The consumer build uses the uninstalled Plainroot libraries from the adjacent
`plainroot-desktop/build` workspace and the system `libqalculate` development
package.

You can also invoke the consumer scripts directly:

```sh
../plainroot-calculator/scripts/build.sh
../plainroot-calculator/scripts/run.sh system
```

## License

Plainroot Calculator is licensed under GPL-3.0-or-later. libqalculate is
licensed under GPL-2.0-or-later and is linked as a library.
