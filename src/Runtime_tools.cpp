// Runtime_tools.cpp — file dialogs, viewport 2D, scene picking, gizmo.

#include "Runtime.h"
#include "ViewWindow.h"
#include "Runtime_private.h"
#include "CameraPickUtil.h"
#include "LayerDraw.h"
#include "RulerUtil.h"

#include "ofxEnTTKit_all.h"
#include "ofxImGui.h"
#include "ofxImGuizmo.h"

#include "ofxImGuiFileDialog.h"

#include "imgui.h"
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/constants.hpp>
#include "ofFileUtils.h"

#include <algorithm>
#include <cmath>
#include <cfloat>
#include <cstdlib>
#include <limits>

namespace ofkitty {
namespace {

#ifdef USE_PLACES_FEATURE
std::string envPath(const char* var)
{
    if (const char* v = std::getenv(var)) return v;
    return {};
}

void addPlaceIfMissing(const std::string& groupName,
                       const std::string& name,
                       const std::string& path)
{
    if (path.empty()) return;
    auto* grp = ImGuiFileDialog::Instance()->GetPlacesGroupPtr(groupName);
    if (!grp) return;
    for (const auto& place : grp->places) {
        if (place.path == path) return;
    }
    grp->AddPlace(name, path, true);
}

void seedDefaultFileDialogPlaces()
{
    const std::string home = [] {
#ifdef TARGET_WIN32
        std::string p = envPath("USERPROFILE");
        if (!p.empty()) return p;
#endif
        return envPath("HOME");
    }();

    if (!home.empty()) {
        addPlaceIfMissing("Bookmarks", "Home", home);
        addPlaceIfMissing("Bookmarks", "Documents", ofFilePath::join(home, "Documents"));
        addPlaceIfMissing("Bookmarks", "Downloads", ofFilePath::join(home, "Downloads"));
        addPlaceIfMissing("Bookmarks", "Desktop", ofFilePath::join(home, "Desktop"));
    }

    // ofToDataPath can throw (filesystem_error) when cwd and the data path
    // disagree on drive / drive-letter case — never let that kill the app.
    std::string dataDir;
    try {
        dataDir = ofToDataPath("", true);
    } catch (const std::exception& e) {
        ofLogWarning("Runtime") << "seedDefaultFileDialogPlaces: " << e.what();
    }
    if (!dataDir.empty())
        addPlaceIfMissing("Bookmarks", "App Data", dataDir);
}
#endif  // USE_PLACES_FEATURE

}  // namespace

void Runtime::ensureFileDialogPrefsLoaded()
{
    if (m_fileDialogPrefsLoaded) return;

    const std::string placesFile = dataPath("fileDialogPlaces.txt");
    if (ofFile::doesFileExist(placesFile))
        m_fileDialogPlacesSerialized = ofBufferFromFile(placesFile, false).getText();

    const std::string lastPathFile = dataPath("fileDialogLastPath.txt");
    if (ofFile::doesFileExist(lastPathFile))
        m_fileDialogLastPath = ofBufferFromFile(lastPathFile, false).getText();

    m_fileDialogPrefsLoaded = true;
}

void Runtime::restoreFileDialogPlaces()
{
#ifdef USE_PLACES_FEATURE
    if (!m_fileDialogPlacesSerialized.empty())
        ImGuiFileDialog::Instance()->DeserializePlaces(m_fileDialogPlacesSerialized);
    seedDefaultFileDialogPlaces();
#endif
}

void Runtime::saveFileDialogPrefs()
{
#ifdef USE_PLACES_FEATURE
    m_fileDialogPlacesSerialized = ImGuiFileDialog::Instance()->SerializePlaces();
    {
        ofBuffer buf;
        buf.set(m_fileDialogPlacesSerialized);
        ofBufferToFile(dataPath("fileDialogPlaces.txt"), buf, false);
    }
#endif
    if (!m_fileDialogLastPath.empty()) {
        ofBuffer buf;
        buf.set(m_fileDialogLastPath);
        ofBufferToFile(dataPath("fileDialogLastPath.txt"), buf, false);
    }
}

IGFD::FileDialogConfig Runtime::makeFileDialogConfig() const
{
    IGFD::FileDialogConfig cfg;
    cfg.path  = m_fileDialogLastPath.empty() ? "." : m_fileDialogLastPath;
    cfg.flags = ImGuiFileDialogFlags_Modal | ImGuiFileDialogFlags_ShowDevicesButton;
    return cfg;
}

void Runtime::openFileDialog(const std::string& key,
                             const std::string& title,
                             const std::string& filters,
                             std::function<void(const std::string& path)> onConfirm)
{
    ensureFileDialogPrefsLoaded();
    m_fileDialogCbs[key] = std::move(onConfirm);
    IGFD::FileDialogConfig cfg = makeFileDialogConfig();
    ImGuiFileDialog::Instance()->OpenDialog(key, title, filters.c_str(), cfg);
    restoreFileDialogPlaces();
}

void Runtime::saveFileDialog(const std::string& key,
                             const std::string& title,
                             const std::string& filters,
                             const std::string& defaultFileName,
                             std::function<void(const std::string& path)> onConfirm)
{
    ensureFileDialogPrefsLoaded();
    m_fileDialogCbs[key] = std::move(onConfirm);
    IGFD::FileDialogConfig cfg = makeFileDialogConfig();
    cfg.fileName = defaultFileName;
    cfg.flags |= ImGuiFileDialogFlags_ConfirmOverwrite;
    ImGuiFileDialog::Instance()->OpenDialog(key, title, filters.c_str(), cfg);
    restoreFileDialogPlaces();
}

void Runtime::processFileDialogs()
{
    const ImVec2 minSz(720.f * m_uiScale, 420.f * m_uiScale);
    const ImVec2 maxSz(FLT_MAX, FLT_MAX);

    for (auto it = m_fileDialogCbs.begin(); it != m_fileDialogCbs.end();) {
        const std::string& key = it->first;
        if (ImGuiFileDialog::Instance()->Display(key, ImGuiWindowFlags_NoCollapse, minSz, maxSz)) {
            if (ImGuiFileDialog::Instance()->IsOk() && it->second) {
                const std::string path = ImGuiFileDialog::Instance()->GetFilePathName();
                it->second(path);
                if (!path.empty()) {
                    m_fileDialogLastPath = ofFilePath::getEnclosingDirectory(path, false);
                    if (m_fileDialogLastPath.empty())
                        m_fileDialogLastPath = path;
                }
            }
            saveFileDialogPrefs();
            ImGuiFileDialog::Instance()->Close();
            it = m_fileDialogCbs.erase(it);
        } else {
            ++it;
        }
    }
}

void Runtime::setSceneCamera(ofCamera* cam)
{
    m_sceneCamera = cam;
    // Re-derive the orbit target/home framing for the new camera on the next
    // frame (we need a valid viewport rect to auto-frame).
    m_camFramed      = false;
    m_camDistanceSet = false;
    m_camGesture     = 0;
    m_camApplyInertia = false;
}

void Runtime::clearSceneCamera()
{
    setSceneCamera(nullptr);
}

bool Runtime::isSceneHovered() const
{
    return m_sceneViewport.isHovered() && !isGizmoActive();
}

// ---------------------------------------------------------------------------
// Scene camera controller (ofCamera + ImGui input; ofEasyCam-parity)
// ---------------------------------------------------------------------------

void Runtime::setSceneCameraTarget(const glm::vec3& target)
{
    m_camTarget = target;
    if (m_sceneCamera)
        m_sceneCamera->lookAt(m_camTarget, m_camUpAxis);
}

float Runtime::sceneCameraDistance() const
{
    if (!m_sceneCamera)
        return 0.f;
    return glm::distance(m_camTarget, m_sceneCamera->getGlobalPosition());
}

void Runtime::setSceneCameraDistance(float distance)
{
    if (!m_sceneCamera || distance <= 0.f)
        return;
    // Position the camera at `distance` along its current view (+Z) from target.
    m_sceneCamera->setPosition(m_camTarget + distance * m_sceneCamera->getZAxis());
    m_sceneCamera->lookAt(m_camTarget, m_camUpAxis);
    m_camDistanceSet = true;
    // Refresh the home framing so reset() returns here.
    m_camHomePos    = m_sceneCamera->getGlobalPosition();
    m_camHomeOrient = m_sceneCamera->getGlobalOrientation();
    m_camHomeTarget = m_camTarget;
}

void Runtime::resetSceneCamera()
{
    if (!m_sceneCamera)
        return;
    m_sceneCamera->setPosition(m_camHomePos);
    m_sceneCamera->setOrientation(m_camHomeOrient);
    m_camTarget       = m_camHomeTarget;
    m_camGesture      = 0;
    m_camApplyInertia = false;
    m_camRotVel = m_camMoveVel = glm::vec3(0.f);
}

void Runtime::initSceneCameraFraming(const ofRectangle& area)
{
    if (m_camFramed || !m_sceneCamera)
        return;

    // Auto-distance: if the app didn't set a distance, frame so the scene fits
    // (mirrors ofEasyCam's image-plane distance default).
    if (!m_camDistanceSet && m_prefs.camAutoDistance && area.width > 0.f && area.height > 0.f) {
        const float d = m_sceneCamera->getImagePlaneDistance(area);
        if (d > 0.f)
            m_sceneCamera->setPosition(m_camTarget + d * m_sceneCamera->getZAxis());
        m_sceneCamera->lookAt(m_camTarget, m_camUpAxis);
    }

    m_camHomePos    = m_sceneCamera->getGlobalPosition();
    m_camHomeOrient = m_sceneCamera->getGlobalOrientation();
    m_camHomeTarget = m_camTarget;
    m_camFramed     = true;
}

void Runtime::beginCameraGesture(int gesture, int button, const glm::vec2& mouse, const ofRectangle& area)
{
    m_camGesture       = gesture;
    m_camGestureButton = button;
    m_camPressMouse  = mouse;
    m_camPrevMouse   = mouse;
    m_camPressAxisX  = m_sceneCamera->getXAxis();
    m_camPressAxisY  = m_sceneCamera->getYAxis();
    m_camPressAxisZ  = m_sceneCamera->getZAxis();
    m_camPressPos    = m_sceneCamera->getGlobalPosition();
    m_camPressOrient = m_sceneCamera->getGlobalOrientation();
    m_camPressTarget = m_camTarget;
    m_camApplyInertia = false;
    m_camRotVel = m_camMoveVel = glm::vec3(0.f);

    if (gesture == 1) { // orbit: inside/outside arcball decided at press
        const glm::vec2 c(area.getCenter().x, area.getCenter().y);
        m_camInsideArcball =
            glm::length(mouse - c) < std::min(area.width * 0.5f, area.height * 0.5f);
    }
}

void Runtime::orbitSceneCamera(const glm::vec2& mouseNow, const ofRectangle& area)
{
    if (!m_sceneCamera)
        return;
    const int   vFlip   = m_sceneCamera->isVFlipped() ? -1 : 1;
    const float minSide = std::min(area.width, area.height);
    if (minSide <= 0.f)
        return;

    // Absolute rotation from the press snapshot (ofEasyCam updateRotation).
    const glm::vec3 up = m_prefs.camRelativeYAxis ? m_camPressAxisY : m_camUpAxis;
    const float orbitSens = m_prefs.camOrbitSensitivity;
    glm::vec3 rot(0.f);
    if (m_camInsideArcball) {
        const glm::vec2 vel = mouseNow - m_camPressMouse;
        rot.x = vFlip * -vel.y * orbitSens * glm::pi<float>() / minSide;
        rot.y =        -vel.x * orbitSens * glm::pi<float>() / minSide;
    } else {
        const glm::vec2 c(area.getCenter().x, area.getCenter().y);
        const glm::vec2 a = mouseNow - c;
        const glm::vec2 b = m_camPressMouse - c;
        if (glm::length(a) > 1e-4f && glm::length(b) > 1e-4f) {
            // Signed angle from a to b (matches glm::orientedAngle) without the
            // GLM_GTX experimental header.
            const float ang = std::atan2(a.x * b.y - a.y * b.x,
                                         a.x * b.x + a.y * b.y);
            rot.z = orbitSens * -vFlip * ang;
        }
    }

    const glm::quat curRot =
        glm::angleAxis(rot.z, m_camPressAxisZ)
      * glm::angleAxis(rot.y, up)
      * glm::angleAxis(rot.x, m_camPressAxisX);

    m_sceneCamera->setOrientation(curRot * m_camPressOrient);
    m_sceneCamera->setPosition(curRot * (m_camPressPos - m_camPressTarget) + m_camPressTarget);

    // Inertia uses the per-frame angular velocity (not the total from press),
    // so it carries the throw at release instead of snapping back to the press.
    const glm::vec2 frameVel = mouseNow - m_camPrevMouse;
    m_camRotVel.x = vFlip * -frameVel.y * orbitSens * glm::pi<float>() / minSide;
    m_camRotVel.y =        -frameVel.x * orbitSens * glm::pi<float>() / minSide;
    m_camRotVel.z = 0.f;
}

void Runtime::panSceneCamera(const glm::vec2& delta, const ofRectangle& area)
{
    if (!m_sceneCamera || area.width <= 0.f || area.height <= 0.f)
        return;
    const int   vFlip = m_sceneCamera->isVFlipped() ? -1 : 1;
    const float dist  = sceneCameraDistance() + std::numeric_limits<float>::epsilon();
    const float panSens = m_prefs.camPanSensitivity;
    const float tx = -delta.x * panSens * 0.5f * dist / area.width;
    const float ty = vFlip * delta.y * panSens * 0.5f * dist / area.height;

    // Move target and camera together so the view pans and orbit stays centered.
    const glm::vec3 move = m_sceneCamera->getXAxis() * tx + m_sceneCamera->getYAxis() * ty;
    m_camTarget += move;
    m_sceneCamera->move(move);
    m_camMoveVel = glm::vec3(tx, ty, 0.f);
}

void Runtime::dollySceneCamera(float amount, const ofRectangle& area)
{
    if (!m_sceneCamera)
        return;
    // amount is a signed scroll/pixel delta; scale by distance so it feels even.
    const float dist = sceneCameraDistance() + std::numeric_limits<float>::epsilon();
    const glm::vec3 newPos = m_sceneCamera->getGlobalPosition()
                           + m_sceneCamera->getZAxis() * (amount * dist);
    // Don't let the camera cross through the target.
    if (glm::distance(m_camTarget, newPos) > 1e-2f)
        m_sceneCamera->setPosition(newPos);
    m_camMoveVel = glm::vec3(0.f, 0.f, amount);
}

void Runtime::zoomSceneCamera(float amount, const glm::vec2& mouse, const ofRectangle& area)
{
    if (!m_sceneCamera)
        return;

    const float dist    = std::max(sceneCameraDistance(), 1e-3f);
    const float scale   = glm::clamp(1.f + amount, 0.05f, 20.f);
    const float newDist = std::max(dist * scale, 1e-2f);

    // Zoom toward the world point under the cursor (vs. the orbit centre). We
    // move the target onto the line P→target scaled by newDist/dist; because the
    // camera then sits at target - forward*newDist, the cursor point stays put on
    // screen while the camera still looks at the (shifted) target — so a later
    // orbit pivots around what you zoomed into. See the derivation in tools.md.
    glm::vec3 P = m_camTarget;
    if (m_prefs.camZoomToCursor && area.width > 0.f && area.height > 0.f) {
        glm::vec3 o, r;
        ofkitty::cameraScreenToWorldRay(*m_sceneCamera, mouse, area, o, r);
        const glm::vec3 fwd   = -m_sceneCamera->getZAxis();          // toward the scene
        const float     denom = glm::dot(r, fwd);
        if (std::abs(denom) > 1e-5f) {
            const float t = glm::dot(m_camTarget - o, fwd) / denom;  // ray ∩ focal plane
            if (t > 0.f)
                P = o + r * t;
        }
    }

    const float g = newDist / dist;
    m_camTarget   = P + (m_camTarget - P) * g;
    m_sceneCamera->setPosition(m_camTarget + m_sceneCamera->getZAxis() * newDist);
}

void Runtime::applySceneCameraInertia(const ofRectangle& area)
{
    if (!m_prefs.camInertia || !m_camApplyInertia || !m_sceneCamera)
        return;

    static const float kMin = 1e-5f;
    bool alive = false;

    // Orbit inertia (incremental around the live axes/target).
    m_camRotVel *= m_prefs.camDrag;
    if (std::abs(m_camRotVel.x) > kMin || std::abs(m_camRotVel.y) > kMin
        || std::abs(m_camRotVel.z) > kMin) {
        const glm::vec3 up = m_prefs.camRelativeYAxis ? m_sceneCamera->getYAxis() : m_camUpAxis;
        const glm::quat r =
            glm::angleAxis(m_camRotVel.z, m_sceneCamera->getZAxis())
          * glm::angleAxis(m_camRotVel.y, up)
          * glm::angleAxis(m_camRotVel.x, m_sceneCamera->getXAxis());
        m_sceneCamera->setOrientation(r * m_sceneCamera->getGlobalOrientation());
        m_sceneCamera->setPosition(
            r * (m_sceneCamera->getGlobalPosition() - m_camTarget) + m_camTarget);
        alive = true;
    } else {
        m_camRotVel = glm::vec3(0.f);
    }

    // Pan inertia.
    m_camMoveVel *= m_prefs.camDrag;
    if (std::abs(m_camMoveVel.x) > kMin || std::abs(m_camMoveVel.y) > kMin) {
        const glm::vec3 move = m_sceneCamera->getXAxis() * m_camMoveVel.x
                             + m_sceneCamera->getYAxis() * m_camMoveVel.y;
        m_camTarget += move;
        m_sceneCamera->move(move);
        alive = true;
    }

    if (!alive)
        m_camApplyInertia = false;
}

void Runtime::handleSceneCameraInput(const ofRectangle& area, bool hovered)
{
    if (!m_sceneCamera)
        return;

    ImGuiIO& io = ImGui::GetIO();

    // Camera tool (or Spacebar-hold) lets a plain left-drag navigate: orbit, or
    // pan when Shift is held (so trackpad / no-middle-button users can pan too).
    const bool spaceHeld = ImGui::IsKeyDown(ImGuiKey_Space) && !io.WantTextInput;
    const bool camNav    = cameraToolActive() || spaceHeld;

    // Continue an in-progress gesture until ITS button releases, even if the
    // cursor wanders over a panel (so an orbit/pan doesn't snap to a halt).
    if (m_camGesture != 0) {
        const glm::vec2 mouse(io.MousePos.x, io.MousePos.y);
        if (m_camGestureButton >= 0 && ImGui::IsMouseDown(m_camGestureButton)) {
            const glm::vec2 delta = mouse - m_camPrevMouse;
            if (m_camGesture == 1)
                orbitSceneCamera(mouse, area);
            else if (m_camGesture == 2)
                panSceneCamera(delta, area);
            else if (m_camGesture == 3)
                dollySceneCamera(delta.y * m_prefs.camZoomSensitivity * 0.005f, area);
            m_camPrevMouse = mouse;
            return;
        }
        // Released: hand off to inertia if enabled.
        m_camGesture       = 0;
        m_camGestureButton = -1;
        if (m_prefs.camInertia)
            m_camApplyInertia = true;
    }

    // Idle inertia.
    if (m_camApplyInertia) {
        applySceneCameraInertia(area);
        return;
    }

    const glm::vec2 mouse(io.MousePos.x, io.MousePos.y);

    // Scroll: zoom toward the cursor (or centre, per preference). The wheel is read
    // from m_pendingSceneScroll (captured before ImGui::EndFrame zeroes io.MouseWheel,
    // since this handler runs after the frame). Only an active gizmo *drag* blocks
    // it — merely hovering the gizmo (which sits on the selection, right where you
    // naturally scroll) must not eat the wheel.
    const float wheel    = m_pendingSceneScroll;
    m_pendingSceneScroll = 0.f;
    if (wheel != 0.f && m_sceneViewport.isHovered() && !ImGuizmo::IsUsing())
        zoomSceneCamera(-wheel * 0.08f * m_prefs.camZoomSensitivity, mouse, area);

    if (!hovered)
        return;

    // Double-click reset (opt-in).
    if (m_prefs.camDoubleClickReset
        && ImGui::IsMouseReleased(ImGuiMouseButton_Left)
        && detail::isClickWithoutDrag())
    {
        const float now = static_cast<float>(ImGui::GetTime());
        if (m_camLastClickTime > 0.f && (now - m_camLastClickTime) < 0.25f) {
            resetSceneCamera();
            m_camLastClickTime = -1.f;
        } else {
            m_camLastClickTime = now;
        }
    }

    const bool leftDrag  = ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.f);
    const bool midDrag   = ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 2.f);
    const bool rightDrag = ImGui::IsMouseDragging(ImGuiMouseButton_Right, 2.f);

    // Plain left-drag navigates only when the Camera tool / Spacebar is active, or
    // Alt is held (Maya-style). Shift turns the orbit into a pan (truck).
    int leftGesture = 0;   // 0 none, 1 orbit, 2 pan
    if (leftDrag && !m_view3dMarqueeActive && (camNav || io.KeyAlt))
        leftGesture = io.KeyShift ? 2 : 1;

    if (leftGesture == 1)      beginCameraGesture(1, ImGuiMouseButton_Left,   mouse, area);
    else if (leftGesture == 2) beginCameraGesture(2, ImGuiMouseButton_Left,   mouse, area);
    else if (midDrag)          beginCameraGesture(2, ImGuiMouseButton_Middle, mouse, area);
    else if (rightDrag)        beginCameraGesture(3, ImGuiMouseButton_Right,  mouse, area);
}

