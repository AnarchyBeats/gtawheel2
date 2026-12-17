#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace
{
    const juce::Colour limeCol { 0xffd9ff2e };
    const juce::Colour inkCol  { 0xff0b0b0b };
    const juce::Colour bgCol   { 0xff17171c };
    const juce::Colour barCol  { 0xff222228 };
    const juce::Colour greyCol { 0xff8a8a93 };

    juce::Font fnt (float h, bool bold = true)
    {
        return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain));
    }

    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;
}

//==============================================================================
void BrutalLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b,
                                              const juce::Colour& backgroundColour,
                                              bool shouldDrawButtonAsHighlighted,
                                              bool shouldDrawButtonAsDown)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    auto col = backgroundColour;

    if (shouldDrawButtonAsDown)
        col = col.darker (0.25f);
    else if (shouldDrawButtonAsHighlighted)
        col = col.brighter (0.15f);

    g.setColour (col);
    g.fillRect (r);
    g.setColour (inkCol);
    g.drawRect (r, 2.0f);
}

juce::Font BrutalLookAndFeel::getTextButtonFont (juce::TextButton&, int)
{
    return fnt (13.0f);
}

//==============================================================================
PluginWheelEditor::PluginWheelEditor (PluginWheelProcessor& p)
    : juce::AudioProcessorEditor (p), owner (p)
{
    setLookAndFeel (&laf);
    setSize (760, 820);
    setWantsKeyboardFocus (true);

    for (auto* b : { &efxBtn, &instBtn, &prevBtn, &nextBtn, &searchBtn, &scanBtn, &folderBtn })
    {
        addAndMakeVisible (*b);
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
    }

    addChildComponent (searchBox);
    searchBox.setFont (fnt (18.0f));
    searchBox.setTextToShowWhenEmpty ("Buscar plugin...", greyCol);
    searchBox.setColour (juce::TextEditor::backgroundColourId, juce::Colours::white);
    searchBox.setColour (juce::TextEditor::textColourId, inkCol);
    searchBox.setColour (juce::TextEditor::outlineColourId, inkCol);
    searchBox.setColour (juce::TextEditor::focusedOutlineColourId, inkCol);
    searchBox.setColour (juce::CaretComponent::caretColourId, inkCol);
    searchBox.setIndents (10, 8);
    searchBox.onKey = [this] (const juce::KeyPress& k) { return handleSearchKey (k); };
    searchBox.onTextChange = [this]
    {
        searchSel = 0;
        searchScroll = 0;
        refreshItems();
        repaint();
    };

    efxBtn.onClick = [this] { category = 0; page = 0; refreshItems(); updateButtons(); repaint(); };
    instBtn.onClick = [this] { category = 1; page = 0; refreshItems(); updateButtons(); repaint(); };
    prevBtn.onClick = [this] { changePage (-1); };
    nextBtn.onClick = [this] { changePage (1); };
    searchBtn.onClick = [this] { setSearchMode (! searchMode); };
    scanBtn.onClick = [this] { owner.startScan(); };

    folderBtn.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Elige una carpeta con tus plugins VST3");
        juce::Component::SafePointer<PluginWheelEditor> safe (this);

        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe] (const juce::FileChooser& fc)
                              {
                                  if (safe == nullptr)
                                      return;

                                  auto f = fc.getResult();
                                  if (f.isDirectory())
                                      safe->owner.addExtraFolder (f);
                              });
    };

    owner.addChangeListener (this);
    refreshItems();
    slotInfos = owner.getSlotInfos();
    updateButtons();

    if (owner.needsFirstScan() && ! owner.isScanning())
        owner.startScan();
}

PluginWheelEditor::~PluginWheelEditor()
{
    owner.removeChangeListener (this);
    stopTimer();
    setLookAndFeel (nullptr);
}

