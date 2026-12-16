#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "AlignCore.h"
#include "AlignAnalysis.h"
#include "AlignHub.h"
#include "Params.h"

class SumAlignProcessor : public juce::AudioProcessor,
                          private juce::Timer
{
public:
    SumAlignProcessor();
    ~SumAlignProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    using AudioProcessor::processBlockBypassed;

    void updateTrackProperties (const TrackProperties&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;
    sa::AlignEngine engine;   // the editor reads its meter atomics

    double currentSampleRate() const noexcept { return rate.load(); }
    sa::Settings readSettings() const noexcept;

    // Moves the Delay parameter by a number of samples at the current rate (UI nudge buttons).
    void nudgeDelaySamples (double samples);

    //--- ALIGN (message thread) -----------------------------------------------------------
    // With 2+ SumAlign instances in the session: ALIGN listens to all of them together (session mode).
    // Alone: ALIGN works against the sidechain (pair mode). Press while listening: finish now.
    void alignPressed();
    bool sessionMode() const { return hub != nullptr && hub->numMembers() >= 2; }
    sa::AlignHub::Status hubStatus() const { return hub != nullptr ? hub->getStatus() : sa::AlignHub::Status {}; }
    int  hubMemberId() const noexcept { return hubId; }
    bool isRef() const { return (bool) apvts.state.getProperty ("ref", false); }
    void setRef (bool on);
    // session group: -1 = Auto (by sound + track name), -2 = Off (sits out: buses, effects), 0..7 = A..H
    int  groupSetting() const { return (int) apvts.state.getProperty ("group", -1); }
    void setGroupSetting (int g);
    // session set: -2 = Auto (from the track name: kick / snare / each tom), -1 = none, 0..7 = Set 1..8.
    // A set's tracks line up with each other first, then move as one block.
    int  setSetting() const { return (int) apvts.state.getProperty ("set", sa::AlignHub::kSetAuto); }
    void setSetSetting (int s);

    // Any instance's GROUP / SET / REF, from this window's session list (memberId = a hub member id).
    // The other instance copies the change into its own saved state, so it's kept with the session.
    void setMemberGroup (int memberId, int g);
    void setMemberSet (int memberId, int s);
    void setMemberRef (int memberId, bool on);
    sa::AlignAnalyzer::Status alignStatus() const { return analyzer.getStatus(); }
    bool referenceConnected() const noexcept { return engine.refPresent.load(); }

    // Alternate points from the last ALIGN (sorted by delay). Earlier/Later step through them.
    struct Point { double delayMs; bool invert; double strength; };
    std::vector<Point> alignPoints() const;
    int  currentPointIndex() const;          // the point the current Delay/Polarity sits on, or -1
    void stepPoint (int direction);           // -1 = earlier, +1 = later
    void checkAlign() { timerCallback(); }    // what the timer does (tests call it directly)

private:
    void timerCallback() override;            // applies a finished ALIGN to Delay + Polarity
    void applyPoint (const Point&);
    void storePoints (const std::vector<Point>&);

    sa::AlignAnalyzer analyzer;
    int appliedId = 0;
    std::shared_ptr<sa::AlignHub> hub;   // shared by every SumAlign instance in this process
    int hubId = 0, appliedHubId = 0;
    std::vector<float> capX, capR;            // mono mixes for the capture (sized in prepareToPlay)

    struct Raw { std::atomic<float>* delay {}, * invert {}, * phase {}, * phaseCenter {}; } raw;
    std::atomic<double> rate { 48000.0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SumAlignProcessor)
};
