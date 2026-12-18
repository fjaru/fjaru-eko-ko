#pragma once

#include "Dots.h"
#include "Timing.h"
#include "dsp/Engine.h"
#include "dsp/SpscRing.h"
#include "dsp/Transport.h"
#include "dsp/TripleBuffer.h"
#include "fjaru_ui/PluginCore.h"

/** fjaru-eko-ko: a delay you place (DESIGN.md). The map's dots are the echoes (dsp/Engine.h). */
class EkoProcessor final : public juce::AudioProcessor,
                           private juce::Timer
{
public:
    /** The sound parameters (the tiles beside the map), DESIGN.md §5. IDs are saved in sessions:
        never rename, only add. Their order is the enum below. */
    static const std::vector<fjaru::ui::params::Sound>& sounds();
    enum SoundIndex { Stretch, Rotate, Width, Feedback, Air, Behind, Falloff, Head, Diffuse, Turns, Step, Order, Size };
    static constexpr int kNumPads = 0; // the map is the surface
    // The column's own parameters.
    static constexpr const char* kGridId = "grid";
    static constexpr const char* kRicochetId = "ricochet";
    static constexpr const char* kStopCutId = "stopCut";
    static const juce::StringArray& gridNames();

    EkoProcessor();
    ~EkoProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void reset() override { pendingClear.store (true); } // fjarudaw's clean stop
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; } // the MOD page follows notes
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return eko::Engine::kMaxSeconds; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& dest) override { core.saveState (dest); }
    void setStateInformation (const void* data, int size) override;

    juce::VST3ClientExtensions* getVST3ClientExtensions() override { return &core.hostLink(); }

    fjaru::ui::PluginCore& getCore() noexcept { return core; }
    Dots& getDots() noexcept { return dots; }
    /** FALLOFF's curve: level (up) by distance from the centre (across, 0..1 = to the map's edge). */
    fjaru::ui::CurveModule& getFalloff() noexcept { return falloffCurve; }
    /** The falloff's starting curve: a gentle fall to about -18 dB at the edge. */
    static std::vector<fjaru::ui::Curve::Point> falloffHome();

    /** What the map shows live (audio thread -> editor). */
    struct Live
    {
        struct Pulse
        {
            juce::int64 at = 0; // the sample it left the centre (on clock)
            float level = 0.0f; // 0..1
        };
        std::array<std::atomic<int>, eko::Engine::kSlots> id {};
        std::array<std::atomic<float>, eko::Engine::kSlots> tap {}, peak {};
        std::atomic<juce::int64> clock { 0 };       // samples processed
        std::atomic<double> secondsPerDistance { 1.0 };
        std::atomic<double> stepPos { 0.0 };        // TURNS: the song in steps, at clock
        std::atomic<double> stepSeconds { 0.25 };
        std::atomic<double> sampleRate { 48000.0 };
        std::atomic<bool> ricochet { false };
        fjaru::dsp::SpscRing<Pulse> pulses { 64 };
    };
    Live& live() noexcept { return liveState; }
    /** The map's timing from the parameters now (message thread). */
    Timing timingNow() const;
    /** Hands the dots to the audio thread now (else the timer does it within ~30 ms). */
    void pushDots();

private:
    /** The dice rolls the dots too: a new constellation on the rings (and a like keeps them). */
    struct DotsRoller final : fjaru::ui::Macros::Rollable
    {
        explicit DotsRoller (EkoProcessor& p) : proc (p) {}
        juce::String rollId() const override { return "dots"; }
        juce::var save() const override;
        void restore (const juce::var&) override;
        void roll (juce::Random&) override;
        EkoProcessor& proc;
    };

    void timerCallback() override { pushDots(); }
    float units (int sound) const noexcept; // a sound parameter as the DSP hears it (mod matrix included)
    int choiceIndex (int sound) const noexcept;

    juce::AudioProcessorValueTreeState apvts;
    fjaru::ui::PluginCore core; // after apvts
    Dots dots { apvts };
    DotsRoller roller { *this };
    fjaru::ui::CurveModule& falloffCurve;
    Live liveState;
    // Hits in the input (for the map's rings): a fast and a slow envelope.
    float envFast = 0.0f, envSlow = 0.0f;
    int sinceHit = 1 << 30;

    eko::Engine engine;
    eko::TransportWatch transport;
    fjaru::dsp::TripleBuffer<eko::DotSet> dotFeed;
    std::vector<Dots::Dot> lastPushed;
    std::atomic<bool> pendingClear { false };
    std::atomic<float>* gridParam = nullptr;
    std::atomic<float>* ricochetParam = nullptr;
    std::atomic<float>* stopCutParam = nullptr;
    double freePhase = 0.0; // the beam's turn while the song is stopped
    int maxBlock = 512;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (EkoProcessor)
};