//==============================================================================
void PluginWheelEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshItems();
    slotInfos = owner.getSlotInfos();
    updateButtons();

    if (owner.getStatus().isNotEmpty())
        startTimer (3500);

    repaint();
}

void PluginWheelEditor::timerCallback()
{
    stopTimer();
    owner.clearStatus();
    repaint();
}

void PluginWheelEditor::resized()
{
    efxBtn.setBounds (14, 10, 108, 36);
    instBtn.setBounds (128, 10, 140, 36);
    prevBtn.setBounds (286, 10, 34, 36);
    nextBtn.setBounds (404, 10, 34, 36);
    searchBtn.setBounds (456, 10, 84, 36);
    scanBtn.setBounds (546, 10, 64, 36);
    folderBtn.setBounds (616, 10, 100, 36);

    searchBox.setBounds (searchPanel.getX() + 16, searchPanel.getY() + 22, searchPanel.getWidth() - 32, 36);
}

void PluginWheelEditor::updateButtons()
{
    auto style = [] (juce::TextButton& b, bool active)
    {
        b.setColour (juce::TextButton::buttonColourId, active ? limeCol : juce::Colours::white);
        b.setColour (juce::TextButton::textColourOffId, inkCol);
        b.setColour (juce::TextButton::textColourOnId, inkCol);
    };

    style (efxBtn, category == 0);
    style (instBtn, category == 1);
    style (searchBtn, searchMode);
    style (prevBtn, false);
    style (nextBtn, false);
    style (scanBtn, owner.isScanning());
    style (folderBtn, false);
}

//==============================================================================
void PluginWheelEditor::refreshItems()
{
    const auto types = owner.getPluginTypes();
    const auto pins = owner.getPins();

    std::vector<Item> all;
    all.reserve (types.size());

    for (const auto& d : types)
    {
        Item it;
        it.desc = d;
        it.pinned = pins.contains (d.createIdentifierString());
        all.push_back (it);
    }

    std::sort (all.begin(), all.end(), [] (const Item& a, const Item& b)
    {
        if (a.pinned != b.pinned)
            return a.pinned;

        return a.desc.name.compareIgnoreCase (b.desc.name) < 0;
    });

    wheelItems.clear();
    for (const auto& it : all)
        if (it.desc.isInstrument == (category == 1))
            wheelItems.push_back (it);

    pageCount = juce::jmax (1, (int) ((wheelItems.size() + 7) / 8));
    page = juce::jlimit (0, pageCount - 1, page);

    searchItems.clear();
    const auto query = searchBox.getText().trim();

    for (const auto& it : all)
    {
        if (query.isEmpty()
            || it.desc.name.containsIgnoreCase (query)
            || it.desc.manufacturerName.containsIgnoreCase (query))
            searchItems.push_back (it);
    }

    const int n = (int) searchItems.size();
    searchSel = juce::jlimit (0, juce::jmax (0, n - 1), searchSel);
    searchScroll = juce::jlimit (0, juce::jmax (0, n - visibleRows), searchScroll);
}

const PluginWheelEditor::Item* PluginWheelEditor::itemAt (int slot) const
{
    const int idx = page * 8 + slot;
    if (slot >= 0 && idx < (int) wheelItems.size())
        return &wheelItems[(size_t) idx];

    return nullptr;
}

void PluginWheelEditor::changePage (int delta)
{
    page = juce::jlimit (0, pageCount - 1, page + delta);
    hovered = -1;
    repaint();
}

void PluginWheelEditor::setSearchMode (bool on)
{
    searchMode = on;
    searchBox.setVisible (on);
    hovered = -1;

    if (on)
    {
        searchBox.grabKeyboardFocus();
        refreshItems();
    }
    else
    {
        grabKeyboardFocus();
    }

    updateButtons();
    repaint();
}

void PluginWheelEditor::insertItem (const Item& item)
{
    const auto d = item.desc;

    if (searchMode)
        setSearchMode (false);

    owner.insertPlugin (d);
}

