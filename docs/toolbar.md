# Toolbar



The **Toolbar** is a compact floating ImGui panel (visible in Edit mode). It shows a vertical stack of square icon buttons — one per registered `ToolbarItem`. Tool buttons use `ImFonts::ToolbarToolIconButton` (extra padding); grip/close chrome uses the tighter `ToolbarIconButton`.



See [toolbar-groups.md](toolbar-groups.md) for group ownership (**ofxKit**: gizmo / select / ruler; **ofxVectorKit**: pen / stroke; **ofxPlotterKit**: composite plotter bundle).



The Toolbar **window** is always registered by the Runtime (hidden by default, like Preferences). Register your items once in `setup()` — typically inside `addPostSetupHook` after fonts load — then show the panel explicitly:



```cpp
#include "ofxVectorKit.h"

ofxVectorKit::ofxVectorKit m_vectorKit;

void ofApp::setup() {
    m_vectorKit.registerWith(runtime(), {
        .pathConfig = &m_config,
    });
}
```



Visibility is never auto-toggled: use `setWindowVisible("Toolbar", true/false)` when you want the panel shown or hidden.



## Registering a tool



```cpp

ofkitty::runtime().registerToolbarItem({

    "myapp.select",          // id — unique dot-namespaced string

    ICON_FA_MOUSE_POINTER,   // icon — Font Awesome glyph or any short UTF-8 string

    "Select (V)",            // tooltip shown on hover

    [&]{ return tool == SELECT; },   // isActive — button is highlighted when true

    [&]{ tool = SELECT; }            // onSelect — called on click

    // group omitted → no separator grouping

});

```



All fields except `id` and `icon` are optional (callbacks can be `nullptr`).



Items are stored in a flat append-only list in registration order.



## Groups and separators



Items with the same non-empty `group` string are clustered together. A horizontal separator is drawn between each group transition.



```cpp

// Selection tools group

runtime().registerToolbarItem({"app.select", ICON_FA_MOUSE_POINTER, "Select",

    [&]{ return tool == SELECT; }, [&]{ tool = SELECT; }, "selection"});

runtime().registerToolbarItem({"app.direct", ICON_FA_LOCATION_ARROW, "Direct Select",

    [&]{ return tool == DIRECT; }, [&]{ tool = DIRECT; }, "selection"});



// Draw tools group — separator is automatically inserted above

runtime().registerToolbarItem({"app.pen", ICON_FA_BEZIER_CURVE, "Pen",

    [&]{ return tool == PEN; }, [&]{ tool = PEN; }, "draw"});

runtime().registerToolbarItem({"app.rect", ICON_FA_SQUARE, "Rectangle",

    [&]{ return tool == RECT; }, [&]{ tool = RECT; }, "draw"});

```



Items with no group and items in different groups are separated as follows:



- A separator appears between any two consecutive items whose `group` fields differ and at least one of them is non-empty.

- Items with an empty `group` are treated as their own group of one.



## ToolbarItem fields



| Field | Type | Description |

|---|---|---|

| `id` | `std::string` | Unique identifier; required |

| `icon` | `const char*` | FA glyph literal or short label displayed on the button |

| `tooltip` | `std::string` | Shown in an ImGui tooltip on hover |

| `isActive` | `function<bool()>` | Returns `true` when the button should be highlighted |

| `onSelect` | `function<void()>` | Called when the button is clicked |

| `group` | `std::string` | Clustering key for separator placement |



## Using Font Awesome icons



`Runtime::attach` loads Input Sans + Font Awesome 5 Solid via `ImFonts::LoadDefaultFonts` (from **ofxImGuiStyle**). Toolbar buttons use `ImFonts::ToolbarIconButton`; include `IconsFontAwesome5.h` when registering items:



```cpp

#include <ofxImGuiStyle/src/IconsFontAwesome5.h>

```



### Gizmo tools (3D scene apps only)



Translate / Rotate / Scale toolbar buttons are **opt-in**. They are registered when you call `enableAllBuiltInWindows()` or explicitly before `setup()` returns:



```cpp

runtime().enableToolbarGizmoTools();  // in ofApp::setup()

```



2D path editors should **not** enable gizmo tools — use **ofxVectorKit** `registerWith()` (Select via ofxKit + Pen via ofxVectorKit) or register tools à la carte (see [toolbar-groups.md](toolbar-groups.md)).



The same gizmo tools are available from **Edit →** (Translate, Rotate, …) and keyboard shortcuts **W / E / R / X** — you do not need the Toolbar window for gizmo mode.



If you replace the default font setup, pass a short ASCII string (e.g. `"Sel"`) as the `icon` field — the button still works without vector glyphs.



## Removing an item at runtime



```cpp

ofkitty::runtime().unregisterToolbarItem("myapp.select");

```



Returns `true` if the item was found and removed.



## Toggling toolbar visibility



The Toolbar appears in **View → Windows**. Show or hide it explicitly:



```cpp

ofkitty::runtime().setWindowVisible("Toolbar", false); // hide

ofkitty::runtime().setWindowVisible("Toolbar", true);  // show

```


