#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
PluginWheelProcessor::PluginWheelProcessor()
    : juce::AudioProcessor (makeBuses())
{
    formatManager.addDefaultFormats();

    settingsDir = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                      .getChildFile ("808anarchy")
                      .getChildFile ("PluginWheel");
    settingsDir.createDirectory();

    pluginsFile = settingsDir.getChildFile ("plugins.xml");
    pinsFile    = settingsDir.getChildFile ("pins.txt");
    foldersFile = settingsDir.getChildFile ("folders.txt");

    if (pluginsFile.existsAsFile())
        if (auto xml = juce::XmlDocument::parse (pluginsFile))
            knownList.recreateFromXml (*xml);

    if (pinsFile.existsAsFile())
        pins.addLines (pinsFile.loadFileAsString());
    pins.removeEmptyStrings();

    if (foldersFile.existsAsFile())
        extraFolders.addLines (foldersFile.loadFileAsString());
    extraFolders.removeEmptyStrings();
}

PluginWheelProcessor::~PluginWheelProcessor()
{
    *alive = false;
    scanThread.stopThread (20000);
    loadQueue.clear();
}

//==============================================================================
bool PluginWheelProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

   #if ! JucePlugin_IsSynth
    if (layouts.getMainInputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
   #endif

    return true;
}

void PluginWheelProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    currentBlockSize = juce::jmax (samplesPerBlock, 1);

    {
        const juce::ScopedLock sl (slotLock);
        scratch.setSize (32, currentBlockSize, false, true, false);

        for (auto& s : slots)
        {
            s->plugin->releaseResources();
            s->plugin->setRateAndBufferSizeDetails (currentSampleRate, currentBlockSize);
            s->plugin->prepareToPlay (currentSampleRate, currentBlockSize);
        }
    }

    updateLatency();
}

void PluginWheelProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int mainCh = buffer.getNumChannels();

   #if JucePlugin_IsSynth
    buffer.clear();
   #endif

    const juce::ScopedTryLock stl (slotLock);
    if (! stl.isLocked() || slots.empty())
        return;

    if (numSamples > scratch.getNumSamples() || mainCh < 1)
        return;

    for (auto& s : slots)
    {
        if (s->bypassed.load())
            continue;

        auto& p = *s->plugin;
        const int tin  = p.getTotalNumInputChannels();
        const int tout = p.getTotalNumOutputChannels();
        const int need = juce::jlimit (2, scratch.getNumChannels(), juce::jmax (tin, tout));

        juce::AudioBuffer<float> view (scratch.getArrayOfWritePointers(), need, numSamples);
        view.clear();

        const int copyCh = juce::jmin (2, mainCh);
        for (int ch = 0; ch < copyCh; ++ch)
            view.copyFrom (ch, 0, buffer, ch, 0, numSamples);

        p.processBlock (view, midi);

        if (tout >= 2)
        {
            for (int ch = 0; ch < copyCh; ++ch)
                buffer.copyFrom (ch, 0, view, ch, 0, numSamples);
        }
        else if (tout == 1)
        {
            for (int ch = 0; ch < copyCh; ++ch)
                buffer.copyFrom (ch, 0, view, 0, 0, numSamples);
        }
    }
}

juce::AudioProcessorEditor* PluginWheelProcessor::createEditor()
{
    return new PluginWheelEditor (*this);
}

//==============================================================================
void PluginWheelProcessor::configureLayout (juce::AudioPluginInstance& p)
{
    auto layout = p.getBusesLayout();

    if (p.getBusCount (true) > 0)
        layout.getChannelSet (true, 0) = juce::AudioChannelSet::stereo();
    if (p.getBusCount (false) > 0)
        layout.getChannelSet (false, 0) = juce::AudioChannelSet::stereo();

    for (int i = 1; i < p.getBusCount (true); ++i)
        layout.getChannelSet (true, i) = juce::AudioChannelSet::disabled();
    for (int i = 1; i < p.getBusCount (false); ++i)
        layout.getChannelSet (false, i) = juce::AudioChannelSet::disabled();

    p.setBusesLayout (layout);   // si el plugin no acepta, conserva su layout original
}

void PluginWheelProcessor::updateLatency()
{
    int total = 0;
    {
        const juce::ScopedLock sl (slotLock);
        for (auto& s : slots)
            total += s->plugin->getLatencySamples();
    }
    setLatencySamples (total);
}

void PluginWheelProcessor::openWindow (HostedSlot& s)
{
    if (s.window == nullptr)
    {
        s.window = std::make_unique<PluginWindow> ("PluginWheel | " + s.name, *s.plugin);
    }
    else
    {
        s.window->setVisible (true);
        s.window->toFront (true);
    }
}

//==============================================================================
void PluginWheelProcessor::setStatus (const juce::String& s)
{
    statusMessage = s;
    sendChangeMessage();
}

