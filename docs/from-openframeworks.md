# From openFrameworks to ofKitty

ofKitty is **ECS-first**: instead of keeping shapes as member variables in `ofApp`
and drawing them by hand, you create **entities** that own **components**, and the
runtime draws, inspects, selects, and serialises them for you.

This is the part people worry will be less friendly than classic openFrameworks.
It isn't. The `ecs::Entity` handle (in `ofxEnTTKit`, pulled in by `ofxKit.h`) makes
a sketch read just as plainly — you trade two member variables for two lines in
`setup()`, and in return every shape is selectable in **Scene**, editable in
**Properties**, undoable, and saveable, with **zero** extra code.

> You never *have* to use the handle. Every method is a thin pass-through to
> `entt::registry`, so raw entt (`reg.create()`, `reg.emplace<T>()`) stays valid.

---

## Mental model

| openFrameworks | ofKitty | 
|----------------|---------|
| `ofApp` member variable (`ofPath myPath;`) | an **entity** owning a component (`ecs::path_component`) |
| `myPath.draw()` in `ofApp::draw()` | the runtime draws layer contents for you |
| a `vector<Shape>` you manage | an `entt::registry` view you iterate |
| "which shape did I click?" (you track it) | `runtime().selected()` |
| ad-hoc save/load code | components serialise via the inspector/registry |
| `ofApp` *is* your scene | `runtime().registry()` *is* your scene |

The registry already exists — `runtime().registry()` (or your app-owned one, see
the README). You don't create or wire anything to start.

---

## Example A — one rectangle

**Classic openFrameworks**

```cpp
// ofApp.h
ofRectangle box {40, 40, 200, 120};

// ofApp.cpp
void ofApp::draw() {
    ofSetColor(60, 120, 220);
    ofDrawRectangle(box);
}
```

**ofKitty (ECS)**

```cpp
// ofApp.cpp — nothing to add in ofApp.h
void ofApp::setup() {
    auto& reg   = ofkitty::runtime().registry();
    auto  layer = ecs::createLayer(reg, "Sketch");

    auto box = ecs::spawn(reg, "Box");
    box.add<ecs::rectangle_component>(40.f, 40.f, 200.f, 120.f)
       .fillColor = ofColor(60, 120, 220);
    ecs::addToLayer(reg, layer, box);
}

void ofApp::draw() {
    ofkitty::drawLayerContents(ofkitty::runtime().registry());
}
```

Same length, and now `Box` shows up in the **Scene** tree and its position/size/
colour are editable live in **Properties**.

---

## Example B — a bezier path

**Classic openFrameworks**

```cpp
// ofApp.h
ofPath path;

// ofApp.cpp
void ofApp::setup() {
    path.moveTo(50, 200);
    path.bezierTo(120, 40, 260, 360, 340, 200);
    path.setStrokeColor(ofColor::white);
    path.setStrokeWidth(3);
    path.setFilled(false);
}
void ofApp::draw() { path.draw(); }
```

**ofKitty (ECS)**

```cpp
void ofApp::setup() {
    auto& reg   = ofkitty::runtime().registry();
    auto  layer = ecs::createLayer(reg, "Sketch");

    auto stroke = ecs::spawn(reg, "Curve");
    auto& pc    = stroke.add<ecs::path_component>();
    pc.path.moveTo(50, 200);
    pc.path.bezierTo(120, 40, 260, 360, 340, 200);
    pc.stroked = true;
    pc.filled  = false;
    pc.strokeColor = ofColor::white;
    pc.strokeWidth = 3;
    ecs::addToLayer(reg, layer, stroke);
}
void ofApp::draw() { ofkitty::drawLayerContents(ofkitty::runtime().registry()); }
```

The `ecs::path_component` *is* an `ofPath` plus its draw attributes — every call
you already know (`moveTo`, `bezierTo`, `arc`, …) works on `pc.path`.

