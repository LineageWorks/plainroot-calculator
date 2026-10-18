# Plainroot Calculator

Plainroot Calculator is a keyboard-friendly desktop calculator built with
Plainroot Toolkit and [libqalculate](https://github.com/Qalculate/libqalculate).
It evaluates expressions with libqalculate. Type directly into the expression
field or use the on-screen keypad, then press **Enter**, **=**, or
**Ctrl+Enter** to calculate. The expression and result stay together in the
display.

The calculator keeps its controls together in one view. The number and basic
arithmetic keypad stays on the right, while advanced functions, angle units,
memory, and the latest 12 calculations stay in the scrollable panel on the left.
Trigonometry starts in degrees; the angle button switches to radians. Select a
history entry to recall its expression. Memory can store a result, add to or
subtract from it, and insert it back into the expression.

The keypad uses a period as its decimal separator in every interface language.
Expressions can also use libqalculate functions and unit conversion syntax, for
example `sin(30)`, `sqrt(81)`, or `5 km to miles`. **Backspace** and **Delete**
edit around the caret, and the text field supports selection and clipboard
shortcuts. **Escape** clears the expression. Arabic and Persian digits are
accepted too.

The application is localized in English, German, Russian, Arabic, and Hebrew.
The interface uses Material 3 semantic color roles and follows locale text
direction.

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
