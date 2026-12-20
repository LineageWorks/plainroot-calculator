# Plainroot Calculator

Plainroot Calculator is a keyboard-friendly desktop calculator built with
Plainroot Toolkit and [libqalculate](https://github.com/Qalculate/libqalculate).
It evaluates calculations with libqalculate. Use the on-screen keypad or the
matching keyboard keys, then press **Enter**, **=**, or **Ctrl+Enter** to
calculate. The expression and result stay together in the display.

Calculator opens in **Standard**, with the expression and result above a
four-column keypad. **AC** clears the calculation, **⌫** deletes the last
character, and **±** negates the current expression or result. Long expressions
and results scroll horizontally. Focus an overflowing readout and use the
arrow keys, Home, or End to inspect it.

The workspace selector opens **Standard** and **Graph**. In Standard, the
**Scientific** toggle adds or hides the scientific controls while keeping
the same arithmetic keypad and calculation. It starts off in a new process
and retains its selection when visiting Graph during the session.
The independent **History** action opens a read-only sheet of recent calculations.
**Inspect calculation** opens a read-only sheet with the complete expression and
result. Focus either value to select and copy its original text. The result
shows the angle unit in effect when it was evaluated, alongside the current
unit if they differ.
Scientific adds functions and parentheses to the existing calculation.
Trigonometry starts in degrees, and the angle button switches to radians
with or without the Scientific controls shown. The **Memory** menu in
Standard can store a result, add or subtract a result, and recall it into
an expression.

The keypad uses a period as its decimal separator in every interface language.
The scientific controls include libqalculate functions and constants.
**Backspace** and **Delete** remove the last entered character; **Escape** clears
the calculation. Arabic and Persian digits are accepted from the keyboard.

The application is localized in English, German, Russian, Arabic, and Hebrew.
The interface uses Material 3 semantic color roles and follows locale text
direction.

The Standard layout follows the [Calculator v1.0 design studies](https://github.com/LineageWorks/plainroot-art/tree/d545fc8/design-system/applications/calculator/v1.0).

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

History retains the twelve latest successful ordinary evaluations for the
current process. Select a calculation, then inspect its complete expression,
result and evaluation angle. Use Ctrl+C after selecting text for native copy.
The explicit transfer actions replace the active expression in Standard; reevaluation also calculates once using the current settings.
History can be inspected or cleared from Graph without changing the graph.
Memory remains a separate session-local register. Its menu includes a
read-only inspection action, and MC clears only Memory.

The Graph workspace presents the chart first. Open Functions to edit the
existing function definitions, or use Focus chart to give the same chart
more space. Series markers and numbered legend controls provide named
selection independent of color. Inspect graph shows the actual sampled
input and angle, stored numerical coordinates and visible axis ranges.
These values are numerical samples from the plotted data. They can be
selected and copied without evaluating the function again. A failed plot
retains the previous successful graph and its sampled-input provenance.