void PluginWheelEditor::insertWheelSlot (int slot)
{
    if (auto* it = itemAt (slot))
        insertItem (*it);
}

bool PluginWheelEditor::handleSearchKey (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey || k == juce::KeyPress::tabKey)
    {
        setSearchMode (false);
        return true;
    }

    if (k == juce::KeyPress::downKey) { moveSearchSelection (1); return true; }
    if (k == juce::KeyPress::upKey)   { moveSearchSelection (-1); return true; }

    if (k == juce::KeyPress::returnKey)
    {
        if (searchSel >= 0 && searchSel < (int) searchItems.size())
        {
            const Item it = searchItems[(size_t) searchSel];
            insertItem (it);
        }
        return true;
    }

    return false;
}

void PluginWheelEditor::moveSearchSelection (int delta)
{
    const int n = (int) searchItems.size();
    if (n == 0)
        return;

    searchSel = juce::jlimit (0, n - 1, searchSel + delta);

    if (searchSel < searchScroll)
        searchScroll = searchSel;
    else if (searchSel >= searchScroll + visibleRows)
        searchScroll = searchSel - visibleRows + 1;

    repaint();
}

//==============================================================================
int PluginWheelEditor::sectorAt (juce::Point<float> p) const
{
    const auto d = p - wheelCentre;
    const float dist = d.getDistanceFromOrigin();

    if (dist < innerR || dist > wheelR)
        return -1;

    float ang = std::atan2 (d.x, -d.y);
    if (ang < 0.0f)
        ang += kTwoPi;

    const float step = kTwoPi / 8.0f;
    return ((int) std::floor ((ang + step * 0.5f) / step)) % 8;
}

juce::Rectangle<int> PluginWheelEditor::searchRowRect (int visibleRow) const
{
    return { searchPanel.getX() + 16, searchPanel.getY() + 70 + visibleRow * (rowH + 4),
             searchPanel.getWidth() - 32, rowH };
}

int PluginWheelEditor::searchRowAt (juce::Point<float> p) const
{
    for (int k = 0; k < visibleRows; ++k)
    {
        const int idx = searchScroll + k;
        if (idx >= (int) searchItems.size())
            break;

        if (searchRowRect (k).toFloat().contains (p))
            return idx;
    }

    return -1;
}

juce::Rectangle<int> PluginWheelEditor::chainRect (int i) const
{
    return { 23 + i * 90, 664, 84, 138 };
}

juce::Rectangle<int> PluginWheelEditor::chainBypassRect (juce::Rectangle<int> box) const
{
    return { box.getX() + 6, box.getBottom() - 32, 34, 26 };
}

juce::Rectangle<int> PluginWheelEditor::chainRemoveRect (juce::Rectangle<int> box) const
{
    return { box.getRight() - 40, box.getBottom() - 32, 34, 26 };
}

//==============================================================================
void PluginWheelEditor::mouseMove (const juce::MouseEvent& e)
{
    if (searchMode)
    {
        const int h = searchRowAt (e.position);
        if (h >= 0 && h != searchSel)
        {
            searchSel = h;
            repaint();
        }
        return;
    }

    const int s = sectorAt (e.position);
    if (s != hovered)
    {
        hovered = s;
        repaint();
    }
}

void PluginWheelEditor::mouseExit (const juce::MouseEvent&)
{
    if (hovered != -1)
    {
        hovered = -1;
        repaint();
    }
}