void Runtime::handleSceneSelectionInput(const ofRectangle& area, bool hovered)
{
    if (!m_editMode || !m_sceneCamera)
        return;
    // Only the built-in Select / Direct Select tools own scene selection input.
    if (!(selectToolActive() || directSelectToolActive())) {
        m_view3dMarqueeActive = false;
        return;
    }

    ImGuiIO& io = ImGui::GetIO();
    const bool spaceHeld = ImGui::IsKeyDown(ImGuiKey_Space) && !io.WantTextInput;
    // Alt / Camera tool / Spacebar means the left button drives the camera.
    if (io.KeyAlt || cameraToolActive() || spaceHeld || m_camGesture != 0) {
        m_view3dMarqueeActive = false;
        return;
    }

    const glm::vec2 mouse(io.MousePos.x, io.MousePos.y);

    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        m_view3dMarqueeActive = true;
        m_view3dMarqueeStart  = mouse;
        m_view3dMarqueeCur    = mouse;
    }
    if (m_view3dMarqueeActive && ImGui::IsMouseDown(ImGuiMouseButton_Left))
        m_view3dMarqueeCur = mouse;

    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        const bool wasMarquee = m_view3dMarqueeActive;
        m_view3dMarqueeActive = false;
        if (!wasMarquee)
            return;

        const glm::vec2 a = m_view3dMarqueeStart;
        const glm::vec2 b = m_view3dMarqueeCur;
        const ofRectangle rect(std::min(a.x, b.x), std::min(a.y, b.y),
                               std::abs(b.x - a.x), std::abs(b.y - a.y));
        const bool dragged = (rect.width > 3.f || rect.height > 3.f);

        if (dragged) {
            // Direct Select box-selects mesh vertices of the selected mesh;
            // otherwise box-select whole objects.
            if (directSelectToolActive()
                && m_selected != entt::null && registry().valid(m_selected)
                && registry().all_of<ecs::mesh_component>(m_selected)) {
                selectMeshVerticesInScreenRect3D(rect, area, io.KeyShift);
            } else {
                selectInScreenRect3D(rect, area, io.KeyShift);
            }
        } else {
            // Plain click (no drag): single pick (vertex first in Direct Select).
            if (directSelectToolActive()) {
                if (!pickMeshVertexAtScreen(*m_sceneCamera, mouse, area, 12.f, io.KeyShift)
                    && !io.KeyShift)
                    pickAtScreen(*m_sceneCamera, mouse, area);
            } else {
                pickAtScreen(*m_sceneCamera, mouse, area);
            }
        }
    }
}

