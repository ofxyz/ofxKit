#include "ofApp.h"

using namespace ofkitty;

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::setup() {
    ofSetFrameRate(60);
    ofBackground(18, 18, 24);

    runtime().setDataSubdir("udp-remote");
    runtime().enableAllBuiltInWindows();

    view_ = runtime().setMainView2D({ 1000.f, 1000.f }, "px");

    syncBusFromFile();
    registerRuntimeIntegration();
    startBus();
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::syncBusFromFile() {
    const std::string path = ofToDataPath(kStateFile);
    if (ofFile(path).exists()) {
        bus_.loadStateFile(path);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::startBus() {
    if (busRunning_) return;
    if (bus_.start()) {
        busRunning_ = true;
        bus_.sendSnapshot();
        ofLogNotice("example-udp") << "UDP bus started — listen :"
            << bus_.settings().listenPort << "  broadcast "
            << bus_.settings().broadcastHost << ":" << bus_.settings().broadcastPort;
    }
}

void ofApp::stopBus() {
    bus_.stop();
    busRunning_ = false;
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::registerRuntimeIntegration() {
    runtime().addMenuBarGroup("Remote", [this] { drawRemoteMenuGroup(); });

    runtime().registerPreferencePage({
        "UDP Remote", "Network",
        "udp.remote.prefs",
        [this] { drawUdpPreferencePage(); }
    });

    runtime().registerStatusItem({
        "udp.remote.status", "UDP",
        true,
        [this] { drawUdpStatusItem(); }
    });

    runtime().registerPrefSerializer(
        "udp.remote",
        [this](ofJson& j) {
            const auto& s = bus_.settings();
            j["udp.remote"] = {
                { "serverPort",    s.listenPort },
                { "broadcastHost", s.broadcastHost },
                { "broadcastPort", s.broadcastPort },
                { "broadcastHz",   s.broadcastHz },
            };
        },
        [this](const ofJson& j) {
            if (!j.contains("udp.remote")) return;
            const auto& u = j["udp.remote"];
            auto& s = bus_.settings();
            if (u.contains("serverPort"))    s.listenPort    = u["serverPort"];
            if (u.contains("broadcastHost")) s.broadcastHost = u["broadcastHost"].get<std::string>();
            if (u.contains("broadcastPort")) s.broadcastPort = u["broadcastPort"];
            if (u.contains("broadcastHz"))   s.broadcastHz   = u["broadcastHz"];
        });
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::drawRemoteMenuGroup() {
    if (ImGui::MenuItem("Save State"))
        bus_.saveStateFile(ofToDataPath(kStateFile));

    if (ImGui::MenuItem("Load State")) {
        syncBusFromFile();
        if (busRunning_) bus_.sendSnapshot();
    }

    ImGui::Separator();

    if (busRunning_) {
        if (ImGui::MenuItem("Restart UDP Bus")) { stopBus(); startBus(); }
        if (ImGui::MenuItem("Send Snapshot"))   bus_.sendSnapshot();
    } else {
        if (ImGui::MenuItem("Start UDP Bus"))   startBus();
    }
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::drawUdpPreferencePage() {
    auto& s = bus_.settings();

    ImGui::TextDisabled("Changes take effect after Restart UDP Bus.");
    ImGui::Spacing();

    ImGui::SetNextItemWidth(120.f);
    ImGui::InputInt("Listen port (receive)", &s.listenPort);

    char hostBuf[64];
    std::strncpy(hostBuf, s.broadcastHost.c_str(), sizeof(hostBuf) - 1);
    hostBuf[sizeof(hostBuf) - 1] = '\0';
    ImGui::SetNextItemWidth(160.f);
    if (ImGui::InputText("Broadcast host", hostBuf, sizeof(hostBuf)))
        s.broadcastHost = hostBuf;

    ImGui::SetNextItemWidth(120.f);
    ImGui::InputInt("Broadcast port (send)", &s.broadcastPort);

    ImGui::SetNextItemWidth(120.f);
    ImGui::SliderFloat("Broadcast Hz", &s.broadcastHz, 1.f, 120.f, "%.0f Hz");

    ImGui::Spacing();
    if (ImGui::Button("Restart UDP Bus")) { stopBus(); startBus(); }
    ImGui::SameLine();
    if (ImGui::Button("Send Snapshot") && busRunning_) bus_.sendSnapshot();

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("JSON datagrams to listen port:");
    ImGui::TextDisabled(R"(  {"t":"set_pos","id":"remote_0","x":120,"y":80})");
    ImGui::TextDisabled(R"(  {"t":"set_color","id":"remote_0","r":255,"g":128,"b":64})");
    ImGui::TextDisabled(R"(  {"t":"get_snap"})");
    ImGui::TextDisabled("Broadcast stream:");
    ImGui::TextDisabled(R"(  {"t":"p","id":"remote_0","x":…,"y":…,"r":…,"g":…,"b":…})");
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::drawUdpStatusItem() {
    if (busRunning_) {
        const auto& s = bus_.settings();
        ImGui::TextDisabled("UDP :%d → %s:%d @ %.0fHz",
            s.listenPort, s.broadcastHost.c_str(), s.broadcastPort, s.broadcastHz);
    } else {
        ImGui::TextDisabled("UDP off");
    }
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::update() {
    bus_.update(ofGetLastFrameTime());
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::draw() {
    ofkitty::begin();

    for (const auto& [id, e] : bus_.entities()) {
        (void)id;
        ofSetColor(static_cast<unsigned char>(e.r),
                   static_cast<unsigned char>(e.g),
                   static_cast<unsigned char>(e.b));
        ofDrawCircle(e.x, e.y, 36.f);

        ofSetColor(255, 255, 255, 180);
        ofDrawBitmapString(e.id, e.x - 28.f, e.y - 44.f);
    }

    ofkitty::end();

    if (!runtime().isEditMode()) {
        ofSetColor(255, 255, 255, 50);
        ofDrawBitmapString("CTRL+E / TAB  edit mode  |  drag circles  |  JSON → :9001",
                           14, ofGetHeight() - 14);
    }
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::mouseDragged(int x, int y, int button) {
    if (runtime().isEditMode() || button != 0) return;

    dragging_ = true;
    if (!view_) return;
    const glm::vec2 p = view_->view2D.toContent(static_cast<float>(x), static_cast<float>(y));
    bus_.setPosition(dragId_, p.x, p.y);
}

void ofApp::mouseReleased(int x, int y, int button) {
    (void)x;
    (void)y;
    if (button != 0) return;
    dragging_ = false;
}

// ─────────────────────────────────────────────────────────────────────────────
void ofApp::exit() {
    bus_.saveStateFile(ofToDataPath(kStateFile));
    stopBus();
}
