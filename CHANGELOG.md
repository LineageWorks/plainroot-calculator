# Changelog

## 0.1.0 (unreleased)

- Identify the function plot as a chart for assistive technology.

- Scale rendered Graph axis labels with the text preference, space tick labels
  to avoid overlap, and use the theme's focus outline width.
- Reflow graph controls instead of failing to lay out enlarged translations
  when the window crosses the compact layout breakpoint.
- Wrap graph function hints and expose the hint as the input's accessible description.
- Wrap the selected graph coordinates so both values stay visible on narrow windows.
- Route plus and minus to the focused graph for zooming and keep them available
  when editing a function. Use the keyboard to reach readouts below the visible area.
- Keep keypad labels visible in narrow windows when the system text size
  increases.
