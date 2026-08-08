#pragma once

#include "ofMain.h"
#include "ofxKit.h"
#include "ofxPlayString.h"
#include "ofx303.h"

#ifdef PI
#  undef PI
#endif
#include "ofxOpen303.h"

#include "ofx808.h"
#include "ofx808DrumSynth.h"
#include "ofx808PatternGen.h"
#include "windows/ofx808PadWindow.h"
#include "windows/ofx808SequencerWindow.h"
#include "windows/ofx808MixerWindow.h"
#include "kit/ofx808Kit.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace sound_demo {

struct PendingNoteOff {
    ofxOpen303* voice = nullptr;
    int samplesLeft = 0;
};

/// Vitling / AcidBox–style endless acid: 2×303 + 808, with auto-evolve breaks.
class AcidSoundDemo : public ofBaseSoundOutput {
public:
    ofxPlayString playString;

    ofxOpen303 voiceA;
    ofxOpen303 voiceB;

    tr808::Engine    drumsEngine;
    tr808::DrumSynth drumsSynth;
    tr808::Sequencer drumsSeq;

    tb303::KeyboardWindow     kbdA;
    tb303::SequencerWindow    seqWinA;
    tb303::SynthControlWindow ctrlA;
    tb303::KeyboardWindow     kbdB;
    tb303::SequencerWindow    seqWinB;
    tb303::SynthControlWindow ctrlB;

    tr808::PadWindow       drumPads;
    tr808::SequencerWindow drumSeqWin;
    tr808::MixerWindow     drumMix;

    // Endless Acid Banger–style auto-evolve (Vitling / AcidBox)
    std::atomic<bool> autoEvolve {true};
    float melodRegenProb   {0.80f};
    float noteSetRegenProb {0.15f};

    std::vector<int> noteSetA;
    std::vector<int> noteSetB;

    void setup(ofkitty::Runtime& runtime, int sampleRate = 44100, int bufferSize = 256)
    {
        m_sampleRate = sampleRate;
        playString.setDataPath("sounds/");

        voiceA.init(sampleRate);
        voiceB.init(sampleRate);
        voiceA.bind();
        voiceB.bind();

        drumsSynth.init(sampleRate);
        drumsSeq.engine = &drumsEngine;
        drumsEngine.onTrigger = [this](const tr808::TriggerEvent& e) {
            drumsSynth.trigger(e.inst, e.velocity, e.accent, drumsEngine.params);
            drumPads.notifyTrigger(e.inst);
        };
        drumsSeq.onStep = [this](int /*step*/) {
            if (!autoEvolve.load(std::memory_order_relaxed)) return;
            const uint32_t c = m_sixteenthCount.fetch_add(1, std::memory_order_relaxed) + 1;
            if (c % 16u == 0u)
                m_barsPending.fetch_add(1, std::memory_order_relaxed);
        };

        voiceA.engine.params.cutoff = 0.45f;
        voiceA.engine.params.resonance = 0.70f;
        voiceA.engine.params.envMod = 0.75f;
        voiceA.engine.params.decay = 0.40f;
        voiceA.engine.params.distortion = 0.12f;
        voiceA.applyParams(voiceA.engine.params);
        voiceB.engine.params.cutoff = 0.60f;
        voiceB.engine.params.resonance = 0.50f;
        voiceB.engine.params.envMod = 0.50f;
        voiceB.engine.params.decay = 0.30f;
        voiceB.applyParams(voiceB.engine.params);
        drumsEngine.params.masterVol = 0.75f;

        kbdA.name = "303-A Keyboard###sound.kbdA";
        seqWinA.name = "303-A Sequencer###sound.seqA";
        ctrlA.name = "303-A Synth###sound.synthA";
        kbdB.name = "303-B Keyboard###sound.kbdB";
        seqWinB.name = "303-B Sequencer###sound.seqB";
        ctrlB.name = "303-B Synth###sound.synthB";
        drumPads.name = "808 Pads###sound.pads";
        drumSeqWin.name = "808 Sequencer###sound.drums";
        drumMix.name = "808 Mixer###sound.mixer";

        kbdA.setSequencer(&voiceA.seq);
        seqWinA.setSequencer(&voiceA.seq);
        ctrlA.setEngine(&voiceA.engine);
        kbdB.setSequencer(&voiceB.seq);
        seqWinB.setSequencer(&voiceB.seq);
        ctrlB.setEngine(&voiceB.engine);
        drumPads.setSequencer(&drumsSeq);
        drumSeqWin.setSequencer(&drumsSeq);
        drumMix.setEngine(&drumsEngine);

        tb303::kit::applyTheme(runtime);
        tb303::kit::registerWith(runtime, kbdA, seqWinA, ctrlA);
        tb303::kit::registerWith(runtime, kbdB, seqWinB, ctrlB);
        tr808::kit::registerWith(runtime, drumPads, drumSeqWin, drumMix);

        runtime.addDefaultLayoutCenterDock(seqWinA.name);
        runtime.addDefaultLayoutCenterDock(seqWinB.name);
        runtime.addDefaultLayoutCenterDock(drumSeqWin.name);
        runtime.addDefaultLayoutRightDock(ctrlA.name);
        runtime.addDefaultLayoutRightDock(ctrlB.name);
        runtime.addDefaultLayoutRightDock(drumMix.name);
        runtime.addDefaultLayoutLeftDock(drumPads.name);

        ofSoundStreamSettings ss;
        ss.setOutListener(this);
        ss.sampleRate = sampleRate;
        ss.bufferSize = bufferSize;
        ss.numOutputChannels = 2;
        ss.numInputChannels = 0;
        m_stream.setup(ss);

        setBpm(128.f);
        voiceA.seq.pattern.setNumSteps(16);
        voiceB.seq.pattern.setNumSteps(16);
        drumsSeq.setNumSteps(16);
        genNoteSet();
        genDrums(tr808::DrumStyle::Straight);
        scheduleNextBreak();
        playAll();
    }