// --- 3D rectangle selection ------------------------------------------------

void Runtime::selectInScreenRect3D(const ofRectangle& screenRect,
                                   const ofRectangle& viewport, bool additive)
{
    if (!m_editMode || !m_sceneCamera)
        return;
    const std::vector<entt::entity> hits =
        ofkitty::selectEntitiesInScreenRect(registry(), *m_sceneCamera, viewport, screenRect);
    if (!additive)
        clearSelection();
    for (const entt::entity e : hits)
        selectAdd(e);
}

void Runtime::selectMeshVerticesInScreenRect3D(const ofRectangle& screenRect,
                                               const ofRectangle& viewport, bool additive)
{
    if (!m_editMode || !m_sceneCamera)
        return;
    if (m_selected == entt::null || !registry().valid(m_selected))
        return;
    auto* mc = registry().try_get<ecs::mesh_component>(m_selected);
    if (!mc || !ecs::hasSpatialTransform(registry(), m_selected))
        return;

    std::vector<int> idx;
    ecs::meshVerticesInScreenRect(mc->m_mesh,
                                  ecs::entityWorldMatrix(registry(), m_selected),
                                  *m_sceneCamera, viewport, screenRect, idx);
    if (idx.empty()) {
        if (!additive)
            clearSubSelection();
        return;
    }
    if (!additive || m_subSel.entity != m_selected
        || m_subSel.kind != SubElementKind::Vertex)
    {
        m_subSel.entity  = m_selected;
        m_subSel.kind    = SubElementKind::Vertex;
        m_subSel.indices = idx;
        m_subSel.primary = idx.front();
    } else {
        for (int i : idx)
            if (std::find(m_subSel.indices.begin(), m_subSel.indices.end(), i)
                == m_subSel.indices.end())
                m_subSel.indices.push_back(i);
        m_subSel.primary = idx.front();
    }
}

