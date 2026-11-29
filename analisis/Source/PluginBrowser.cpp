#include "PluginBrowser.h"
#include "PluginEditor.h"

namespace { juce::String u (const char* s) { return juce::String::fromUTF8 (s); } }

PluginBrowser::PluginBrowser()
{
    search.setTextToShowWhenEmpty (u ("Buscar plugin o empresa...  (escribe aquí)"), lab::dim);
    search.setFont (lab::font (16.0f));
    search.setColour (juce::TextEditor::backgroundColourId, lab::frame);
    search.setColour (juce::TextEditor::textColourId, lab::text);
    search.setColour (juce::TextEditor::outlineColourId, lab::edge.brighter (0.3f));
    search.setColour (juce::TextEditor::focusedOutlineColourId, lab::accent);
    search.setColour (juce::CaretComponent::caretColourId, lab::accent);
    search.setIndents (12, 8);
    search.onTextChange = [this] { refilter(); };
    search.onReturnKey = [this] { if (! shown.empty()) pick (juce::jmax (0, pluginList.getSelectedRow())); };
    search.onEscapeKey = [this] { if (search.isEmpty()) { if (onClose) onClose(); } else search.clear(), refilter(); };

    for (auto* l : { &vendorList, &pluginList })
    {
        l->setColour (juce::ListBox::backgroundColourId, lab::frame);
        l->setColour (juce::ListBox::outlineColourId, lab::edge);
        l->setOutlineThickness (1);
        l->setRowHeight (26);
        l->getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, lab::dim.withAlpha (0.6f));
    }
    pluginList.setRowHeight (30);

    loadButton.getProperties().set ("primary", true);
    loadButton.onClick = [this] { pick (pluginList.getSelectedRow()); };
    fileButton.onClick = [this] { if (onBrowseFile) onBrowseFile(); };
    closeButton.onClick = [this] { if (onClose) onClose(); };

    for (auto* c : std::initializer_list<juce::Component*> { &search, &vendorList, &pluginList, &loadButton, &fileButton, &closeButton })
        addAndMakeVisible (c);
    setWantsKeyboardFocus (true);
}

PluginBrowser::~PluginBrowser() = default;

void PluginBrowser::setPlugins (std::vector<PluginEntry> list)
{
    all = std::move (list);
    vendors = PluginList::vendors (all);
    vendors.insert (0, "Todas");
    vendorCounts.assign ((size_t) vendors.size(), 0);
    vendorCounts[0] = (int) all.size();
    for (auto& e : all)
        if (const int i = vendors.indexOf (e.vendor); i > 0) ++vendorCounts[(size_t) i];
    vendorList.updateContent();
    vendorList.selectRow (0, false, true);
    refilter();
}

void PluginBrowser::focusSearch()
{
    search.grabKeyboardFocus();
    search.selectAll();
}

void PluginBrowser::refilter()
{
    const int v = juce::jmax (0, vendorList.getSelectedRow());
    const auto vendor = v > 0 ? vendors[v] : juce::String();
    juce::StringArray words;
    words.addTokens (search.getText().trim(), " ", {});
    words.removeEmptyStrings();

    shown.clear();
    for (int i = 0; i < (int) all.size(); ++i)
    {
        const auto& e = all[(size_t) i];
        if (vendor.isNotEmpty() && e.vendor != vendor) continue;
        const auto hay = e.name + " " + e.vendor;
        bool ok = true;
        for (auto& w : words) ok = ok && hay.containsIgnoreCase (w);
        if (ok) shown.push_back (i);
    }
    pluginList.updateContent();
    pluginList.selectRow (shown.empty() ? -1 : 0);
    pluginList.repaint();
    loadButton.setEnabled (! shown.empty());
    repaint();
}

void PluginBrowser::pick (int row)
{
    if (row < 0 || row >= (int) shown.size()) return;
    if (onPick) onPick (all[(size_t) shown[(size_t) row]].file);
}

