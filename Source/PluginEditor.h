#pragma once

#include "PluginProcessor.h"

#include <functional>
#include <vector>

//==============================================================================
class BrutalLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& backgroundColour,
                               bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int buttonHeight) override;
};

//==============================================================================
class SearchBox : public juce::TextEditor
{
public:
    std::function<bool (const juce::KeyPress&)> onKey;

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (onKey != nullptr && onKey (k))
            return true;

        return juce::TextEditor::keyPressed (k);
    }
};

//==============================================================================
class PluginWheelEditor : public juce::AudioProcessorEditor,
                          private juce::ChangeListener,
                          private juce::Timer
{
public:
    explicit PluginWheelEditor (PluginWheelProcessor& p);
    ~PluginWheelEditor() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d) override;
    bool keyPressed (const juce::KeyPress& key) override;

private:
    struct Item
    {
        juce::PluginDescription desc;
        bool pinned = false;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;

    void refreshItems();
    void updateButtons();
    void setSearchMode (bool on);
    void changePage (int delta);
    void insertItem (const Item& item);
    void insertWheelSlot (int slot);
    bool handleSearchKey (const juce::KeyPress& k);
    void moveSearchSelection (int delta);

    int sectorAt (juce::Point<float> p) const;
    int searchRowAt (juce::Point<float> p) const;
    const Item* itemAt (int slot) const;
    juce::Rectangle<int> searchRowRect (int visibleRow) const;
    juce::Rectangle<int> chainRect (int i) const;
    juce::Rectangle<int> chainBypassRect (juce::Rectangle<int> box) const;
    juce::Rectangle<int> chainRemoveRect (juce::Rectangle<int> box) const;

    void paintWheel (juce::Graphics& g);
    void paintSearch (juce::Graphics& g);
    void paintHints (juce::Graphics& g);
    void paintChain (juce::Graphics& g);
    static void drawThumb (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name);

    PluginWheelProcessor& owner;
    BrutalLookAndFeel laf;

    juce::TextButton efxBtn { "EFECTOS" };
    juce::TextButton instBtn { "INSTRUMENTOS" };
    juce::TextButton prevBtn { "<" };
    juce::TextButton nextBtn { ">" };
    juce::TextButton searchBtn { "BUSCAR" };
    juce::TextButton scanBtn { "SCAN" };
    juce::TextButton folderBtn { "+CARPETA" };
    SearchBox searchBox;

    std::unique_ptr<juce::FileChooser> chooser;

    std::vector<Item> wheelItems;
    std::vector<Item> searchItems;
    std::vector<SlotInfo> slotInfos;

    int category = 0;      // 0 = efectos, 1 = instrumentos
    int page = 0;
    int pageCount = 1;
    int hovered = -1;
    bool searchMode = false;
    int searchSel = 0;
    int searchScroll = 0;

    juce::Point<float> wheelCentre { 380.0f, 330.0f };
    float wheelR = 245.0f;
    float innerR = 88.0f;
    juce::Rectangle<int> searchPanel { 60, 70, 640, 526 };

    static constexpr int visibleRows = 9;
    static constexpr int rowH = 42;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginWheelEditor)
};