void PluginWheelProcessor::insertPlugin (const juce::PluginDescription& d)
{
    const int busy = getNumSlots() + (int) loadQueue.size() + (loading ? 1 : 0);
    if (busy >= maxSlots)
    {
        setStatus ("RACK LLENO (MAX 8)");
        return;
    }

    PendingLoad p;
    p.desc = d;
    p.openWindow = true;
    loadQueue.push_back (std::move (p));

    setStatus ("CARGANDO " + d.name.toUpperCase() + "...");
    pumpQueue();
}

void PluginWheelProcessor::pumpQueue()
{
    if (loading || loadQueue.empty())
        return;

    loading = true;
    PendingLoad job = std::move (loadQueue.front());
    loadQueue.pop_front();

    auto aliveFlag = alive;
    const auto desc = job.desc;

    formatManager.createPluginInstanceAsync (desc, currentSampleRate, currentBlockSize,
        [this, aliveFlag, job] (std::unique_ptr<juce::AudioPluginInstance> inst, const juce::String& err)
        {
            if (! *aliveFlag)
                return;

            finishLoad (std::move (inst), err, job);
        });
}

void PluginWheelProcessor::finishLoad (std::unique_ptr<juce::AudioPluginInstance> inst,
                                       const juce::String& error,
                                       PendingLoad job)
{
    loading = false;

    if (inst == nullptr)
    {
        setStatus ("ERROR: " + (error.isNotEmpty() ? error : job.desc.name));
    }
    else
    {
        configureLayout (*inst);
        inst->setRateAndBufferSizeDetails (currentSampleRate, currentBlockSize);

        if (job.state.getSize() > 0)
            inst->setStateInformation (job.state.getData(), (int) job.state.getSize());

        inst->prepareToPlay (currentSampleRate, currentBlockSize);

        auto slot = std::make_shared<HostedSlot>();
        slot->desc = job.desc;
        slot->name = job.desc.name;
        slot->bypassed = job.bypassed;
        slot->plugin = std::move (inst);

        {
            const juce::ScopedLock sl (slotLock);
            slots.push_back (slot);
        }

        updateLatency();

        if (job.openWindow)
            openWindow (*slot);

        setStatus ("INSERTADO: " + slot->name.toUpperCase());
    }

    sendChangeMessage();
    pumpQueue();
}

//==============================================================================
std::vector<SlotInfo> PluginWheelProcessor::getSlotInfos() const
{
    std::vector<SlotInfo> out;
    const juce::ScopedLock sl (slotLock);

    for (auto& s : slots)
    {
        SlotInfo info;
        info.name = s->name;
        info.bypassed = s->bypassed.load();
        info.windowVisible = s->window != nullptr && s->window->isVisible();
        out.push_back (info);
    }

    return out;
}

int PluginWheelProcessor::getNumSlots() const
{
    const juce::ScopedLock sl (slotLock);
    return (int) slots.size();
}

void PluginWheelProcessor::removeSlot (int index)
{
    std::shared_ptr<HostedSlot> removed;

    {
        const juce::ScopedLock sl (slotLock);
        if (index >= 0 && index < (int) slots.size())
        {
            removed = slots[(size_t) index];
            slots.erase (slots.begin() + index);
        }
    }

    removed.reset();   // destruye ventana y plugin en el hilo de mensajes
    updateLatency();
    sendChangeMessage();
}

void PluginWheelProcessor::toggleBypass (int index)
{
    {
        const juce::ScopedLock sl (slotLock);
        if (index >= 0 && index < (int) slots.size())
        {
            auto& s = slots[(size_t) index];
            s->bypassed = ! s->bypassed.load();
        }
    }

    sendChangeMessage();
}

void PluginWheelProcessor::toggleWindow (int index)
{
    std::shared_ptr<HostedSlot> slot;

    {
        const juce::ScopedLock sl (slotLock);
        if (index >= 0 && index < (int) slots.size())
            slot = slots[(size_t) index];
    }

    if (slot == nullptr)
        return;

    if (slot->window != nullptr && slot->window->isVisible())
        slot->window->setVisible (false);
    else
        openWindow (*slot);

    sendChangeMessage();
}

//==============================================================================
std::vector<juce::PluginDescription> PluginWheelProcessor::getPluginTypes() const
{
    std::vector<juce::PluginDescription> out;

    for (const auto& d : knownList.getTypes())
        if (! d.name.startsWithIgnoreCase ("PluginWheel"))
            out.push_back (d);

    return out;
}

juce::StringArray PluginWheelProcessor::getPins() const
{
    const juce::ScopedLock sl (configLock);
    return pins;
}