void PluginWheelEditor::mouseDown (const juce::MouseEvent& e)
{
    const auto p = e.position;
    const bool right = e.mods.isPopupMenu();

    // Rack
    for (int i = 0; i < PluginWheelProcessor::maxSlots; ++i)
    {
        const auto box = chainRect (i);
        if (! box.toFloat().contains (p))
            continue;

        if (i < (int) slotInfos.size())
        {
            if (chainBypassRect (box).toFloat().contains (p))
                owner.toggleBypass (i);
            else if (chainRemoveRect (box).toFloat().contains (p))
                owner.removeSlot (i);
            else
                owner.toggleWindow (i);
        }
        return;
    }

    if (searchMode)
    {
        const int idx = searchRowAt (p);
        if (idx >= 0)
        {
            const Item it = searchItems[(size_t) idx];
            if (right)
            {
                owner.togglePin (it.desc);
            }
            else
            {
                insertItem (it);
            }
        }
        return;
    }

    grabKeyboardFocus();

    const int s = sectorAt (p);
    if (s < 0)
        return;

    if (auto* it = itemAt (s))
    {
        if (right)
        {
            const auto d = it->desc;
            owner.togglePin (d);
        }
        else
        {
            insertWheelSlot (s);
        }
    }
}

void PluginWheelEditor::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& d)
{
    if (std::abs (d.deltaY) < 0.001f)
        return;

    if (searchMode)
        moveSearchSelection (d.deltaY > 0.0f ? -1 : 1);
    else
        changePage (d.deltaY > 0.0f ? -1 : 1);
}

bool PluginWheelEditor::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::tabKey)
    {
        setSearchMode (! searchMode);
        return true;
    }

    if (searchMode)
    {
        if (key == juce::KeyPress::escapeKey)
        {
            setSearchMode (false);
            return true;
        }
        return false;
    }

    const auto ch = key.getTextCharacter();
    if (ch >= '1' && ch <= '8')
    {
        insertWheelSlot ((int) (ch - '1'));
        return true;
    }

    if (key == juce::KeyPress::returnKey && hovered >= 0)
    {
        insertWheelSlot (hovered);
        return true;
    }

    if (key == juce::KeyPress::leftKey)  { changePage (-1); return true; }
    if (key == juce::KeyPress::rightKey) { changePage (1);  return true; }

    return false;
}

//==============================================================================
void PluginWheelEditor::drawThumb (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name)
{
    const float hue = (float) (((juce::uint32) name.hashCode()) % 360u) / 360.0f;

    g.setColour (juce::Colour::fromHSV (hue, 0.45f, 0.26f, 1.0f));
    g.fillRect (r);

    auto strip = r;
    auto bottom = strip.removeFromBottom (7.0f);
    g.setColour (juce::Colour::fromHSV (hue, 0.75f, 0.95f, 1.0f));
    g.fillRect (bottom);

    g.setColour (juce::Colours::white);
    g.setFont (fnt (r.getHeight() * 0.42f));
    g.drawText (name.substring (0, 2).toUpperCase(), r.toNearestInt(), juce::Justification::centred, false);

    g.setColour (inkCol);
    g.drawRect (r, 2.0f);
}

void PluginWheelEditor::paint (juce::Graphics& g)
{
    g.fillAll (bgCol);

    // barra superior
    g.setColour (barCol);
    g.fillRect (0, 0, getWidth(), 56);
    g.setColour (inkCol);
    g.fillRect (0, 56, getWidth(), 3);

    // etiqueta de pagina
    g.setColour (limeCol);
    g.setFont (fnt (14.0f));
    g.drawText ("VOL " + juce::String (page + 1) + "/" + juce::String (pageCount),
                juce::Rectangle<int> (320, 10, 84, 36), juce::Justification::centred, false);

    if (searchMode)
        paintSearch (g);
    else
        paintWheel (g);

    paintHints (g);
    paintChain (g);
}

