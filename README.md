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

The Graph view plots up to six `y = f(x)` functions at once using bounded
samples from libqalculate. Choose **Add function** to create another input,
then choose **Plot** to update the curves. Each function has its own color and
can be removed independently. Empty inputs are ignored; undefined or non-real
values become gaps. A failed plot request leaves the last successful graph
visible, and the y range fits the visible values from all plotted functions.
Each plot and resample shares a 350 ms evaluation deadline across its functions;
if it expires, the last successful graph remains visible.

Focus the plot to inspect samples with Left/Right, Home, and End. Shift+Arrow
pans, plus/minus and the zoom buttons change scale, and Reset restores the
initial range. Drag to pan with the pointer, click near a segment to select its
nearest sample, or use the scroll wheel to zoom.

From the `plainroot-desktop-consumers` workspace root, run the Calculator tests
with:

```sh
meson test -C build/plainroot-calculator --print-errorlogs
```

The suite covers bounded function sampling, the shared graph-evaluation
deadline, and the graph view's layout at phone, tablet, and laptop widths. It
checks multi-function plotting, the six-function limit, remove-and-add ordering,
invalid-plot preservation, RTL layout, and keyboard and pointer sample
inspection. Interactive compositor review is still needed for theme changes,
resizing, pointer placement, and visual legibility.

## Build and run

From `plainroot-desktop-consumers`, use the Consumers locale selector:

```sh
just build-calculator
just --set locale en run-calculator
```

Supported locale values are `system`, `en`, `de`, `ru`, `ar`, and `he`.
The consumer build uses the uninstalled Plainroot libraries from the sibling
`plainroot-api/build` workspace and the system `libqalculate` development
package.

You can also invoke the consumer scripts directly:

```sh
../plainroot-calculator/scripts/build.sh
../plainroot-calculator/scripts/run.sh system
```

## License

Plainroot Calculator is licensed under GPL-3.0-or-later. libqalculate is
licensed under GPL-2.0-or-later and is linked as a library.