Runtime::GizmoTarget Runtime::currentGizmoTarget() const
{
    if (m_selected == entt::null || !registry().valid(m_selected))
        return GizmoTarget::None;
    if (cameraToolActive())   // Camera tool is navigation-only
        return GizmoTarget::None;
    if (directSelectToolActive()) {
        const bool vtx = !m_subSel.empty()
            && m_subSel.kind == SubElementKind::Vertex
            && m_subSel.entity == m_selected;
        return vtx ? GizmoTarget::Vertex : GizmoTarget::None;
    }
    return GizmoTarget::Object;
}

void Runtime::setPropertiesSupplement(std::function<void()> draw)
{
    m_propertiesSupplement = std::move(draw);
}

void Runtime::clearPropertiesSupplement()
{
    m_propertiesSupplement = nullptr;
}

void Runtime::setOnEntityInspectorChanged(std::function<void(entt::entity)> cb)
{
    m_onEntityInspectorChanged = std::move(cb);
}

void Runtime::clearOnEntityInspectorChanged()
{
    m_onEntityInspectorChanged = nullptr;
}

void Runtime::setEntityTreeLabelResolver(EntityTreeLabelFn fn)
{
    m_entityTreeLabelResolver = std::move(fn);
}

void Runtime::clearEntityTreeLabelResolver()
{
    m_entityTreeLabelResolver = nullptr;
}

std::string Runtime::entityTreeLabel(entt::registry& reg, entt::entity e) const
{
    if (m_entityTreeLabelResolver)
        return m_entityTreeLabelResolver(reg, e);
    return {};
}

void Runtime::pickAtScreen(const ofCamera& cam, glm::vec2 screenPx, const ofRectangle& viewport)
{
    if (!m_editMode)
        return;

    const entt::entity hit =
        ofkitty::pickSelectableEntity(registry(), cam, screenPx, viewport);
    select(hit);
}

void Runtime::pickAtScreen2D(glm::vec2 contentPoint, float tol, bool additive)
{
    if (!m_editMode)
        return;

    const entt::entity hit = ofkitty::pickEntity2D(registry(), contentPoint, tol);

    if (additive) {
        if (hit != entt::null)
            selectToggle(hit);
        return;
    }

    // Plain click: select the hit, or clear when clicking empty canvas.
    select(hit);
}

void Runtime::selectInRect2D(const ofRectangle& contentRect, bool additive)
{
    if (!m_editMode)
        return;

    const std::vector<entt::entity> hits =
        ofkitty::pickEntitiesInRect2D(registry(), contentRect);

    if (!additive)
        clearSelection();
    for (const entt::entity e : hits)
        selectAdd(e);
}

void Runtime::manipulateVertexGizmo(const ofCamera& cam,
                                    const ofRectangle& sceneRect,
                                    GizmoOperation gizmoOp,
                                    GizmoMode gizmoMode,
                                    const float* view,
                                    const float* proj)
{
    if (m_subSel.empty() || m_subSel.kind != SubElementKind::Vertex
        || m_subSel.entity != m_selected)
        return;

    auto* mc = registry().try_get<ecs::mesh_component>(m_selected);
    if (!mc || !ecs::hasSpatialTransform(registry(), m_selected))
        return;

    const int vtxCount = mc->m_mesh.getNumVertices();

    // Validate that every selected index is in range.
    for (int i : m_subSel.indices)
        if (i < 0 || i >= vtxCount) return;

    const bool wasUsing = m_gizmoWasUsing;
    const bool usingNow = ImGuizmo::IsUsing();

    const glm::mat4 world    = ecs::entityWorldMatrix(registry(), m_selected);
    const glm::mat4 invWorld = glm::inverse(world);

    // World-space centroid of the current selection (recomputed every frame so
    // the gizmo stays glued to the points even before a drag begins).
    glm::vec3 centroid(0.f);
    for (int i : m_subSel.indices)
        centroid += glm::vec3(world * glm::vec4(mc->m_mesh.getVertex(i), 1.f));
    centroid /= static_cast<float>(m_subSel.indices.size());

    // ── Drag start: snapshot local positions (undo) + world positions (math) ──
    if (usingNow && !wasUsing) {
        m_gizmoVertexUndoBefore.clear();
        m_gizmoSavedWorldPos.clear();
        for (int i : m_subSel.indices) {
            m_gizmoVertexUndoBefore.push_back(mc->m_mesh.getVertex(i));
            m_gizmoSavedWorldPos.push_back(
                glm::vec3(world * glm::vec4(mc->m_mesh.getVertex(i), 1.f)));
        }
        m_gizmoInitialCentroid = centroid;
        // Place gizmo at centroid with identity rotation / unit scale.
        m_gizmoCurrentMatrix   = glm::translate(glm::mat4(1.f), centroid);
    } else if (!usingNow) {
        // Idle: keep the gizmo at the live centroid (identity rotation/scale).
        m_gizmoCurrentMatrix = glm::translate(glm::mat4(1.f), centroid);
    }

    // ── Map GizmoOperation → ImGuizmo::OPERATION ──────────────────────────────
    const ImGuizmo::OPERATION igOp = [&]() -> ImGuizmo::OPERATION {
        switch (gizmoOp) {
            case GizmoOperation::Rotate:    return ImGuizmo::ROTATE;
            case GizmoOperation::Scale:     return ImGuizmo::SCALE;
            case GizmoOperation::Universal: return ImGuizmo::UNIVERSAL;
            default:                        return ImGuizmo::TRANSLATE;
        }
    }();
    const ImGuizmo::MODE igMode =
        (gizmoMode == GizmoMode::Local) ? ImGuizmo::LOCAL : ImGuizmo::WORLD;

    // ── Feed accumulated matrix into ImGuizmo ─────────────────────────────────
    // ImGuizmo modifies m_gizmoCurrentMatrix in-place each frame, accumulating
    // the full transform (T * R * S) relative to the initial centroid position.
    if (view && proj) {
        ImGuizmo::SetRect(sceneRect.x, sceneRect.y, sceneRect.width, sceneRect.height);
        ImGuizmo::SetOrthographic(cam.getOrtho());
        ImGuizmo::Manipulate(view, proj, igOp, igMode,
                             glm::value_ptr(m_gizmoCurrentMatrix));
    } else {
        ImGuizmo::Manipulate(cam, m_gizmoCurrentMatrix, igOp, igMode, &sceneRect);
    }

    // ── Rebuild vertex positions from saved world positions each frame ─────────
    // Using saved positions avoids floating-point accumulation errors that occur
    // when applying incremental deltas repeatedly (especially for rotate/scale).
    //
    // Formula: newWorld[i] = newCentroid + newBasis * (savedWorld[i] - initCentroid)
    //
    // Where:
    //   newCentroid = vec3(m_gizmoCurrentMatrix[3])       (translation column)
    //   newBasis    = mat3(m_gizmoCurrentMatrix)           (rotation × scale block)
    //
    // Works for all operations:
    //   Translate: newBasis = I  → newWorld = savedWorld + (newCentroid - initCentroid)
    //   Rotate:    newCentroid = initCentroid → rotation about centroid
    //   Scale:     newCentroid = initCentroid → scale about centroid
    //   Universal: combined correctly
    if (usingNow && !m_gizmoSavedWorldPos.empty()) {
        const glm::vec3 newCentroid = glm::vec3(m_gizmoCurrentMatrix[3]);
        const glm::mat3 newBasis    = glm::mat3(m_gizmoCurrentMatrix);

        for (size_t k = 0; k < m_subSel.indices.size(); ++k) {
            const int i = m_subSel.indices[k];
            if (i < 0 || i >= vtxCount) continue;

            const glm::vec3 relToInit = m_gizmoSavedWorldPos[k] - m_gizmoInitialCentroid;
            const glm::vec3 newWorld  = newCentroid + newBasis * relToInit;
            mc->m_mesh.setVertex(i, glm::vec3(invWorld * glm::vec4(newWorld, 1.f)));
        }
    }

    if (wasUsing && !usingNow)
        finishVertexGizmoDrag();

    m_gizmoWasUsing = usingNow;
}