void PluginWheelEditor::paintWheel (juce::Graphics& g)
{
    const float R = wheelR;
    const float r = innerR;
    const auto c = wheelCentre;
    const float step = kTwoPi / 8.0f;

    // sombra y aro exterior
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (c.x - R + 8.0f, c.y - R + 10.0f, R * 2.0f, R * 2.0f);
    g.setColour (inkCol);
    g.fillEllipse (c.x - R - 6.0f, c.y - R - 6.0f, R * 2.0f + 12.0f, R * 2.0f + 12.0f);

    // sectores
    for (int i = 0; i < 8; ++i)
    {
        const float a0 = ((float) i - 0.5f) * step;
        const float a1 = ((float) i + 0.5f) * step;

        juce::Path p;
        p.addPieSegment (c.x - R, c.y - R, R * 2.0f, R * 2.0f, a0, a1, r / R);

        const bool hot = (i == hovered) && itemAt (i) != nullptr;
        g.setColour (hot ? limeCol : juce::Colours::white);
        g.fillPath (p);
        g.setColour (inkCol);
        g.strokePath (p, juce::PathStrokeType (3.0f));
    }

    // contenido de cada sector
    for (int i = 0; i < 8; ++i)
    {
        const float theta = (float) i * step;
        const juce::Point<float> dir (std::sin (theta), -std::cos (theta));
        const auto* it = itemAt (i);

        // numero (insignia)
        const auto badgeC = c + dir * (R - 16.0f);
        const auto badge = juce::Rectangle<float> (28.0f, 28.0f).withCentre (badgeC);
        g.setColour (juce::Colours::white);
        g.fillRect (badge);
        g.setColour (inkCol);
        g.drawRect (badge, 2.5f);
        g.setFont (fnt (15.0f));
        g.drawText (juce::String (i + 1), badge.toNearestInt(), juce::Justification::centred, false);

        if (it == nullptr)
        {
            g.setColour (greyCol.withAlpha (0.6f));
            g.setFont (fnt (12.0f));
            const auto mid = c + dir * (R * 0.66f);
            g.drawText ("VACIO", juce::Rectangle<float> (100.0f, 20.0f).withCentre (mid).toNearestInt(),
                        juce::Justification::centred, false);
            continue;
        }

        if (it->pinned)
        {
            const auto pin = juce::Rectangle<float> (12.0f, 12.0f).withCentre (badge.getTopRight() + juce::Point<float> (-2.0f, 2.0f));
            g.setColour (limeCol);
            g.fillRect (pin);
            g.setColour (inkCol);
            g.drawRect (pin, 2.0f);
        }

        const auto mid = c + dir * (R * 0.66f);
        const auto thumb = juce::Rectangle<float> (86.0f, 54.0f).withCentre (mid + juce::Point<float> (0.0f, -10.0f));
        drawThumb (g, thumb, it->desc.name);

        g.setColour (inkCol);
        g.setFont (fnt (13.0f));
        g.drawFittedText (it->desc.name.toUpperCase(),
                          juce::Rectangle<float> (112.0f, 32.0f).withCentre (mid + juce::Point<float> (0.0f, 36.0f)).toNearestInt(),
                          juce::Justification::centred, 2);
    }

    // centro
    g.setColour (inkCol);
    g.fillEllipse (c.x - r, c.y - r, r * 2.0f, r * 2.0f);

    const auto inner = juce::Rectangle<float> (r * 2.0f - 24.0f, r * 2.0f).withCentre (c).toNearestInt();
    const auto* hot = itemAt (hovered);

    if (hot != nullptr)
    {
        g.setColour (greyCol);
        g.setFont (fnt (11.0f));
        g.drawText ("CLIC O ENTER PARA INSERTAR", inner.withY (inner.getY() + 36).withHeight (16),
                    juce::Justification::centred, false);

        g.setColour (limeCol);
        g.setFont (fnt (22.0f));
        g.drawFittedText (hot->desc.name.toUpperCase(), inner.withY ((int) (c.y - 22.0f)).withHeight (50),
                          juce::Justification::centred, 2);

        g.setColour (juce::Colours::white);
        g.setFont (fnt (11.0f));
        g.drawText ("> RACK " + juce::String (owner.getNumSlots()) + "/" + juce::String (PluginWheelProcessor::maxSlots),
                    inner.withY ((int) c.y + 34).withHeight (16), juce::Justification::centred, false);
    }
    else
    {
        g.setColour (limeCol);
        g.setFont (fnt (20.0f));
        g.drawFittedText (category == 0 ? "EFECTOS" : "INSTRUMENTOS",
                          inner.withY ((int) c.y - 30).withHeight (30), juce::Justification::centred, 1);

        g.setColour (greyCol);
        g.setFont (fnt (11.0f));
        const juce::String info = wheelItems.empty() ? juce::String ("SIN PLUGINS - PULSA SCAN")
                                                     : juce::String ((int) wheelItems.size()) + " PLUGINS";
        g.drawFittedText (info, inner.withY ((int) c.y + 2).withHeight (30), juce::Justification::centred, 2);
    }
}

