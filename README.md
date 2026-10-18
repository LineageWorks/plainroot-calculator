# Plainroot Calculator

Plainroot Calculator is a keyboard-friendly desktop calculator built with
Plainroot Toolkit and [libqalculate](https://github.com/Qalculate/libqalculate).
It evaluates expressions with libqalculate. Build expressions with the
on-screen keypad, then press **=** or **Ctrl+Enter** to calculate. The display
shows the current expression and its result together.

The keypad uses a period as its decimal separator in every interface language.

Keyboard input mirrors the keypad: `0`–`9`, `+`, `-`, `*` (or `x`), `/`,
parentheses, and `.` or `,` enter values and operations. `=` or **Enter**
calculates, **Backspace** or **Delete** removes the last character, and **C** or
**Escape** clears. Arabic and Persian digits are accepted too.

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