    void close()
    {
        stopAll();
        m_stream.close();
        {
            std::lock_guard<std::mutex> lock(m_pendingMutex);
            pendingNoteOffs.clear();
        }
        voiceA.allNotesOff();
        voiceB.allNotesOff();
    }

    void update()
    {
        playString.update();
        uint32_t bars = m_barsPending.exchange(0, std::memory_order_relaxed);
        while (bars--)
            handleBarBoundary();
    }

    void audioOut(ofSoundBuffer& buffer) override
    {
        const size_t frames = buffer.getNumFrames();
        const int channels = static_cast<int>(buffer.getNumChannels());
        const int n = static_cast<int>(frames);

        // One master tempo — keeps 303 (8ths) and 808 (16ths) locked.
        voiceA.seq.pattern.bpm = m_bpm;
        voiceB.seq.pattern.bpm = m_bpm;
        drumsSeq.pattern.bpm = m_bpm;

        voiceA.seq.updateFromSamples(n, m_sampleRate);
        voiceB.seq.updateFromSamples(n, m_sampleRate);
        drumsSeq.updateFromSamples(n, m_sampleRate);
        tickPendingNoteOffs(n);

        const float drumGain = drumsEngine.params.masterVol;
        for (size_t i = 0; i < frames; ++i) {
            const float acid = voiceA.getSample() + voiceB.getSample();
            const float drums = drumsSynth.getMixedSample() * drumGain;
            const float s = std::tanh(0.55f * acid + 0.70f * drums);
            for (int ch = 0; ch < channels; ++ch)
                buffer[i * channels + ch] = s;
        }
    }

    void setBpm(float bpm)
    {
        bpm = std::clamp(bpm, 40.f, 300.f);
        m_bpm = bpm;
        voiceA.seq.pattern.bpm = bpm;
        voiceB.seq.pattern.bpm = bpm;
        drumsSeq.pattern.bpm = bpm;
    }

    float bpm() const { return m_bpm; }

    void playAll()
    {
        voiceA.seq.play();
        voiceB.seq.play();
        drumsSeq.play();
    }

    void stopAll()
    {
        voiceA.seq.stop();
        voiceB.seq.stop();
        drumsSeq.stop();
    }

    bool anyPlaying() const
    {
        return voiceA.seq.isPlaying() || voiceB.seq.isPlaying() || drumsSeq.isPlaying();
    }

    void genNoteSet()
    {
        noteSetA = tb303::generateNoteSet();
        noteSetB = noteSetA;
        genMelodyA();
        genMelodyB();
    }

    void genMelodyA()
    {
        if (noteSetA.empty()) noteSetA = tb303::generateNoteSet();
        tb303::generateMelody(voiceA.seq.pattern, noteSetA);
        voiceA.seq.pattern.bpm = m_bpm;
    }

    void genMelodyB()
    {
        if (noteSetB.empty()) noteSetB = tb303::generateNoteSet();
        tb303::generateMelody(voiceB.seq.pattern, noteSetB);
        voiceB.seq.pattern.bpm = m_bpm;
    }

    void genDrums(tr808::DrumStyle style = tr808::DrumStyle::Straight)
    {
        drumsSeq.pattern.bpm = m_bpm;
        tr808::generateDrums(drumsSeq.pattern, style);
    }

    uint32_t barCount() const { return m_barCount; }
    uint32_t barsSinceBreak() const { return m_barsAfterBreak; }
    bool inBreak() const { return m_breakActive; }

