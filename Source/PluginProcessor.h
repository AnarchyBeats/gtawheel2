#pragma once

#include <juce_audio_utils/juce_audio_utils.h>

#include <atomic>
#include <deque>
#include <memory>
#include <vector>

//==============================================================================
// Ventana flotante para la interfaz de un plugin alojado
class PluginWindow : public juce::DocumentWindow
{
public:
    PluginWindow (const juce::String& title, juce::AudioPluginInstance& plugin)
        : juce::DocumentWindow (title, juce::Colours::black, juce::DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);

        juce::AudioProcessorEditor* ed = nullptr;
        if (plugin.hasEditor())
            ed = plugin.createEditorIfNeeded();
        if (ed == nullptr)
            ed = new juce::GenericAudioProcessorEditor (plugin);

        setContentOwned (ed, true);
        setResizable (ed->isResizable(), false);
        centreWithSize (getWidth(), getHeight());
        setAlwaysOnTop (true);
        setVisible (true);
    }

    void closeButtonPressed() override { setVisible (false); }

private:
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWindow)
};

//==============================================================================
struct HostedSlot
{
    juce::PluginDescription desc;
    juce::String name;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginWindow> window;   // declarada despues del plugin: se destruye antes
    std::atomic<bool> bypassed { false };
};

struct SlotInfo
{
    juce::String name;
    bool bypassed = false;
    bool windowVisible = false;
};

//==============================================================================
class PluginWheelProcessor : public juce::AudioProcessor,
                             public juce::ChangeBroadcaster
{
public:
    static constexpr int maxSlots = 8;

    PluginWheelProcessor();
    ~PluginWheelProcessor() override;

    // AudioProcessor
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Lista de plugins
    std::vector<juce::PluginDescription> getPluginTypes() const;
    juce::StringArray getPins() const;
    void togglePin (const juce::PluginDescription& d);
    void startScan();
    bool isScanning() const { return scanning.load(); }
    int getScanDone() const { return scanDone.load(); }
    int getScanTotal() const { return scanTotal.load(); }
    bool needsFirstScan() const { return ! pluginsFile.existsAsFile(); }
    void addExtraFolder (const juce::File& folder);

    // Rack
    void insertPlugin (const juce::PluginDescription& d);
    std::vector<SlotInfo> getSlotInfos() const;
    int getNumSlots() const;
    void removeSlot (int index);
    void toggleBypass (int index);
    void toggleWindow (int index);

    // Mensajes de estado
    juce::String getStatus() const { return statusMessage; }
    void setStatus (const juce::String& s);
    void clearStatus() { statusMessage = juce::String(); }

private:
    // BusesProperties es un tipo protegido de juce::AudioProcessor: solo se puede
    // nombrar desde DENTRO de una clase derivada (no desde una funcion libre).
    static BusesProperties makeBuses()
    {
        BusesProperties p;
       #if ! JucePlugin_IsSynth
        p = p.withInput ("Input", juce::AudioChannelSet::stereo(), true);
       #endif
        return p.withOutput ("Output", juce::AudioChannelSet::stereo(), true);
    }

    struct PendingLoad
    {
        juce::PluginDescription desc;
        juce::MemoryBlock state;
        bool bypassed = false;
        bool openWindow = false;
    };

    class ScanThread : public juce::Thread
    {
    public:
        explicit ScanThread (PluginWheelProcessor& o) : juce::Thread ("PluginWheelScan"), owner (o) {}
        void run() override;

    private:
        PluginWheelProcessor& owner;
    };

    void pumpQueue();
    void finishLoad (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& error, PendingLoad job);
    void updateLatency();
    void savePluginList();
    static void configureLayout (juce::AudioPluginInstance& p);
    static void openWindow (HostedSlot& s);

    mutable juce::CriticalSection slotLock;
    std::vector<std::shared_ptr<HostedSlot>> slots;
    std::deque<PendingLoad> loadQueue;
    bool loading = false;

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownList;

    mutable juce::CriticalSection configLock;
    juce::StringArray pins;
    juce::StringArray extraFolders;

    juce::File settingsDir, pluginsFile, pinsFile, foldersFile;

    double currentSampleRate = 44100.0;
    int currentBlockSize = 512;
    juce::AudioBuffer<float> scratch;

    std::atomic<bool> scanning { false };
    std::atomic<int> scanDone { 0 };
    std::atomic<int> scanTotal { 0 };

    juce::String statusMessage;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    ScanThread scanThread { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWheelProcessor)
};
