#pragma once

#include "ofMain.h"

#include <functional>
#include <string>
namespace ofkitty {

// appPrefs.json fields — load/save in Runtime_preferences.cpp.
struct AppPrefs {
    bool    initialized    {false};
    int     circleRes      {22};
    int     targetFps      {60};
    bool    vsync          {true};
    bool    backgroundAuto {true};
    ofColor bgColor        {18, 18, 24, 255};
    float   lineWidth      {1.f};
    bool    smoothLighting {true};
    bool    depthTest      {false};
    int     logLevel       {1};   // 0=Verbose 1=Notice 2=Warning 3=Error 4=Fatal 5=Silent
    float   rulerScale     {1.0f};

    // Selection handle radius in screen pixels (2D bbox corner/edge dots).
    float   handleRadiusPx {4.f};

    // Width of numeric inspector fields, in digits (each vecN component is sized
    // to this; capped to the column). 0 = fill the column (legacy). Applied via
    // inspector::ComponentInspector::setNumberFieldDigits().
    int     numberFieldDigits {6};

    // ---- Scene camera navigation (ofxKit-owned ofCamera controller) ----------
    // User-tunable feel for orbit/pan/dolly/zoom. Read live by the controller in
    // Runtime_tools.cpp; edited in the Camera preferences page. Up-axis and the
    // orbit pivot/distance are app-config (set via the Runtime API), not prefs.
    bool    camInertia          {false}; ///< coast after releasing a drag
    float   camDrag             {0.9f};  ///< inertia friction (0..1, higher = longer)
    bool    camAutoDistance     {true};  ///< auto-frame the scene when no distance set
    bool    camDoubleClickReset {false}; ///< double-click empty space to reset framing
    bool    camRelativeYAxis    {false}; ///< orbit around camera-up vs world-up
    bool    camZoomToCursor     {true};  ///< scroll zooms toward the cursor (vs centre)
    float   camOrbitSensitivity {1.f};
    float   camPanSensitivity   {1.f};
    float   camZoomSensitivity  {1.f};

    // Unit shown on per-panel rulers (full-window rulers always show pixels).
    // Custom lets callers override pixPerUnit / unitLabel without touching prefs.
    enum class RulerUnit { Pixels, Millimetres, Custom };
    RulerUnit   rulerUnit       {RulerUnit::Pixels};

    // ---- MainView2D paper grid (ImGridGuides) --------------------------------
    bool  showGrid            {false};
    float gridMinorStep       {1.f};   ///< fine tier (content units, usually mm)
    float gridMajorStep       {10.f};  ///< medium tier
    float gridCoarseStep      {50.f};  ///< heavy tier
    float gridMinorZoomThresh {3.f};   ///< zoom at which the minor tier appears
    bool  gridShowCentre      {true};

    // Controls what Ctrl/Cmd+E does (configurable in Appearance preferences).
    // true  → Ctrl+E hides the entire UI: windows + menu bar + status bar.
    // false → Ctrl+E hides windows only (same as Tab).
    // Tab always hides windows only regardless of this setting.
    bool    hideAllUI      {true};

    // When true, File > Export captures the full window (menu, panels, status bar).
    // When false, raster export grabs the central canvas only; PDF is OF scene only.
    bool    includeChromeInExports {false};

    // ---- Audio device / stream format ----
    // Master volume is intentionally NOT stored here: it belongs to whatever
    // addon owns the audio graph (e.g. ofxBapp::AppSettings). Register a
    // PrefSerializer if you want it to share appPrefs.json.
    std::string audioOutputDevice  {};   ///< empty = system default
    std::string audioInputDevice   {};   ///< empty = no input
    int         audioSampleRate    {44100};
    int         audioBufferSize    {512};

    // MIDI port routing lives in ofxMidiKit (ofxKit/midiPrefs.json) — named
    // input/output slots, unlimited count. See ofxMidiKit.h.
    // Margin overlay prefs similarly live in their owning addons.
    // Addons that want fields in appPrefs.json should call
    // Runtime::registerPrefSerializer(...).
};

struct PreferencePage {
    std::string           category;    // category path, e.g. "openFrameworks"
    std::string           name;        // leaf label shown in the tree
    std::string           id;          // unique id (e.g. "ofxkit.prefs.general")
    std::function<void()> draw;        // called when the page is selected
};

struct PrefSerializer {
    std::string                        id;     // unique id (e.g. "myaddon")
    std::function<void(ofJson&)>       save;   // called inside saveAppPrefs
    std::function<void(const ofJson&)> load;   // called inside loadAppPrefs
};

} // namespace ofkitty
