# Data paths

Portable prefs and settings for ofKitty apps. See also [preferences.md](preferences.md).

## Source files

| What | File |
|------|------|
| Normalize / resolve helpers | [`src/OfDataPath.h`](../src/OfDataPath.h), [`src/OfDataPath.cpp`](../src/OfDataPath.cpp) |
| `Runtime::dataPath` / wrappers | [`src/Runtime.h`](../src/Runtime.h), [`src/Runtime.cpp`](../src/Runtime.cpp) |

---

## Data root = `bin/data`

openFrameworks resolves the data folder with `ofToDataPath`. By default that is **`bin/data/`** next to the executable — not the process cwd, and not bare `bin/`.

**Always** load and save app settings through `ofToDataPath` or `Runtime::dataPath`. Never hand-build absolute repo paths into JSON.

---

## `setDataSubdir` + `dataPath`

Kit chrome prefs (`appPrefs.json`, `imgui.ini`, `theme.json`, `uiScale.json`, `shortcuts.json`) live under:

```text
bin/data/<dataSubdir>/   # when setDataSubdir("AppName") was called
bin/data/                # when dataSubdir is empty
```

```cpp
ofkitty::runtime().setDataSubdir("gcodeSender"); // before attach()
const std::string path = ofkitty::runtime().dataPath("appPrefs.json");
```

Addon JSON that should sit next to those files should use `runtime().dataPath("myPrefs.json")` so `dataSubdir` is respected.

---

## Portable paths in JSON

| API | Use |
|-----|-----|
| `ofkitty::normalizeDataPath(path)` | Store in prefs/JSON: forward slashes; strip the data-root prefix when under `bin/data` |
| `ofkitty::resolveDataPath(path)` | Absolute path for file I/O |
| `ofkitty::isUnderDataPath(path)` | Whether the path is under the data root |
| `Runtime::normalizeDataPath` / `resolveDataPath` / `isUnderDataPath` | Same helpers on the Runtime singleton |

Rules:

- **App settings / relocatable resources** (snippets, zones, machine prefs, presets under data): store **normalized data-relative** strings only, e.g. `settings/snippets/inject_5.gcode`.
- **User documents** (Save As projects, imports outside data, recent files to arbitrary folders): absolute paths are OK; if a path is under data, prefer the normalized relative form when writing prefs.

```cpp
// Save
j["snippetPath"] = ofkitty::normalizeDataPath(absoluteOrRelative);

// Load / open file
std::ifstream ifs(ofkitty::resolveDataPath(j["snippetPath"]));
```

ofxPlotter (no ofxKit dependency) mirrors the same rules in `normalizeSnippetResourcePath` / `resolveSnippetResourcePath` for snippet fields, forcing the `settings/snippets/` prefix for bare filenames.

---

## Recommended layout under data

| Kind | Location |
|------|----------|
| Kit chrome prefs | `dataPath("…")` → `bin/data/<subdir>/` |
| Machine / zones / injections | `settings/*.json`, `settings/snippets/` |
| Plotter presets | `settings/pen_presets/`, `settings/gcode_presets/` |

Do **not** write settings outside `bin/data`.
