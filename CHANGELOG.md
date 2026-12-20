# Changelog

## 0.1.0 (unreleased)

- Keep Standard as the calculation workspace and expose Scientific as a
  session-local extension with accessible checked state. Preserve the
  existing arithmetic and scientific banks, angle and Memory access,
  mathematical context, and activation across visits to Graph.

- Add a read-only calculation inspector with complete expression and result
  selection and copy, and show the angle setting used for the displayed result.
- Wrap measured scientific control groups and the workspace toolbar using
  the existing text preference and full labels.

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

### History and Memory refinement (candidate)

- Select retained calculations independently and inspect or copy their complete
  values and original evaluation angle. Explicit transfer and reevaluation
  remain separate operations.
- Inspect the single Memory value and distinguish an empty register from zero.
  Clear History separately through an in-sheet confirmation.

### Graph refinement (candidate)

- Chart-first adaptive composition, independently disclosed function controls
  and in-window chart focus.
- Measured tick labels, stable plot gutters, semantic series colors with
  matching geometric markers, and explicit series selection and pan actions.
- Read-only sample and visible-range inspection with successful-sample
  definition and angle provenance.
