# Dirty state

ofKitty uses a **dirty-only** invalidate convention (industry default).

```text
dirty == true  → needs sync / rebuild / redraw / consume / save
dirty == false → up to date  (what people casually call “fresh”)
```

“Fresh” is prose for `!dirty`. Do **not** add `setFresh` / `isFresh` / `fresh_component` APIs.

```mermaid
flowchart LR
  edit[Edit or invalidate] --> markDirty[markDirty]
  markDirty --> dirtyTrue["dirty = true"]
  dirtyTrue --> consumer[System / FBO / save UI]
  consumer --> clearDirty[clearDirty after sync]
  clearDirty --> dirtyFalse["dirty = false"]
```

## Which API where

| Concern | Prefer | Notes |
|---|---|---|
| Unsaved document | `ofxDocumentKit` `DirtyTracker` — `session().markDirty()` / `isDirty()` / `clearDirty()` | Session-level, not an ECS component |
| Entity / reusable cache marker | `ecs::dirty_component` — `markDirty()` / `clearDirty()` / `isDirty()` / `lastDirtied()` | Queryable; skip on `.ofdoc` serialize |
| Flag owned by a typed cache | `bool dirty` on that component | e.g. `fbo_component.dirty`, gradient mesh cache |
| ofxKit viewport FBO | `ViewportInstance::dirty` | Plain field on the shell viewport, not ECS |

Multiple independent caches on one entity need **multiple** bits (separate `dirty_component` members or fields), not one shared tag.

## Examples

### Entity cache marker

```cpp
auto& d = reg.get_or_emplace<ecs::dirty_component>(e);
d.markDirty();                 // content changed

// later, in a system:
if (!d.isDirty()) return;
rebuild(...);
d.clearDirty();
```

### Document unsaved

```cpp
// after an edit (and usually after undoStack().push(...))
m_docKit.session().markDirty();
```

### ofxKit viewport

```cpp
vp.dirty = true;   // force FBO re-render next frame
// Runtime clears vp.dirty after a successful render
```

## Anti-patterns

- **`setFresh(true)` meaning “needs work”** — that polarity is the opposite of English “fresh” and caused ofKitty’s old confusion. Use `markDirty()`.
- **Two independent fresh + dirty bits** — they must be duals of one concept: `isDirty() == ! “fresh”`.
- **One `dirty_component` for three caches** — if flat paths, SVG preview, and toolpath preview invalidate separately, keep three flags (as `ofxPlotter` `canvas_cache_component` does).

## Checklist for new code

1. Name the flag after dirty / needs-work polarity (`markDirty` / `isDirty` / `clearDirty`).
2. Pick session (`DirtyTracker`) vs entity (`dirty_component`) vs field (`bool dirty`) from the table above.
3. Clear dirty only after the sync that consumed it succeeded.
4. Do not serialize runtime dirty markers into `.ofdoc`.

## Related

- [undo.md](undo.md) — push undo, then mark the document dirty
- [viewport-window.md](viewport-window.md) — `vp.dirty` for FBO re-render
- [addon-boundaries.md](addon-boundaries.md) — where components vs kits live
- ofxDocumentKit README — `session().markDirty()`
- ofxEnTTKit `COMPONENTS_REFERENCE.md` — `dirty_component`
