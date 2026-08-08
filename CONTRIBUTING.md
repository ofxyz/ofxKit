# Contributing to ofxKit / the ofKitty stack

ofKitty is a **stack of addons**, not a single package. Before adding code, read

1. **[docs/supported-stack.md](docs/supported-stack.md)** — what is officially
   part of ofKitty (spine, shell utilities, domain *Kit addons).
2. **[docs/addon-boundaries.md](docs/addon-boundaries.md)** — where new code
   belongs: the four layers, the three editing modes, and the **Kit integration
   contract**.
3. **[docs/dirty-state.md](docs/dirty-state.md)** — dirty-only invalidate
   convention (`markDirty` / `isDirty` / `clearDirty`; no `fresh` APIs).

## Where things go

- **A new openFrameworks type you want to edit?**
  component in `ofxEnTTKit` → field UI in `ofxEnTTInspector` (and dispatch it in
  `entity_inspector.cpp`) → add a domain *Kit only if it needs canvas
  manipulation beyond scalar fields.
- **A domain tool or workflow window?** It does **not** go in ofxKit core. Make
  (or extend) an `ofx-X-Kit` addon that integrates via `registerWith(runtime)`.
- **A reusable ImGui widget/panel?** It goes in its widget addon (e.g.
  `ofxImGuiTextEdit`), Runtime-agnostic, with shell hooks injected as callbacks.

## The Kit integration contract (please follow exactly)

Own by reference, never re-export. A kit exposes at most `registerWith(runtime)`
(wire dialogs/window/font once) plus a `panel()` accessor; ofxKit core owns none
of it. The full explanation and reference implementations
(`ofxVectorEditor → ofxVectorKit`, `ofxImGuiTextEdit → ofxCodeEditorKit`) are in
[docs/addon-boundaries.md](docs/addon-boundaries.md#the-kit-integration-contract-own-by-reference-never-re-export).

## Keep docs honest

- Adding/shipping a *Kit addon → update `docs/supported-stack.md` in the same PR.
- Wiring a new component into Properties → update the coverage matrix in
  `docs/addon-boundaries.md`.
