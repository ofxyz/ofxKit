#pragma once

// Shared with example-udp/src/UdpRemoteBus.h — keep both copies in sync.

// Shared JSON/UDP remote-state bus for example-udp and example-udp-headless.
//
// Listen  :9001  — incoming commands (set_pos, set_color, get_snap)
// Broadcast :9002 — outgoing deltas (t=p) and snapshots (t=snap)

#include "ofMain.h"
#include "ofxNetwork.h"
#include <map>
#include <string>
#include <vector>

struct RemoteEntity {
	std::string id;
	float x { 100.f };
	float y { 100.f };
	int r { 80 };
	int g { 160 };
	int b { 240 };

	ofJson toJson() const {
		return ofJson {
			{ "id", id },
			{ "x", x },
			{ "y", y },
			{ "r", r },
			{ "g", g },
			{ "b", b },
		};
	}

	static RemoteEntity fromJson(const ofJson& j, const std::string& fallbackId = {}) {
		RemoteEntity e;
		e.id = j.value("id", fallbackId);
		e.x = j.value("x", 100.f);
		e.y = j.value("y", 100.f);
		e.r = j.value("r", 80);
		e.g = j.value("g", 160);
		e.b = j.value("b", 240);
		return e;
	}

	bool sameAs(const RemoteEntity& o) const {
		return id == o.id && x == o.x && y == o.y && r == o.r && g == o.g && b == o.b;
	}
};

class UdpRemoteBus {
public:
	struct Settings {
		int listenPort { 9001 };
		std::string broadcastHost { "255.255.255.255" };
		int broadcastPort { 9002 };
		float broadcastHz { 30.f };
	};

	UdpRemoteBus()
		: settings_() {
		initDefaultEntity();
	}

	explicit UdpRemoteBus(Settings settings)
		: settings_(std::move(settings)) {
		initDefaultEntity();
	}

	const Settings& settings() const { return settings_; }
	Settings& settings() { return settings_; }

	const std::map<std::string, RemoteEntity>& entities() const { return entities_; }
	std::map<std::string, RemoteEntity>& entities() { return entities_; }

	bool setPosition(const std::string& id, float x, float y) {
		auto& e = entity(id);
		e.x = x;
		e.y = y;
		return true;
	}

	bool isRunning() const { return running_; }

	bool start() {
		stop();

		ofxUDPSettings recvSettings;
		recvSettings.receiveOn(static_cast<unsigned short>(settings_.listenPort));
		recvSettings.blocking = false;
		if (!receiver_.Setup(recvSettings)) {
			ofLogError("UdpRemoteBus") << "Failed to bind listen port " << settings_.listenPort;
			return false;
		}

		ofxUDPSettings sendSettings;
		sendSettings.sendTo(settings_.broadcastHost,
		                  static_cast<unsigned short>(settings_.broadcastPort));
		sendSettings.blocking = false;
		sendSettings.broadcast = true;
		if (!sender_.Setup(sendSettings)) {
			ofLogError("UdpRemoteBus") << "Failed to connect broadcast "
			                           << settings_.broadcastHost << ":" << settings_.broadcastPort;
			receiver_.Close();
			return false;
		}

		broadcastAccum_ = 0.f;
		running_ = true;
		return true;
	}

	void stop() {
		if (receiver_.HasSocket()) receiver_.Close();
		if (sender_.HasSocket()) sender_.Close();
		running_ = false;
	}

	bool applyMessage(const ofJson& msg) {
		if (!msg.is_object()) return false;

		const std::string t = msg.value("t", "");
		if (t == "set_pos") {
			const std::string id = msg.value("id", "remote_0");
			auto& e = entity(id);
			e.x = msg.value("x", e.x);
			e.y = msg.value("y", e.y);
			return true;
		}
		if (t == "set_color") {
			const std::string id = msg.value("id", "remote_0");
			auto& e = entity(id);
			e.r = msg.value("r", e.r);
			e.g = msg.value("g", e.g);
			e.b = msg.value("b", e.b);
			return true;
		}
		if (t == "get_snap") {
			sendSnapshot();
			return true;
		}
		return false;
	}

