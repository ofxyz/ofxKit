#include "ofApp.h"

using namespace ofkitty;

void ofApp::setupPanels()
{
    runtime().registerWindow({
        "Sound Demo", "Audio", true, true,
        [this](bool& visible) {
            if (!ImGui::Begin("Sound Demo###sound.demo", &visible)) {
                ImGui::End();
                return;
            }
            ImGui::TextDisabled("Endless Acid — Vitling / AcidBox style");
            ImGui::TextWrapped(
                "2× TB-303 + TR-808. Auto-Evolve regenerates patterns around breaks "
                "like https://www.vitling.xyz/toys/acid-banger/");
            ImGui::Separator();

            // ── Master transport ───────────────────────────────────────────
            if (m_sound.anyPlaying()) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.04f, 0.08f, 0.80f));
                if (ImGui::Button("Stop All###sound.stop", ImVec2(90, 0)))
                    m_sound.stopAll();
                ImGui::PopStyleColor();
            } else if (ImGui::Button("Play All###sound.play", ImVec2(90, 0))) {
                m_sound.playAll();
            }
            ImGui::SameLine();
            float bpm = m_sound.bpm();
            ImGui::SetNextItemWidth(90.f);
            if (ImGui::DragFloat("BPM###sound.bpm", &bpm, 0.5f, 40.f, 300.f, "%.0f"))
                m_sound.setBpm(bpm);

            ImGui::Separator();

            auto voiceRow = [](const char* label, const char* stopId, const char* playId,
                               tb303::Sequencer& seq) {
                ImGui::TextUnformatted(label);
                ImGui::SameLine();
                if (seq.isPlaying()) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.04f, 0.08f, 0.80f));
                    if (ImGui::Button(stopId, ImVec2(56, 0)))
                        seq.stop();
                    ImGui::PopStyleColor();
                } else if (ImGui::Button(playId, ImVec2(56, 0))) {
                    seq.play();
                }
                ImGui::SameLine();
                ImGui::TextDisabled(seq.isPlaying() ? "playing" : "stopped");
            };
            voiceRow("303-A", "Stop##a", "Play##a", m_sound.voiceA.seq);
            voiceRow("303-B", "Stop##b", "Play##b", m_sound.voiceB.seq);

            ImGui::TextUnformatted("808");
            ImGui::SameLine();
            if (m_sound.drumsSeq.isPlaying()) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.04f, 0.08f, 0.80f));
                if (ImGui::Button("Stop##d", ImVec2(56, 0)))
                    m_sound.drumsSeq.stop();
                ImGui::PopStyleColor();
            } else if (ImGui::Button("Play##d", ImVec2(56, 0))) {
                m_sound.drumsSeq.play();
            }
            ImGui::SameLine();
            ImGui::TextDisabled(m_sound.drumsSeq.isPlaying() ? "playing" : "stopped");

            ImGui::Separator();

            // ── Endless / jukebox ──────────────────────────────────────────
            bool evolve = m_sound.autoEvolve.load();
            if (ImGui::Checkbox("Auto-Evolve###sound.evolve", &evolve))
                m_sound.autoEvolve.store(evolve);
            ImGui::SameLine();
            if (m_sound.inBreak())
                ImGui::TextColored(ImVec4(1.f, 0.55f, 0.1f, 1.f), "[BREAK]");
            else
                ImGui::TextDisabled("bar %u  since-break %u",
                                    m_sound.barCount(), m_sound.barsSinceBreak());

            ImGui::SetNextItemWidth(160.f);
            ImGui::SliderFloat("Melody regen###sound.mel", &m_sound.melodRegenProb, 0.f, 1.f, "%.2f");
            ImGui::SetNextItemWidth(160.f);
            ImGui::SliderFloat("Note-set regen###sound.ns", &m_sound.noteSetRegenProb, 0.f, 1.f, "%.2f");

            if (ImGui::Button("Gen NoteSet###sound.genset"))
                m_sound.genNoteSet();
            ImGui::SameLine();
            if (ImGui::Button("Melody A###sound.gena"))
                m_sound.genMelodyA();
            ImGui::SameLine();
            if (ImGui::Button("Melody B###sound.genb"))
                m_sound.genMelodyB();

            if (ImGui::Button("Drums Straight###sound.ds"))
                m_sound.genDrums(tr808::DrumStyle::Straight);
            ImGui::SameLine();
            if (ImGui::Button("Break###sound.db"))
                m_sound.genDrums(tr808::DrumStyle::Break);
            ImGui::SameLine();
            if (ImGui::Button("Hang###sound.dh"))
                m_sound.genDrums(tr808::DrumStyle::Hang);

            ImGui::Separator();
            if (ImGui::Button("Mine hit (+ kick)###sound.mine"))
                m_sound.triggerCellHit(m_demoCellIndex++, true);
            if (ImGui::Button("Flag hit (+ snare)###sound.flag"))
                m_sound.triggerCellHit(m_demoCellIndex++, false);

            ImGui::Separator();
            ImGui::TextDisabled("View: 303-A/B Sequencer/Synth  |  808 Sequencer/Pads/Mixer");
            ImGui::End();
        }
    });
    runtime().addDefaultLayoutLeftDock("Sound Demo###sound.demo");
}

void ofApp::setup()
{
    ofSetFrameRate(60);
    ofBackground(28, 30, 38);
    runtime().setAppName("example-sound-demo");
    m_sound.setup(runtime(), 44100, 256);
    setupPanels();
}

void ofApp::exit()
{
    m_sound.close();
}

void ofApp::update()
{
    m_sound.update();
}

void ofApp::draw()
{
    ofSetColor(220, 225, 235);
    ofDrawBitmapString(
        "example-sound-demo  |  Endless Acid  |  CTRL+E editor  |  Auto-Evolve in Sound Demo",
        14, ofGetHeight() - 14);
}