bool PluginBrowser::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey) { if (onClose) onClose(); return true; }
    return false;
}

int PluginBrowser::VendorModel::getNumRows() { return owner.vendors.size(); }

void PluginBrowser::VendorModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (selected) { g.setColour (lab::accent.withAlpha (0.85f)); g.fillRect (0, 0, w, h); }
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (10, 0);
    g.setColour (selected ? juce::Colours::white : (row == 0 ? lab::text : lab::text.withAlpha (0.9f)));
    g.setFont (lab::font (13.0f, row == 0 || owner.vendors[row] == "LACH"));
    g.drawText (row == 0 ? u ("TODAS LAS EMPRESAS") : owner.vendors[row], r, juce::Justification::centredLeft, true);
    g.setColour (selected ? juce::Colours::white.withAlpha (0.8f) : lab::dim);
    g.setFont (lab::font (11.0f));
    g.drawText (juce::String (row < (int) owner.vendorCounts.size() ? owner.vendorCounts[(size_t) row] : 0), r, juce::Justification::centredRight, false);
}

void PluginBrowser::PluginModel::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (row >= (int) owner.shown.size()) return;
    const auto& e = owner.all[(size_t) owner.shown[(size_t) row]];
    if (selected) { g.setColour (lab::accent.withAlpha (0.85f)); g.fillRect (0, 0, w, h); }
    else if (row % 2 == 1) { g.setColour (juce::Colours::white.withAlpha (0.025f)); g.fillRect (0, 0, w, h); }
    auto r = juce::Rectangle<int> (0, 0, w, h).reduced (12, 0);
    g.setColour (selected ? juce::Colours::white : lab::text);
    g.setFont (lab::font (14.0f, true));
    g.drawText (e.name, r.withTrimmedRight (220), juce::Justification::centredLeft, true);
    g.setColour (selected ? juce::Colours::white.withAlpha (0.85f) : lab::dim);
    g.setFont (lab::font (12.0f));
    g.drawText (e.vendor + (e.isAU ? "   AU" : "   VST3"), r, juce::Justification::centredRight, true);
}

void PluginBrowser::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.fillRoundedRectangle (r.translated (0, 4), 10.0f);
    g.setColour (lab::card);
    g.fillRoundedRectangle (r, 10.0f);
    g.setColour (lab::accent.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 10.0f, 1.5f);

    g.setColour (lab::accent);
    g.setFont (lab::font (11.0f, true));
    g.drawText (u ("ELIGE EL PLUGIN A ANALIZAR"), juce::Rectangle<int> (20, 14, 400, 16), juce::Justification::centredLeft, false);
    g.setColour (lab::dim);
    g.setFont (lab::font (11.5f));
    g.drawText (juce::String ((int) shown.size()) + " de " + juce::String ((int) all.size()) + u (" plugins  ·  doble clic o ENTER para cargar"),
                juce::Rectangle<int> (getWidth() - 420, 14, 400, 16), juce::Justification::centredRight, false);
    if (shown.empty() && ! all.empty())
    {
        g.setColour (lab::dim);
        g.setFont (lab::font (14.0f));
        g.drawText (u ("Ningún plugin coincide con la búsqueda."), pluginList.getBounds(), juce::Justification::centred, false);
    }
}

void PluginBrowser::resized()
{
    auto r = getLocalBounds().reduced (20).withTrimmedTop (20);
    search.setBounds (r.removeFromTop (40));
    r.removeFromTop (12);
    auto bottom = r.removeFromBottom (40);
    r.removeFromBottom (12);
    vendorList.setBounds (r.removeFromLeft (240));
    r.removeFromLeft (12);
    pluginList.setBounds (r);
    closeButton.setBounds (bottom.removeFromRight (110));
    bottom.removeFromRight (10);
    loadButton.setBounds (bottom.removeFromRight (150));
    fileButton.setBounds (bottom.removeFromLeft (190));
}