> Selecting the entity shows its stroke/fill/width in **Properties** (these
> component fields are inspector-wired). **Reshaping** the curve — dragging
> anchors and bezier handles on the canvas — is sub-element-spatial editing, not
> a property, so it comes from [`ofxVectorKit`](https://github.com/ofxyz/ofxVectorKit),
> not ofxKit core. See [addon-boundaries.md](addon-boundaries.md) for the
> property-vs-spatial distinction.

---

## Example C — many things in a loop

**Classic openFrameworks**

```cpp
// ofApp.h
struct Dot { glm::vec2 pos; float r; };
std::vector<Dot> dots;

// ofApp.cpp
void ofApp::setup() {
    for (int i = 0; i < 12; ++i)
        dots.push_back({ {ofRandomWidth(), ofRandomHeight()}, ofRandom(8, 40) });
}
void ofApp::draw() {
    for (auto& d : dots) ofDrawCircle(d.pos, d.r);
}
```

**ofKitty (ECS)**

```cpp
void ofApp::setup() {
    auto& reg   = ofkitty::runtime().registry();
    auto  layer = ecs::createLayer(reg, "Dots");
    for (int i = 0; i < 12; ++i) {
        auto dot = ecs::spawn(reg, "Dot");
        dot.add<ecs::circle_component>(ofRandomWidth(), ofRandomHeight(), ofRandom(8, 40));
        ecs::addToLayer(reg, layer, dot);
    }
}
void ofApp::draw() { ofkitty::drawLayerContents(ofkitty::runtime().registry()); }
```

Need to iterate them later (animate, hit-test, count)? That's the `vector<Dot>`
loop's equivalent — an entt view:

```cpp
void ofApp::update() {
    auto& reg = ofkitty::runtime().registry();
    reg.view<ecs::circle_component>().each([](ecs::circle_component& c) {
        c.radius = 20 + 10 * sinf(ofGetElapsedTimef());
    });
}
```

---

## The `ecs::Entity` cheat-sheet

`ecs::spawn()` / `ecs::make()` return an `ecs::Entity` — a copyable
`{registry, id}` handle. It implicitly converts to `entt::entity`, so it drops
straight into any entt or ofKitty API that wants an entity.

```cpp
ecs::Entity e = ecs::spawn(reg, "Thing");   // create + named_entity

e.add<ecs::rectangle_component>(0,0,100,80); // emplace, returns T&
e.with<ecs::circle_component>(0,0,20)        // emplace, returns Entity& (chainable)
 .get<ecs::named_entity>().setName("Renamed");

e.has<ecs::rectangle_component>();           // -> bool
e.get<ecs::rectangle_component>().width = 50;// reference (throws if missing)
auto* p = e.tryGet<ecs::path_component>();   // pointer or nullptr
e.remove<ecs::circle_component>();
e.destroy();                                 // remove the entity entirely

entt::entity raw = e;                        // implicit — use with runtime().select(e)
```

| You want… | Classic OF | ofKitty |
|-----------|-----------|---------|
| a new thing | declare a member | `auto e = ecs::spawn(reg, "Name");` |
| give it data | set fields | `e.add<Component>(...)` |
| read/edit it | use the member | `e.get<Component>()` |
| draw it | call `.draw()` | put it in a layer; runtime draws it |
| select on click | track an index | `runtime().select(e)` / `runtime().selected()` |
| inspect/tweak | write ImGui code | free, via **Properties** |

---

## When to keep classic openFrameworks

The entity path is the architecture, but plain `ofApp`-member sketches still run
fine under ofKitty — they just won't appear in Scene/Properties. Good reasons to
stay classic:

- throwaway prototypes and one-off visuals
- immediate-mode HUD/overlay drawing inside `draw()`
- porting an existing sketch — wrap draws in `ofkitty::begin()` / `ofkitty::end()`
  to mirror them into the registry incrementally (see the README capture example)

Treat `ofPath`-in-`ofApp` as a **compatibility shim**: great for getting going,
but reach for an entity the moment you want the shape to be selectable, editable,
undoable, or saveable.
