#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginList.h"

/** The plugin browser (opens with CARGAR PLUGIN): a search box, the companies on the left
    and the plugins A-Z on the right. Click a plugin twice (or CARGAR) to load it. */
class PluginBrowser : public juce::Component
{
public:
    PluginBrowser();
    ~PluginBrowser() override;

    /** Fills the lists (call before showing it). */
    void setPlugins (std::vector<PluginEntry>);
    void focusSearch();

    std::function<void (const juce::File&)> onPick;
    std::function<void()> onBrowseFile, onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;

    // For the tests.
    void setSearchText (const juce::String& t) { search.setText (t, false); refilter(); }
    void selectVendor (int row) { vendorList.selectRow (row); }
    int getNumShown() const { return (int) shown.size(); }
    juce::String getShownName (int i) const { return i < (int) shown.size() ? all[(size_t) shown[(size_t) i]].name : juce::String(); }

private:
    struct VendorModel : public juce::ListBoxModel
    {
        explicit VendorModel (PluginBrowser& b) : owner (b) {}
        int getNumRows() override;
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        void selectedRowsChanged (int) override { owner.refilter(); }
        PluginBrowser& owner;
    };
    struct PluginModel : public juce::ListBoxModel
    {
        explicit PluginModel (PluginBrowser& b) : owner (b) {}
        int getNumRows() override { return (int) owner.shown.size(); }
        void paintListBoxItem (int, juce::Graphics&, int, int, bool) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override { owner.pick (row); }
        void returnKeyPressed (int row) override { owner.pick (row); }
        PluginBrowser& owner;
    };

    void refilter();
    void pick (int row);

    std::vector<PluginEntry> all;
    juce::StringArray vendors;      // row 0 = "Todas"
    std::vector<int> vendorCounts;
    std::vector<int> shown;         // indexes into all
    VendorModel vendorModel { *this };
    PluginModel pluginModel { *this };
    juce::ListBox vendorList { "empresas", &vendorModel }, pluginList { "plugins", &pluginModel };
    juce::TextEditor search;
    juce::TextButton loadButton { "CARGAR" }, fileButton { "BUSCAR ARCHIVO..." }, closeButton { "CERRAR" };
};