    void triggerCellHit(int cellIndex, bool isMine)
    {
        static const int notes[] = {36, 38, 41, 43, 46, 48, 51, 53};
        const int note = notes[cellIndex % 8];
        playString.play(isMine ? "mine.wav" : "flag.wav", 0);
        if (isMine) {
            voiceA.noteOn(note, 0.9f, true, false);
            queueNoteOff(&voiceA, 0.14f);
            drumsEngine.trigger(tr808::Inst::BD, 0.9f, true);
        } else {
            voiceB.noteOn(note + 12, 0.75f, false, true);
            queueNoteOff(&voiceB, 0.18f);
            drumsEngine.trigger(tr808::Inst::SD, 0.8f, false);
        }
    }

private:
    ofSoundStream m_stream;
    int m_sampleRate {44100};
    float m_bpm {128.f};

    std::mutex m_pendingMutex;
    std::vector<PendingNoteOff> pendingNoteOffs;

    std::atomic<uint32_t> m_sixteenthCount {0};
    std::atomic<uint32_t> m_barsPending {0};
    uint32_t m_barCount {0};
    uint32_t m_barsAfterBreak {0};
    uint32_t m_breakAfter {0};
    bool m_breakActive {false};

    std::mt19937& rng()
    {
        static std::mt19937 r{std::random_device{}()};
        return r;
    }

    int rnd(int maxExclusive)
    {
        if (maxExclusive <= 0) return 0;
        return std::uniform_int_distribution<int>(0, maxExclusive - 1)(rng());
    }

    bool flip(int pct) { return rnd(100) < pct; }

    void scheduleNextBreak()
    {
        m_breakActive = false;
        m_barsAfterBreak = 0;
        m_breakAfter = 0;
    }

    void scheduleBreak(uint32_t lenBars)
    {
        m_breakActive = true;
        m_breakAfter = m_barCount + lenBars;
        genDrums(tr808::DrumStyle::Break);
    }

    void decideOnBreak()
    {
        const uint32_t bars = m_barsAfterBreak;
        if (!m_breakActive) {
            if      (bars == 28)              scheduleBreak(4);
            else if (bars == 15 && flip(20))  scheduleBreak(1);
            else if (bars == 14 && flip(15))  scheduleBreak(2);
            else if (bars == 13 && flip(15))  scheduleBreak(3);
            else if (bars == 12 && flip(15))  scheduleBreak(4);
            else if (bars ==  7 && flip(15))  scheduleBreak(1);
            else if (bars ==  6 && flip(15))  scheduleBreak(2);
            else if (bars ==  3 && flip(10))  scheduleBreak(1);
            return;
        }

        if (m_barCount >= m_breakAfter) {
            m_breakActive = false;
            m_barsAfterBreak = 0;
            genDrums(flip(10) ? tr808::DrumStyle::Hang : tr808::DrumStyle::Straight);
            if (flip(static_cast<int>(melodRegenProb * 100.f))) genMelodyA();
            if (flip(static_cast<int>(melodRegenProb * 100.f))) genMelodyB();
            if (flip(static_cast<int>(noteSetRegenProb * 100.f))) genNoteSet();
            nudgeParams();
        }
    }

    void handleBarBoundary()
    {
        ++m_barCount;
        if (!m_breakActive)
            ++m_barsAfterBreak;
        decideOnBreak();
    }

    /// Light Vitling-style param motion between breaks.
    void nudgeParams()
    {
        auto nudge = [&](float& v, float lo, float hi) {
            v = std::clamp(v + (rnd(2) ? 0.04f : -0.04f), lo, hi);
        };
        nudge(voiceA.engine.params.cutoff, 0.05f, 0.95f);
        nudge(voiceA.engine.params.resonance, 0.30f, 0.95f);
        nudge(voiceB.engine.params.cutoff, 0.05f, 0.90f);
        nudge(voiceB.engine.params.envMod, 0.20f, 1.0f);
        voiceA.applyParams(voiceA.engine.params);
        voiceB.applyParams(voiceB.engine.params);
        voiceA.engine.notifyParamsChanged();
        voiceB.engine.notifyParamsChanged();
    }

    void queueNoteOff(ofxOpen303* voice, float seconds)
    {
        PendingNoteOff p;
        p.voice = voice;
        p.samplesLeft = std::max(1, static_cast<int>(seconds * static_cast<float>(m_sampleRate)));
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        pendingNoteOffs.push_back(p);
    }

    void tickPendingNoteOffs(int numSamples)
    {
        std::lock_guard<std::mutex> lock(m_pendingMutex);
        for (std::size_t i = 0; i < pendingNoteOffs.size();) {
            pendingNoteOffs[i].samplesLeft -= numSamples;
            if (pendingNoteOffs[i].samplesLeft <= 0) {
                if (pendingNoteOffs[i].voice)
                    pendingNoteOffs[i].voice->noteOff();
                pendingNoteOffs[i] = pendingNoteOffs.back();
                pendingNoteOffs.pop_back();
            } else {
                ++i;
            }
        }
    }
};

} // namespace sound_demo
