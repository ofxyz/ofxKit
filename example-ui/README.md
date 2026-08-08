# example-ui

Shows ofxEnTTKit **clickable** glue: a rectangle button toggles a `flag_component` on a Lamp entity.

## Run

1. Play mode (not edit) — `TAB` / `Ctrl+E` toggles edit mode.
2. Click the blue button.
3. Lamp glow turns yellow when `On` is true.

## Pieces

- `clickable_component` + `click_bind_component` on the button
- `flag_component` on Lamp (`On`)
- `ClickableSystem` + `clickable_pointer_ctx` (content-space mouse from MainView2D)
- `inspector::installClickBindReflectorHook()` for PropertyReflector writes