void Runtime::finishVertexGizmoDrag()
{
    // Clear transient drag-time state regardless of outcome.
    m_gizmoSavedWorldPos.clear();
    m_gizmoCurrentMatrix = glm::mat4(1.f);

    if (m_gizmoVertexUndoBefore.empty())
        return;

    auto* mc = registry().try_get<ecs::mesh_component>(m_selected);
    if (!mc) {
        m_gizmoVertexUndoBefore.clear();
        return;
    }

    struct Snap {
        entt::entity           entity;
        std::vector<int>       indices;
        std::vector<glm::vec3> positions;
    };

    Snap before;
    before.entity   = m_selected;
    before.indices  = m_subSel.indices;
    before.positions = m_gizmoVertexUndoBefore;

    Snap after = before;
    after.positions.clear();
    for (int i : after.indices) {
        if (i >= 0 && i < mc->m_mesh.getNumVertices())
            after.positions.push_back(mc->m_mesh.getVertex(i));
    }

    m_gizmoVertexUndoBefore.clear();

    if (before.positions.size() != after.positions.size()
        || before.positions == after.positions)
        return;

    m_undo.pushSnapshot(
        "Move vertices",
        before,
        after,
        [this](const Snap& snap) {
            if (!registry().valid(snap.entity)
                || !registry().all_of<ecs::mesh_component>(snap.entity))
                return;
            auto& mesh = registry().get<ecs::mesh_component>(snap.entity).m_mesh;
            for (size_t k = 0; k < snap.indices.size() && k < snap.positions.size(); ++k) {
                const int vi = snap.indices[k];
                if (vi >= 0 && vi < mesh.getNumVertices())
                    mesh.setVertex(vi, snap.positions[k]);
            }
        });
}