void PluginWheelProcessor::togglePin (const juce::PluginDescription& d)
{
    {
        const juce::ScopedLock sl (configLock);
        const auto id = d.createIdentifierString();

        if (pins.contains (id))
            pins.removeString (id);
        else
            pins.add (id);

        pinsFile.replaceWithText (pins.joinIntoString ("\n"));
    }

    sendChangeMessage();
}

void PluginWheelProcessor::addExtraFolder (const juce::File& folder)
{
    {
        const juce::ScopedLock sl (configLock);
        const auto path = folder.getFullPathName();

        if (! extraFolders.contains (path))
            extraFolders.add (path);

        foldersFile.replaceWithText (extraFolders.joinIntoString ("\n"));
    }

    setStatus ("CARPETA ANADIDA");
    startScan();
}

void PluginWheelProcessor::startScan()
{
    if (scanThread.isThreadRunning())
        return;

    scanThread.startThread();
}

void PluginWheelProcessor::savePluginList()
{
    if (auto xml = knownList.createXml())
        pluginsFile.replaceWithText (xml->toString());
}

//==============================================================================
void PluginWheelProcessor::ScanThread::run()
{
    auto& o = owner;

    o.scanning = true;
    o.scanDone = 0;
    o.scanTotal = 0;
    o.sendChangeMessage();

    // Si el escaneo anterior se cerro por un plugin que crasheo, lo ponemos en lista negra
    auto marker = o.settingsDir.getChildFile ("scanning.marker");
    auto blacklistFile = o.settingsDir.getChildFile ("blacklist.txt");

    if (marker.existsAsFile())
    {
        const auto bad = marker.loadFileAsString().trim();
        if (bad.isNotEmpty())
            blacklistFile.appendText (bad + "\n");
        marker.deleteFile();
    }

    juce::StringArray blacklist;
    blacklist.addLines (blacklistFile.loadFileAsString());

    juce::VST3PluginFormat format;
    auto paths = format.getDefaultLocationsToSearch();

    {
        const juce::ScopedLock sl (o.configLock);
        for (auto& f : o.extraFolders)
            paths.add (juce::File (f));
    }

    const auto files = format.searchPathsForPlugins (paths, true, true);
    o.scanTotal = files.size();

    for (int i = 0; i < files.size() && ! threadShouldExit(); ++i)
    {
        o.scanDone = i;
        const auto file = files[i];

        if (blacklist.contains (file)
            || juce::File (file).getFileNameWithoutExtension().startsWithIgnoreCase ("PluginWheel"))
            continue;

        marker.replaceWithText (file);

        juce::OwnedArray<juce::PluginDescription> found;
        o.knownList.scanAndAddFile (file, true, found, format);

        marker.deleteFile();
        o.sendChangeMessage();
    }

    o.scanDone = o.scanTotal.load();
    o.savePluginList();
    o.scanning = false;
    o.sendChangeMessage();
}

//==============================================================================
void PluginWheelProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    std::vector<std::shared_ptr<HostedSlot>> copy;
    {
        const juce::ScopedLock sl (slotLock);
        copy = slots;
    }

    juce::XmlElement root ("PLUGINWHEEL");

    for (auto& s : copy)
    {
        auto* e = root.createNewChildElement ("SLOT");
        e->setAttribute ("bypassed", s->bypassed.load() ? 1 : 0);

        if (auto descXml = s->desc.createXml())
            e->addChildElement (descXml.release());

        juce::MemoryBlock mb;
        s->plugin->getStateInformation (mb);
        e->setAttribute ("state", mb.toBase64Encoding());
    }

    copyXmlToBinary (root, destData);
}

void PluginWheelProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));

    if (xml == nullptr || ! xml->hasTagName ("PLUGINWHEEL"))
        return;

    auto loads = std::make_shared<std::vector<PendingLoad>>();

    for (auto* e : xml->getChildWithTagNameIterator ("SLOT"))
    {
        PendingLoad p;
        auto* descXml = e->getFirstChildElement();

        if (descXml == nullptr || ! p.desc.loadFromXml (*descXml))
            continue;

        p.bypassed = e->getIntAttribute ("bypassed") != 0;
        p.state.fromBase64Encoding (e->getStringAttribute ("state"));
        p.openWindow = false;
        loads->push_back (std::move (p));
    }

    auto aliveFlag = alive;

    juce::MessageManager::callAsync ([this, aliveFlag, loads]
    {
        if (! *aliveFlag)
            return;

        std::vector<std::shared_ptr<HostedSlot>> old;
        {
            const juce::ScopedLock sl (slotLock);
            old.swap (slots);
        }
        old.clear();   // destruye los plugins anteriores en el hilo de mensajes

        loadQueue.clear();
        for (auto& l : *loads)
            loadQueue.push_back (l);

        updateLatency();
        sendChangeMessage();
        pumpQueue();
    });
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new PluginWheelProcessor();
}
