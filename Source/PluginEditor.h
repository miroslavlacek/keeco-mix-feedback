#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "dsp/SpectrumAnalyzer.h"

class MixSightEditor : public juce::AudioProcessorEditor,
                               public juce::FileDragAndDropTarget,
                               private juce::Timer
{
public:
    explicit MixSightEditor (MixSightProcessor&);
    ~MixSightEditor() override;

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;

    // Drop an audio file anywhere on the window = learn it as the reference.
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dragOver = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;

    void paintHeader (juce::Graphics&, juce::Rectangle<int>);
    void paintLoudness (juce::Graphics&, juce::Rectangle<int>);
    void paintDynamics (juce::Graphics&, juce::Rectangle<int>);
    void paintStereo (juce::Graphics&, juce::Rectangle<int>);
    void paintSpectrum (juce::Graphics&, juce::Rectangle<int>);
    void paintBands (juce::Graphics&, juce::Rectangle<int>);
    void paintAlerts (juce::Graphics&, juce::Rectangle<int>);
    void paintChat (juce::Graphics&, juce::Rectangle<int>);
    void paintHelp (juce::Graphics&, juce::Rectangle<int>);
    void addZone (juce::Rectangle<int> r, int key) { helpZones.push_back ({ r, key }); }
    void paintOverview (juce::Graphics&, juce::Rectangle<int>);
    enum class Tab { insights, overview, chat };
    void showTab (Tab);
    void refreshVersionList();
    void onReportProblem();
    void chooseReferenceFile();
    void sendChat();
    void refreshChatView (bool force);
    void updateChatControls();
    void applyLanguage();

    void refreshReferenceList();
    void onReferenceChosen();
    void toggleLearning();
    void copySummaries();

    MixSightProcessor& proc;
    kmf::SpectrumAnalyzer spectrum;
    std::vector<float> fifoL, fifoR;
    double lastTick = 0.0;

    kmf::MixAnalyzer::Meters m {};
    bool wasPlaying = false, learning = false;
    std::vector<float> history;            // short-term LUFS every 100 ms since playback start
    double lastHistorySec = -1.0;


    // layout
    int statusWidth = 200;
    juce::Rectangle<int> headerArea, loudArea, dynArea, stereoArea, spectrumArea, bandsArea, alertsArea;

    juce::TextButton modeStereo { "Stereo" }, modeMid { "Mid" }, modeSide { "Side" };
    juce::ComboBox referenceBox, modeBox;
    juce::TextEditor referenceName;
    juce::TextButton learnButton;
    juce::TextButton copyButton;
    juce::TextButton clearButton;
    juce::TextButton languageButton;       // SK/EN
    int languageShown = -1;

    // Beginner explanations shown in the left-bottom panel for whatever is under the mouse.
    struct HelpZone { juce::Rectangle<int> area; int key; };
    std::vector<HelpZone> helpZones;          // rebuilt on every paint
    int hoverHelp = -1;
    juce::Rectangle<int> helpArea;

    // AI chat (Antigravity)
    Tab tab = Tab::insights;
    int chatVersionShown = -1;
    juce::Rectangle<int> chatStatusArea;
    juce::TextButton tabInsights, tabOverview, tabChat, reportButton { "AI chat" };
    juce::TextEditor chatView, chatInput;
    juce::TextButton sendButton;
    juce::TextButton newChatButton;
    juce::TextButton allowButton;   // next setup step
    juce::TextButton accountButton;
    juce::TextEditor genreEditor;
    int setupRefreshTicks = 0;
    void onSetupButton();

    // whole track + mix versions
    juce::TextButton saveVersionButton, deleteVersionButton;
    juce::ComboBox compareBox;
    juce::Rectangle<int> gridArea;                 // cells of the overview, for the mouse
    int gridColumns = 0, hoverColumn = -1;
    bool dragOver = false;
    int referenceListShown = 0;
    std::unique_ptr<juce::FileChooser> chooser;

    // updates
    juce::TextButton updateButton;
    bool updateNoted = false;
    void onUpdateButton();
    void updateUpdateButton();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MixSightEditor)
};