void Runtime::drawGizmoOverlay()
{
    if (!m_sceneCamera)
        return;
    if (m_selected == entt::null || !registry().valid(m_selected))
        return;
    if (!ecs::hasSpatialTransform(registry(), m_selected))
        return;

    const ImGuiViewport* vp = ImGui::GetMainViewport();

    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::SetNextWindowBgAlpha(0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    constexpr ImGuiWindowFlags kOverlayFlags =
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize
        | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse
        | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings
        | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNav
        | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoBringToFrontOnFocus;
    ImGui::Begin("##gizmo_scene_overlay", nullptr, kOverlayFlags);
    ImGui::PopStyleVar(2);

    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    ImGui::PushID(1);
    // Distinct ImGuizmo ID so this main-view gizmo doesn't share editing state
    // with a Scene View panel's gizmo for the same entity (ImGui::PushID does
    // NOT scope ImGuizmo; without this the two gizmos fight and the object jumps).
    ImGuizmo::PushID("ofxkit.gizmo.mainview");
    const ofRectangle sceneRect(vp->Pos.x, vp->Pos.y, vp->Size.x, vp->Size.y);

    auto toIGOp = [](GizmoOperation op) -> ImGuizmo::OPERATION {
        switch (op) {
            case GizmoOperation::Rotate:
                return ImGuizmo::ROTATE;
            case GizmoOperation::Scale:
                return ImGuizmo::SCALE;
            case GizmoOperation::Universal:
                return ImGuizmo::UNIVERSAL;
            default:
                return ImGuizmo::TRANSLATE;
        }
    };
    auto toIGMode = [](GizmoMode m) -> ImGuizmo::MODE {
        return m == GizmoMode::Local ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
    };

    const auto igOp   = toIGOp(m_gizmoOp);
    const auto igMode = toIGMode(m_gizmoMode);

    // One mode at a time: object transform (Select), mesh vertices (Direct
    // Select + matching vertex sub-selection), or nothing (Camera tool / mismatch).
    const GizmoTarget tgt = currentGizmoTarget();
    if (tgt == GizmoTarget::Vertex) {
        manipulateVertexGizmo(*m_sceneCamera, sceneRect, m_gizmoOp, m_gizmoMode);
    } else if (tgt == GizmoTarget::Object) {
        auto& reg = registry();
        ecs::ensureSpatialComponents(reg, m_selected);
        glm::mat4 matrix = ecs::entityWorldMatrix(reg, m_selected);
        if (ImGuizmo::Manipulate(*m_sceneCamera,
                                 matrix,
                                 igOp,
                                 igMode,
                                 &sceneRect)) {
            ecs::applyWorldMatrixToLocalTransform(reg, m_selected, matrix);
            ecs::TransformSystem::update(reg);
        }
        m_gizmoWasUsing = ImGuizmo::IsUsing();
    }

    ImGuizmo::PopID();
    ImGui::PopID();
    ImGui::End();
}

bool Runtime::isGizmoActive() const
{
    return ImGuizmo::IsOver() || ImGuizmo::IsUsing();
}

void Runtime::drawGizmoInViewport(ViewportInstance& vp, const ofRectangle& imgScreenRect)
{
    if (m_selected == entt::null || !registry().valid(m_selected))
        return;
    if (!ecs::hasSpatialTransform(registry(), m_selected))
        return;

    auto toIGOp = [](GizmoOperation op) -> ImGuizmo::OPERATION {
        switch (op) {
            case GizmoOperation::Rotate:
                return ImGuizmo::ROTATE;
            case GizmoOperation::Scale:
                return ImGuizmo::SCALE;
            case GizmoOperation::Universal:
                return ImGuizmo::UNIVERSAL;
            default:
                return ImGuizmo::TRANSLATE;
        }
    };
    auto toIGMode = [](GizmoMode m) -> ImGuizmo::MODE {
        return m == GizmoMode::Local ? ImGuizmo::LOCAL : ImGuizmo::WORLD;
    };

    ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
    ImGui::PushID(static_cast<int>(
        1000 + (reinterpret_cast<uintptr_t>(&vp) & 0x0fffffff)));
    // Per-viewport ImGuizmo ID (distinct from the main view and other panels) so
    // each Scene View has its own gizmo editing state instead of sharing one.
    ImGuizmo::PushID(static_cast<const void*>(&vp));

    ImGuizmo::SetAlternativeWindow(ImGui::GetCurrentWindow());
    ImGuizmo::SetRect(imgScreenRect.x,
                      imgScreenRect.y,
                      imgScreenRect.width,
                      imgScreenRect.height);
    ImGuizmo::SetOrthographic(vp.cam.getOrtho());

    auto& reg = registry();
    ecs::ensureSpatialComponents(reg, m_selected);
    glm::mat4 matrix = ecs::entityWorldMatrix(reg, m_selected);
    const auto igOp   = toIGOp(m_gizmoOp);
    const auto igMode = toIGMode(m_gizmoMode);

    const GizmoTarget tgt = currentGizmoTarget();
    if (tgt == GizmoTarget::Vertex) {
        manipulateVertexGizmo(vp.cam,
                              imgScreenRect,
                              m_gizmoOp,
                              m_gizmoMode,
                              glm::value_ptr(vp.gizmoView),
                              glm::value_ptr(vp.gizmoProj));
    } else if (tgt == GizmoTarget::Object) {
        if (ImGuizmo::Manipulate(glm::value_ptr(vp.gizmoView),
                                 glm::value_ptr(vp.gizmoProj),
                                 igOp,
                                 igMode,
                                 glm::value_ptr(matrix))) {
            ecs::applyWorldMatrixToLocalTransform(reg, m_selected, matrix);
            ecs::TransformSystem::update(reg);
        }
        m_gizmoWasUsing = ImGuizmo::IsUsing();
    }
    ImGuizmo::SetAlternativeWindow(nullptr);
    ImGuizmo::PopID();
    ImGui::PopID();
}

void Runtime::setViewportRenderer(ViewportRenderer fn)
{
    m_viewportRenderer = std::move(fn);
}

void Runtime::clearViewportRenderer()
{
    m_viewportRenderer = nullptr;
}

Runtime::ViewportInstance* Runtime::addViewportWindow(std::string title)
{
    if (title.empty()) {
        title = "Scene View";
        int n = 2;
        while (std::any_of(m_viewportInstances.begin(),
                           m_viewportInstances.end(),
                           [&](const std::unique_ptr<ViewportInstance>& p) {
                               return p->title == title;
                           })) {
            title = "Scene View " + std::to_string(n++);
        }
    }

    for (auto& inst : m_viewportInstances) {
        if (inst->title == title) {
            ofLogWarning("ofxKit") << "addViewportWindow: title '" << title
                                   << "' already exists; returning existing instance.";
            return inst.get();
        }
    }

    auto& inst = m_viewportInstances.emplace_back(std::make_unique<ViewportInstance>());
    inst->title  = title;
    ViewportInstance* raw = inst.get();

    registerWindow(makeViewWindow(
        title,
        [this, raw](bool& vis) { drawViewportWindow(*raw, vis); }));

    return raw;
}

Runtime::ViewportInstance* Runtime::addViewportWindow2D(
    std::string title, glm::vec2 contentSize, std::string contentUnit, bool editModeOnly)
{
    auto* vp = addViewportWindow(std::move(title));
    if (vp) {
        vp->mode         = ViewportInstance::Mode::Ortho2D;
        vp->view2D.contentSize = contentSize;
        vp->contentUnit  = std::move(contentUnit);
        vp->editModeOnly = editModeOnly;
        // Patch the already-registered window's editModeOnly flag to match.
        if (auto* win = findWindow(vp->title))
            win->editModeOnly = editModeOnly;
    }
    return vp;
}

void Runtime::removeViewportWindow(const std::string& title)
{
    m_windows.erase(
        std::remove_if(m_windows.begin(),
                       m_windows.end(),
                       [&](const RuntimeWindow& w) { return w.name == title; }),
        m_windows.end());

    m_viewportInstances.erase(
        std::remove_if(m_viewportInstances.begin(),
                       m_viewportInstances.end(),
                       [&](const std::unique_ptr<ViewportInstance>& p) {
                           return p->title == title;
                       }),
        m_viewportInstances.end());
}

void Runtime::updateViewportCamera(ViewportInstance& vp)
{
    float az = glm::radians(vp.azimuth);
    float el = glm::radians(vp.elevation);
    glm::vec3 offset(vp.distance * std::cos(el) * std::sin(az),
                     vp.distance * std::sin(el),
                     vp.distance * std::cos(el) * std::cos(az));
    vp.cam.setPosition(vp.target + offset);
    vp.cam.lookAt(vp.target);
}

void Runtime::drawViewportWindow(ViewportInstance& vp, bool& visible)
{
    if (vp.mode == ViewportInstance::Mode::Ortho2D) {
        drawViewportWindow2D(vp, visible);
        return;
    }

    ImGui::SetNextWindowSize(ImVec2(480, 320), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin(vp.title.c_str(), &visible, ImGuiWindowFlags_MenuBar)) {
        ImGui::End();
        return;
    }

    struct Preset {
        const char* label;
        float       az;
        float       el;
    };
    static const Preset presets[] = {
        {"Perspective", 30.f, 20.f},
        {"Front", 0.f, 0.f},
        {"Back", 180.f, 0.f},
        {"Top", 0.f, 89.9f},
        {"Bottom", 0.f, -89.9f},
        {"Right", 90.f, 0.f},
        {"Left", 270.f, 0.f},
    };
    if (ImGui::BeginMenuBar()) {
        if (vp.menuBarDraw)
            vp.menuBarDraw();   // app-specific menus (e.g. Display) before View
        if (ImGui::BeginMenu("View")) {
            ImGui::SeparatorText("Camera Preset");
            for (auto& p : presets) {
                if (ImGui::MenuItem(p.label)) {
                    vp.azimuth   = p.az;
                    vp.elevation = p.el;
                }
            }
            ImGui::Separator();
            ImGui::SetNextItemWidth(110.f);
            ImGui::DragFloat("Distance", &vp.distance, 5.f, 10.f, 5000.f, "%.0f");
            ImGui::Separator();
            ImGui::MenuItem("Show Gizmo",  nullptr, &vp.showGizmo);
            ImGui::MenuItem("Show Rulers", nullptr, &vp.showRulers);
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }

    if (!m_viewportRenderer) {
        ImGui::TextDisabled("No renderer registered.");
        ImGui::TextWrapped(
            "Call runtime().setViewportRenderer([this]{ /* draw scene */ }) in "
            "your ofApp::setup().");
        ImGui::End();
        return;
    }

    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x < 4.f)
        avail.x = 4.f;
    if (avail.y < 4.f)
        avail.y = 4.f;

    bool needsAlloc =
        !vp.fbo.isAllocated()
        || std::fabs(vp.lastPanelSize.x - avail.x) > 0.5f
        || std::fabs(vp.lastPanelSize.y - avail.y) > 0.5f;

    if (needsAlloc) {
        ofDisableArbTex();
        ofFboSettings s;
        s.width                 = static_cast<int>(avail.x);
        s.height                = static_cast<int>(avail.y);
        s.internalformat        = GL_RGBA;
        s.useDepth              = true;
        s.depthStencilAsTexture = false;
        vp.fbo.allocate(s);
        ofEnableArbTex();
        vp.lastPanelSize = {avail.x, avail.y};
        vp.cam.setNearClip(1.f);
        vp.cam.setFarClip(10000.f);
        // OF flips the projection when a NON-vFlipped camera renders into an
        // FBO (ofMatrixStack::customMatrixNeedsFlip), which inverted the panel
        // image on top of our flipped-UV blit — everything displayed upside
        // down (and gizmo/pick math silently agreed with the mirrored image).
        // A vFlipped camera cancels that FBO flip: the texture is a standard
        // bottom-up GL image, so the flipped-UV blit below is truly upright and
        // ofCamera's screen<->world conversions match the displayed pixels.
        vp.cam.setVFlip(true);
    }

    // renderOnDemand: static scenes only re-render the FBO when the content is
    // flagged dirty or the camera moved — otherwise last frame's texture is
    // blitted again (camera input below lands one frame later, imperceptible).
    const bool camMoved =
        vp.azimuth   != vp.lastCamAzimuth
        || vp.elevation != vp.lastCamElevation
        || vp.distance  != vp.lastCamDistance
        || vp.target    != vp.lastCamTarget;
    if (!vp.renderOnDemand || vp.dirty || camMoved || needsAlloc) {
        vp.fbo.begin();
        ofClear(18, 18, 24, 255);
        ofEnableDepthTest();
        updateViewportCamera(vp);
        const ofRectangle fboVp(
            0.f,
            0.f,
            static_cast<float>(vp.fbo.getWidth()),
            static_cast<float>(vp.fbo.getHeight()));
        vp.cam.begin(fboVp);
        m_viewportRenderer();
        // Match the matrices actually used to draw the FBO (includes renderer orientation).
        vp.gizmoView = ofGetCurrentMatrix(OF_MATRIX_MODELVIEW);
        vp.gizmoProj = ofGetCurrentMatrix(OF_MATRIX_PROJECTION);
        vp.cam.end();
        ofDisableDepthTest();
        vp.fbo.end();
        vp.dirty            = false;
        vp.lastCamAzimuth   = vp.azimuth;
        vp.lastCamElevation = vp.elevation;
        vp.lastCamDistance  = vp.distance;
        vp.lastCamTarget    = vp.target;
    }

    const auto& tex          = vp.fbo.getTexture();
    ImVec2      imgPosScreen = ImGui::GetCursorScreenPos();
    bool        canvasHovered = false;
    bool        canvasActive  = false;
    if (tex.getTextureData().textureTarget == GL_TEXTURE_2D) {
        // An InvisibleButton claims the mouse for the canvas area — without an
        // interactive item here, a left-drag over the image falls through to
        // ImGui's "drag window body to move" behaviour and drags the panel
        // around instead of orbiting the camera.
        ImGui::InvisibleButton("##viewport3d_canvas",
                               ImVec2(avail.x, avail.y),
                               ImGuiButtonFlags_MouseButtonLeft
                                   | ImGuiButtonFlags_MouseButtonMiddle
                                   | ImGuiButtonFlags_MouseButtonRight);
        canvasHovered = ImGui::IsItemHovered();
        canvasActive  = ImGui::IsItemActive();
        // OpenGL FBOs are stored bottom-up; flip the V axis so the image
        // appears right-side up in ImGui's top-down coordinate system.
        ImTextureID tid = GetImTextureID(tex);
        ImGui::GetWindowDrawList()->AddImage(
            tid,
            imgPosScreen,
            ImVec2(imgPosScreen.x + avail.x, imgPosScreen.y + avail.y),
            ImVec2(0, 1),
            ImVec2(1, 0));
    } else {
        ImGui::TextDisabled("Viewport texture is not GL_TEXTURE_2D.");
        ImGui::TextDisabled("textureTarget: 0x%X", tex.getTextureData().textureTarget);
    }

    // Camera navigation cube (Show Gizmo): an ImGuizmo::ViewManipulate cube in
    // the top-right corner — drag it to orbit, click faces/edges for preset
    // views. Works in any mode; the object-editing gizmo below stays edit-only.
    bool viewCubeBlocksNav = false;
    if (vp.showGizmo && vp.fbo.isAllocated()) {
        const float cube = std::clamp(std::min(avail.x, avail.y) * 0.28f,
                                      64.f, 128.f);
        const ImVec2 cubePos(imgPosScreen.x + avail.x - cube - 10.f,
                             imgPosScreen.y + 10.f);
        // Feed a clean (un-vFlipped) view matrix built from the orbit state and
        // decompose the manipulated matrix back into azimuth / elevation. The
        // FBO's gizmoView can't be used here — its baked Y-flip would mirror
        // the cube and its drag directions.
        const float azR = glm::radians(vp.azimuth);
        const float elR = glm::radians(vp.elevation);
        const glm::vec3 camPos = vp.target
            + glm::vec3(vp.distance * std::cos(elR) * std::sin(azR),
                        vp.distance * std::sin(elR),
                        vp.distance * std::cos(elR) * std::cos(azR));
        glm::mat4 view = glm::lookAt(camPos, vp.target, glm::vec3(0.f, 1.f, 0.f));
        const glm::mat4 before = view;
        ImGuizmo::SetDrawlist(ImGui::GetWindowDrawList());
        ImGuizmo::ViewManipulate(&view[0][0], vp.distance, cubePos,
                                 ImVec2(cube, cube), 0x10101010);
        if (view != before) {
            const glm::mat4 inv = glm::inverse(view);
            const glm::vec3 off = glm::vec3(inv[3]) - vp.target;
            const float d = glm::length(off);
            if (d > 1e-4f) {
                vp.elevation = glm::clamp(
                    glm::degrees(std::asin(glm::clamp(off.y / d, -1.f, 1.f))),
                    -89.f, 89.f);
                vp.azimuth = glm::degrees(std::atan2(off.x, off.z));
            }
        }
        const ImVec2 mp = ImGui::GetIO().MousePos;
        const bool mouseInCube = mp.x >= cubePos.x && mp.x <= cubePos.x + cube
                              && mp.y >= cubePos.y && mp.y <= cubePos.y + cube;
        viewCubeBlocksNav = mouseInCube || ImGuizmo::IsUsingViewManipulate();
    }

    if (m_editMode && vp.showGizmo) {
        const ofRectangle imgScreenRect(imgPosScreen.x, imgPosScreen.y, avail.x,
                                        avail.y);
        drawGizmoInViewport(vp, imgScreenRect);
    }

    if (vp.showRulers) {
        drawRulersInRegion(
            ImGui::GetWindowDrawList(),
            imgPosScreen,
            avail,
            ImGui::GetIO().MousePos,
            1.0f, "px",
            m_uiScale, m_prefs.rulerScale, nullptr, ImVec2(0.f, 0.f));
    }

    const bool gizmoWantsInput =
        ImGuizmo::IsOver() || ImGuizmo::IsUsing();
    const bool vpHovered = canvasHovered || canvasActive;

    if (m_editMode && vpHovered && !gizmoWantsInput && detail::isClickWithoutDrag()) {
        const ImGuiIO& io = ImGui::GetIO();
        const float    lx = io.MousePos.x - imgPosScreen.x;
        const float    ly = avail.y - (io.MousePos.y - imgPosScreen.y);
        const glm::vec2 mouse {lx, ly};
        const ofRectangle vpRect(0.f, 0.f, avail.x, avail.y);
        if (directSelectToolActive()) {
            if (!pickMeshVertexAtScreen(vp.cam, mouse, vpRect, 12.f, io.KeyShift)
                && !io.KeyShift)
            {
                pickAtScreen(vp.cam, mouse, vpRect);
            }
        } else if (selectToolActive()) {
            pickAtScreen(vp.cam, mouse, vpRect);   // object only
        }
    }

    if (vpHovered && !gizmoWantsInput && !viewCubeBlocksNav) {
        // ofEasyCam-style navigation, same gestures + sensitivity prefs as the
        // main Scene View: left-drag orbit (Shift+left pans), middle-drag pan,
        // right-drag dolly, scroll zoom.
        ImGuiIO& io = ImGui::GetIO();
        const float minSide = std::max(1.f, std::min(avail.x, avail.y));

        const bool leftDrag  = ImGui::IsMouseDragging(ImGuiMouseButton_Left, 2.f);
        const bool midDrag   = ImGui::IsMouseDragging(ImGuiMouseButton_Middle, 2.f);
        const bool rightDrag = ImGui::IsMouseDragging(ImGuiMouseButton_Right, 2.f);

        if (leftDrag && !io.KeyShift) {
            // Half a turn across the panel, like ofEasyCam's arcball scaling.
            const float k = 180.f * m_prefs.camOrbitSensitivity / minSide;
            vp.azimuth  -= io.MouseDelta.x * k;
            vp.elevation += io.MouseDelta.y * k;
            vp.elevation = glm::clamp(vp.elevation, -89.f, 89.f);
        }

        if (midDrag || (leftDrag && io.KeyShift)) {
            // Truck along the camera's actual right/up axes so panning tracks
            // the view at any elevation (the old azimuth-only pan drifted as
            // soon as the camera tilted).
            const float dist = std::max(vp.distance, 1e-3f);
            const float tx = -io.MouseDelta.x * m_prefs.camPanSensitivity
                           * 0.5f * dist / std::max(1.f, avail.x);
            const float ty =  io.MouseDelta.y * m_prefs.camPanSensitivity
                           * 0.5f * dist / std::max(1.f, avail.y);
            vp.target += vp.cam.getXAxis() * tx + vp.cam.getYAxis() * ty;
        }

        if (rightDrag) {
            vp.distance *= 1.f + io.MouseDelta.y * m_prefs.camZoomSensitivity * 0.005f;
            vp.distance = glm::clamp(vp.distance, 1.f, 50000.f);
        }

        if (io.MouseWheel != 0.f) {
            vp.distance *= 1.f - io.MouseWheel * 0.08f * m_prefs.camZoomSensitivity;
            vp.distance = glm::clamp(vp.distance, 1.f, 50000.f);
        }
    }

    ImGui::End();
}

void Runtime::drawViewportWindow2D(ViewportInstance& vp, bool& visible)
{
    ImGui::SetNextWindowSize(ImVec2(600, 480), ImGuiCond_FirstUseEver);
    const ImGuiWindowFlags winFlags =
        ImGuiWindowFlags_MenuBar
        | ImGuiWindowFlags_NoScrollbar
        | ImGuiWindowFlags_NoScrollWithMouse;
    if (!ImGui::Begin(vp.title.c_str(), &visible, winFlags)) {
        ImGui::End();
        return;
    }

    if (ImGui::BeginMenuBar()) {
        // App-specific menus (zoom controls, overlay toggles, etc.)
        if (vp.menuBarDraw)
            vp.menuBarDraw();
        // Built-in View menu — always appended last
        if (ImGui::BeginMenu("View")) {
            ImGui::MenuItem("Rulers", nullptr, &vp.showRulers);
            if (ImGui::MenuItem("Fit to Window")) { vp.view2D.fitToCanvas(); }
            ImGui::EndMenu();
        }
        ImGui::EndMenuBar();
    }

    // Optional header: progress bars, status messages, etc.
    // If headerDraw returns true the canvas is suppressed for this frame.
    if (vp.headerDraw && vp.headerDraw()) {
        ImGui::End();
        return;
    }

    if (!vp.renderer2D) {
        ImGui::TextDisabled("No renderer.");
        ImGui::TextWrapped("Set vp->renderer2D = [this]{ /* OF draw */ }; in setup().");
        ImGui::End();
        return;
    }

    // ---- Layout: optional ruler strips along top and left edges ------------
    const auto& prefs = appPrefs();
    const float RS_px = vp.showRulers
        ? std::round(20.f * m_uiScale * prefs.rulerScale)
        : 0.f;

    const ImVec2 windowOrigin = ImGui::GetCursorScreenPos();
    const ImVec2 fullAvail    = ImGui::GetContentRegionAvail();
    const ImVec2 canvasOrigin(windowOrigin.x + RS_px, windowOrigin.y + RS_px);
    const float  canvasW = std::max(4.f, fullAvail.x - RS_px);
    const float  canvasH = std::max(4.f, fullAvail.y - RS_px);

    // Ortho2D canvas is fixed-size in layout — clear any stale scroll offset.
    ImGui::SetScrollX(0.f);
    ImGui::SetScrollY(0.f);

    // Invisible hit region for hover / drag detection (also reserves layout height).
    ImGui::SetCursorScreenPos(canvasOrigin);
    ImGui::InvisibleButton("canvas2d", ImVec2(canvasW, canvasH));
    const bool canvasHovered = ImGui::IsItemHovered();

    const ImGuiIO& io = ImGui::GetIO();

    // ---- Update view2D canvas geometry for this frame -----------------------
    vp.view2D.canvasOrigin = { canvasOrigin.x, canvasOrigin.y };
    vp.view2D.canvasW      = canvasW;
    vp.view2D.canvasH      = canvasH;
    vp.view2D.hovered      = canvasHovered;

    // ---- Scroll-to-zoom (zoom around cursor) --------------------------------
    if (canvasHovered && io.MouseWheel != 0.f && !io.WantCaptureMouse) {
        vp.view2D.applyScrollZoom(io.MouseWheel, io.MousePos.x, io.MousePos.y);
        // Wheel zoom owns the canvas — do not scroll the window or parent dock.
        ImGuiIO& ioMut = ImGui::GetIO();
        ioMut.MouseWheel  = 0.f;
        ioMut.MouseWheelH = 0.f;
    }

    // ---- Middle-mouse / Alt+LMB pan ----------------------------------------
    if (canvasHovered && (io.MouseDown[2] || (io.MouseDown[0] && io.KeyAlt)))
        vp.view2D.applyPanDelta(io.MouseDelta.x, io.MouseDelta.y);


    // ---- Coordinate state (updated every frame) ------------------
    vp.view2D.updateDerived();
    const float ox   = vp.view2D.ox;
    const float oy   = vp.view2D.oy;
    const float zoom = vp.view2D.zoom_;

    // Match FBO pixel density to screen zoom so raster overlays (SVG, images)
    // stay sharp when magnified.  Quantised to whole px/mm steps — pan is
    // unchanged, only zoom wheel crossing a step triggers a re-render.
    {
        const float desired = std::clamp(std::round(zoom * 2.f), 2.f, 8.f);
        if (std::fabs(desired - vp.fboScale) >= 1.f) {
            vp.fboScale = desired;
            vp.dirty    = true;
        }
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 canvasMax(canvasOrigin.x + canvasW, canvasOrigin.y + canvasH);
    dl->PushClipRect(canvasOrigin, canvasMax, true);

    // Fill the entire canvas viewport (letterbox bands when aspect ratio differs).
    dl->AddRectFilled(canvasOrigin, canvasMax, IM_COL32(18, 18, 24, 255));

    // ---- Allocate FBO (fixed content-space size, independent of panel size) --
    // fboScale px/mm may increase with zoom (see above); pan only affects blit.
    const int targetFboW = std::max(1, (int)std::round(vp.view2D.contentSize.x * vp.fboScale));
    const int targetFboH = std::max(1, (int)std::round(vp.view2D.contentSize.y * vp.fboScale));
    const bool needsAlloc = !vp.fbo.isAllocated()
        || vp.fbo.getWidth()  != targetFboW
        || vp.fbo.getHeight() != targetFboH;
    if (needsAlloc) {
        ofDisableArbTex();
        ofFboSettings s;
        s.width          = targetFboW;
        s.height         = targetFboH;
        s.internalformat = GL_RGBA;
        s.useDepth       = false;
        s.minFilter      = GL_LINEAR;
        s.maxFilter      = GL_NEAREST;   // sharp pixels when zoomed in
        vp.fbo.allocate(s);
        ofEnableArbTex();
        vp.dirty = true;  // always re-render after reallocation
    }

    // ---- Render content into FBO (only when dirty) -------------------------
    // ofSetupScreenOrtho is Y-UP; we immediately flip to Y-DOWN so that the
    // renderer2D callback works in content coords (1 unit = 1 mm), Y-DOWN.
    if (vp.dirty) {
        const float fboW = static_cast<float>(vp.fbo.getWidth());
        const float fboH = static_cast<float>(vp.fbo.getHeight());

        vp.fbo.begin();
        ofClear(18, 18, 24, 255);
        ofSetupScreenOrtho(fboW, fboH, -1.f, 1.f);
        ofTranslate(0.f, fboH);
        ofScale(1.f, -1.f);              // flip to Y-DOWN
        ofScale(vp.fboScale, vp.fboScale); // content units → FBO pixels (no pan/zoom)
        vp.renderer2D();
        vp.fbo.end();
        vp.dirty = false;
    }

    // ---- Blit FBO — pan/zoom applied here via position + size --------------
    // DrawList blit avoids ImGui::Image expanding the window scroll extent when
    // zoomed in (which previously turned the wheel into vertical scrolling).
    const auto& tex = vp.fbo.getTexture();
    if (tex.getTextureData().textureTarget == GL_TEXTURE_2D) {
        vp.fbo.getTexture().setTextureMinMagFilter(GL_LINEAR, GL_NEAREST);
        const ImVec2 imgMin(ox, oy);
        const ImVec2 imgMax(ox + vp.view2D.contentSize.x * zoom, oy + vp.view2D.contentSize.y * zoom);
        dl->AddImage(GetImTextureID(tex), imgMin, imgMax, ImVec2(0, 1), ImVec2(1, 0));
    }

    // ---- App overlays (toScreen() / toContent() are now valid) -------------
    if (vp.overlayDraw)
        vp.overlayDraw(vp);

    // Grid after overlays so layout can track interactive zone/canvas edits
    // in the same frame (e.g. plotter drawing-zone resize handles).
    if (vp.gridGuides) {
        const float gridW = vp.gridGuides->paperW > 0.f
            ? vp.gridGuides->paperW : vp.view2D.contentSize.x;
        const float gridH = vp.gridGuides->paperH > 0.f
            ? vp.gridGuides->paperH : vp.view2D.contentSize.y;
        vp.gridGuides->draw(dl, gridW, gridH, ox, oy, zoom,
                            canvasOrigin.x, canvasOrigin.y, canvasW, canvasH);
    }

    dl->PopClipRect();

    // ---- Rulers ------------------------------------------------------------
    if (vp.showRulers && zoom > 0.f) {
        const ImVec2 contentTLcanvas { ox - canvasOrigin.x, oy - canvasOrigin.y };
        drawRulersInRegion(dl, windowOrigin, fullAvail, io.MousePos,
                           zoom, vp.contentUnit.c_str(),
                           m_uiScale, prefs.rulerScale,
                           vp.guides, contentTLcanvas);
    }

    ImGui::End();
}

} // namespace ofkitty
