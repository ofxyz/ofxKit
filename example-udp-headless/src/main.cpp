// ============================================================================
// example-udp-headless — windowless JSON/UDP remote-state server
// ============================================================================
// Headless counterpart to example-udp (same UdpRemoteBus protocol, no window).
//   • Loads bin/data/udp-remote/udp_remote_state.json if present (same as example-udp).
//   • Listens for commands on :9001 (default).
//   • Broadcasts entity deltas to 255.255.255.255:9002 @ 30 Hz (default).
//   • Saves state on exit (Ctrl+C / SIGINT).
//
// Send JSON datagrams to localhost:9001:
//
//   Set position: {"t":"set_pos","id":"remote_0","x":120,"y":80}
//   Set color:    {"t":"set_color","id":"remote_0","r":255,"g":128,"b":64}
//   Snapshot:     {"t":"get_snap"}
//
// Receive on :9002:
//
//   Delta:        {"t":"p","id":"remote_0","x":…,"y":…,"r":…,"g":…,"b":…}
//   Snapshot:     {"t":"snap","entities":[…]}
// ============================================================================

#include "ofMain.h"
#include "UdpRemoteBus.h"
#include <atomic>
#include <csignal>

static std::atomic<bool> s_quit { false };

static constexpr const char* kDataSubdir = "udp-remote";
static constexpr const char* kStateFile  = "udp_remote_state.json";

extern "C" void handleSigint(int) { s_quit = true; }

int main(int argc, char* argv[]) {
    std::signal(SIGINT, handleSigint);

    UdpRemoteBus::Settings settings;
    settings.listenPort    = (argc > 1) ? std::atoi(argv[1]) : 9001;
    settings.broadcastPort = (argc > 2) ? std::atoi(argv[2]) : 9002;
    settings.broadcastHost = (argc > 3) ? argv[3] : "255.255.255.255";

    ofInit();

    const std::string statePath = ofToDataPath(std::string(kDataSubdir) + "/" + kStateFile, true);

    UdpRemoteBus bus(settings);
    if (ofFile(statePath).exists()) {
        ofLogNotice("headless") << "Loading state from " << statePath;
        bus.loadStateFile(statePath);
    } else {
        ofLogNotice("headless") << "Using default remote_0 entity";
    }

    if (!bus.start()) {
        ofLogError("headless") << "Failed to start UDP bus";
        return 1;
    }

    bus.sendSnapshot();

    ofLogNotice("headless") << "Running — Ctrl+C to stop";
    ofLogNotice("headless") << "  Listen    :" << settings.listenPort;
    ofLogNotice("headless") << "  Broadcast → " << settings.broadcastHost
                            << ":" << settings.broadcastPort
                            << " @ " << settings.broadcastHz << " Hz";
    ofLogNotice("headless") << "  State file → " << statePath;

    constexpr int kTickMs = 10;
    while (!s_quit) {
        bus.update(kTickMs / 1000.f);
        ofSleepMillis(kTickMs);
    }

    ofLogNotice("headless") << "Shutting down...";
    bus.saveStateFile(statePath);
    ofLogNotice("headless") << "State saved → " << statePath;

    bus.stop();
    return 0;
}