void PluginWheelEditor::paintSearch (juce::Graphics& g)
{
    auto panel = searchPanel.toFloat();

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRect (panel.translated (8.0f, 10.0f));
    g.setColour (juce::Colours::white);
    g.fillRect (panel);
    g.setColour (inkCol);
    g.drawRect (panel, 3.0f);

    g.setColour (greyCol);
    g.setFont (fnt (11.0f));
    g.drawText ("BUSCADOR_", juce::Rectangle<int> (searchPanel.getX() + 16, searchPanel.getY() + 4, 200, 16),
                juce::Justification::centredLeft, false);

    for (int k = 0; k < visibleRows; ++k)
    {
        const int idx = searchScroll + k;
        if (idx >= (int) searchItems.size())
            break;

        const auto& it = searchItems[(size_t) idx];
        const auto row = searchRowRect (k).toFloat();
        const bool sel = (idx == searchSel);

        g.setColour (sel ? limeCol : juce::Colours::white);
        g.fillRect (row);
        g.setColour (inkCol);
        g.drawRect (row, 2.0f);

        drawThumb (g, juce::Rectangle<float> (row.getX() + 6.0f, row.getY() + 6.0f, 44.0f, row.getHeight() - 12.0f), it.desc.name);

        g.setColour (inkCol);
        g.setFont (fnt (16.0f));
        g.drawText (it.desc.name.toUpperCase(),
                    juce::Rectangle<int> ((int) row.getX() + 58, (int) row.getY() + 3, 330, 20),
                    juce::Justification::centredLeft, true);

        g.setColour (sel ? inkCol.withAlpha (0.7f) : greyCol);
        g.setFont (fnt (11.0f, false));
        g.drawText (it.desc.manufacturerName.toUpperCase(),
                    juce::Rectangle<int> ((int) row.getX() + 58, (int) row.getY() + 23, 330, 14),
                    juce::Justification::centredLeft, true);

        // etiquetas a la derecha
        auto tagArea = row.reduced (6.0f);
        auto drawTag = [&g, &tagArea, sel] (const juce::String& text, float w)
        {
            auto t = tagArea.removeFromRight (w);
            tagArea.removeFromRight (6.0f);
            g.setColour (sel ? inkCol : juce::Colours::white);
            g.fillRect (t);
            g.setColour (inkCol);
            g.drawRect (t, 2.0f);
            g.setColour (sel ? limeCol : inkCol);
            g.setFont (fnt (10.0f));
            g.drawText (text, t.toNearestInt(), juce::Justification::centred, false);
        };

        drawTag ("VST3", 48.0f);
        drawTag (it.desc.isInstrument ? "INSTR" : "EFECTO", 60.0f);
        if (it.pinned)
            drawTag ("FIJO", 46.0f);
    }

    g.setColour (greyCol);
    g.setFont (fnt (11.0f));
    g.drawText (juce::String ((int) searchItems.size()) + " RESULTADOS    ARRIBA/ABAJO ELIGE    ENTER INSERTA    CLIC DER. FIJA    ESC CIERRA",
                juce::Rectangle<int> (searchPanel.getX() + 16, searchPanel.getBottom() - 24, searchPanel.getWidth() - 32, 18),
                juce::Justification::centredLeft, true);
}