	void update(float dtSeconds) {
		if (!running_) return;

		drainIncoming();

		if (settings_.broadcastHz <= 0.f) return;
		broadcastAccum_ += dtSeconds;
		const float interval = 1.f / settings_.broadcastHz;
		while (broadcastAccum_ >= interval) {
			broadcastAccum_ -= interval;
			broadcastDeltas();
		}
	}

	void sendSnapshot() {
		if (!sender_.HasSocket()) return;

		ofJson snap;
		snap["t"] = "snap";
		ofJson list = ofJson::array();
		for (const auto& [id, e] : entities_) {
			(void)id;
			list.push_back(e.toJson());
		}
		snap["entities"] = std::move(list);
		sendJson(snap);

		for (const auto& [id, e] : entities_) {
			lastSent_[id] = e;
		}
	}

	bool loadStateFile(const std::string& path) {
		ofFile file(path);
		if (!file.exists()) return false;

		ofJson j = ofLoadJson(path);
		if (!j.is_object() || !j.contains("entities") || !j["entities"].is_array()) {
			ofLogWarning("UdpRemoteBus") << "Invalid state file: " << path;
			return false;
		}

		entities_.clear();
		lastSent_.clear();
		for (const auto& item : j["entities"]) {
			RemoteEntity e = RemoteEntity::fromJson(item);
			if (e.id.empty()) continue;
			entities_[e.id] = e;
			lastSent_[e.id] = e;
		}

		if (entities_.empty()) {
			RemoteEntity e;
			e.id = "remote_0";
			entities_[e.id] = e;
			lastSent_[e.id] = e;
		}
		return true;
	}

	bool saveStateFile(const std::string& path) const {
		ofJson j;
		ofJson list = ofJson::array();
		for (const auto& [id, e] : entities_) {
			(void)id;
			list.push_back(e.toJson());
		}
		j["entities"] = std::move(list);
		return ofSavePrettyJson(path, j);
	}

private:
	void initDefaultEntity() {
		if (entities_.empty()) {
			RemoteEntity e;
			e.id = "remote_0";
			entities_[e.id] = e;
			lastSent_[e.id] = e;
		}
	}

	RemoteEntity& entity(const std::string& id) {
		auto it = entities_.find(id);
		if (it == entities_.end()) {
			RemoteEntity e;
			e.id = id;
			it = entities_.emplace(id, e).first;
			lastSent_[id] = it->second;
		}
		return it->second;
	}

	void drainIncoming() {
		char buffer[65536];
		for (;;) {
			const int n = receiver_.Receive(buffer, static_cast<int>(sizeof(buffer) - 1));
			if (n <= 0) break;

			buffer[n] = '\0';
			ofJson msg = ofJson::parse(buffer, nullptr, false);
			if (msg.is_discarded()) {
				ofLogWarning("UdpRemoteBus") << "Ignored non-JSON datagram";
				continue;
			}
			applyMessage(msg);
		}
	}

	void broadcastDeltas() {
		for (const auto& [id, e] : entities_) {
			auto prev = lastSent_.find(id);
			if (prev != lastSent_.end() && prev->second.sameAs(e)) continue;

			ofJson out;
			out["t"] = "p";
			out["id"] = e.id;
			out["x"] = e.x;
			out["y"] = e.y;
			out["r"] = e.r;
			out["g"] = e.g;
			out["b"] = e.b;
			sendJson(out);
			lastSent_[id] = e;
		}
	}

	void sendJson(const ofJson& j) {
		const std::string payload = j.dump();
		sender_.Send(payload.c_str(), static_cast<int>(payload.size()));
	}

	Settings settings_;
	std::map<std::string, RemoteEntity> entities_;
	std::map<std::string, RemoteEntity> lastSent_;
	ofxUDPManager receiver_;
	ofxUDPManager sender_;
	float broadcastAccum_ { 0.f };
	bool running_ { false };
};