void PluginWheelEditor::paintHints (juce::Graphics& g)
{
    const juce::Rectangle<int> bar (80, 606, 600, 34);

    g.setColour (inkCol);
    g.fillRect (bar);

    juce::String text;
    juce::Colour col = juce::Colours::white;

    if (owner.isScanning())
    {
        text = "ESCANEANDO PLUGINS " + juce::String (owner.getScanDone()) + "/" + juce::String (owner.getScanTotal()) + " ...";
        col = limeCol;
    }
    else if (owner.getStatus().isNotEmpty())
    {
        text = owner.getStatus();
        col = limeCol;
    }
    else if (searchMode)
    {
        text = "ESCRIBE PARA FILTRAR   -   ENTER INSERTA   -   TAB VUELVE A LA RUEDA";
    }
    else
    {
        text = "1-8 O CLIC   -   CLIC DER. FIJA   -   FLECHAS PAGINA   -   TAB BUSCA";
    }

    g.setColour (col);
    g.setFont (fnt (12.0f));
    g.drawText (text, bar, juce::Justification::centred, true);
}

void PluginWheelEditor::paintChain (juce::Graphics& g)
{
    g.setColour (limeCol);
    g.setFont (fnt (12.0f));
    g.drawText ("RACK  -  CLIC = ABRIR / CERRAR VENTANA   B = BYPASS   X = QUITAR",
                juce::Rectangle<int> (23, 644, 714, 16), juce::Justification::centredLeft, false);

    for (int i = 0; i < PluginWheelProcessor::maxSlots; ++i)
    {
        const auto box = chainRect (i);
        const auto r = box.toFloat();

        if (i >= (int) slotInfos.size())
        {
            g.setColour (barCol);
            g.fillRect (r);
            g.setColour (greyCol.withAlpha (0.5f));
            g.drawRect (r, 2.0f);
            g.setFont (fnt (20.0f));
            g.drawText (juce::String (i + 1), box, juce::Justification::centred, false);
            continue;
        }

        const auto& info = slotInfos[(size_t) i];

        juce::Colour fill = info.windowVisible ? limeCol : juce::Colours::white;
        if (info.bypassed)
            fill = juce::Colour (0xffb9b9bf);

        g.setColour (fill);
        g.fillRect (r);
        g.setColour (inkCol);
        g.drawRect (r, 3.0f);

        g.setFont (fnt (11.0f));
        g.drawText (juce::String (i + 1), juce::Rectangle<int> (box.getX() + 6, box.getY() + 4, 20, 14),
                    juce::Justification::centredLeft, false);

        g.setFont (fnt (13.0f));
        g.drawFittedText (info.name.toUpperCase(),
                          juce::Rectangle<int> (box.getX() + 6, box.getY() + 22, box.getWidth() - 12, box.getHeight() - 60),
                          juce::Justification::centred, 4);

        // boton bypass
        const auto bp = chainBypassRect (box).toFloat();
        g.setColour (info.bypassed ? inkCol : juce::Colours::white);
        g.fillRect (bp);
        g.setColour (inkCol);
        g.drawRect (bp, 2.0f);
        g.setColour (info.bypassed ? limeCol : inkCol);
        g.setFont (fnt (13.0f));
        g.drawText ("B", bp.toNearestInt(), juce::Justification::centred, false);

        // boton quitar
        const auto rm = chainRemoveRect (box).toFloat();
        g.setColour (juce::Colours::white);
        g.fillRect (rm);
        g.setColour (inkCol);
        g.drawRect (rm, 2.0f);
        g.setFont (fnt (13.0f));
        g.drawText ("X", rm.toNearestInt(), juce::Justification::centred, false);
    }
}
