#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include <algorithm>
#include <atomic>
#include <memory>
#include <vector>

namespace bgp {
class PersonalLibraryView final : public juce::Component, private juce::ListBoxModel {
    using File = juce::File;
    using String = juce::String;

public:
    enum class Kind { midi, drums, oneShots, samples };

    std::function<void(const File&)> onLoad, onPreview;
    std::function<void()> onClose;

    PersonalLibraryView(Kind category, const File& settingsFile, const File& defaultFolder)
        : kind(category), locationFile(settingsFile), root(defaultFolder), list("Library results", this) {
        using namespace juce;
        for (auto* item : std::initializer_list<Component*>{ &heading, &location, &search, &folder,
                                                             &refresh, &list, &summary, &preview, &load, &close })
            addAndMakeVisible(item);
        heading.setText(title(), dontSendNotification);
        heading.setFont(FontOptions(20.f, Font::bold));
        search.setName("Search personal library");
        search.setTextToShowWhenEmpty("Search file and folder names", Colours::lightgrey);
        list.setRowHeight(30);
        search.onTextChange = [this] { filter(); };
        search.onReturnKey = [this] { activate(onLoad); };
        folder.onClick = [this] { chooseFolder(); };
        refresh.onClick = [this] { scan(); };
        close.onClick = [this] { if (onClose) onClose(); };
        preview.onClick = [this] { activate(onPreview); };
        load.onClick = [this] { activate(onLoad); };
        preview.setVisible(kind != Kind::midi);
        const auto stored = locationFile.loadFileAsString().trim();
        if (File::isAbsolutePath(stored)) root = File(stored);
        updateActions();
    }

    ~PersonalLibraryView() override {
        if (scanToken) scanToken->store(true);
        list.setModel(nullptr);
    }

    void open() {
        setVisible(true);
        toFront(false);
        search.grabKeyboardFocus();
        const auto stored=locationFile.loadFileAsString().trim();
        if (File::isAbsolutePath(stored) && File(stored)!=root) {
            root=File(stored);
            scan();
        } else if (!indexed && !scanning) scan();
    }

    void paint(juce::Graphics& g) override {
        using namespace juce;
        auto area = getLocalBounds().toFloat();
        g.setColour(Colour(0xff18181e));
        g.fillRoundedRectangle(area, 9.f);
        g.setColour(Colour(0xffc4874f));
        g.drawRoundedRectangle(area.reduced(1.f), 9.f, 1.f);
    }

    void resized() override {
        auto body = getLocalBounds().reduced(14);
        auto top = body.removeFromTop(31);
        close.setBounds(top.removeFromRight(76));
        heading.setBounds(top);
        auto path = body.removeFromTop(29);
        refresh.setBounds(path.removeFromRight(78).reduced(3, 1));
        folder.setBounds(path.removeFromRight(123).reduced(3, 1));
        location.setBounds(path);
        search.setBounds(body.removeFromTop(32).reduced(0, 2));
        auto actions = body.removeFromBottom(36);
        load.setBounds(actions.removeFromRight(135).reduced(2));
        if (preview.isVisible()) preview.setBounds(actions.removeFromRight(100).reduced(2));
        summary.setBounds(actions.reduced(2, 0));
        list.setBounds(body.reduced(0, 3));
    }

private:
    struct Entry { File file; String searchKey; };
    Kind kind;
    File locationFile, root;
    juce::Label heading, location, summary;
    juce::TextEditor search;
    juce::TextButton folder{"Choose Folder"}, refresh{"Refresh"}, preview{"Preview"}, load{"Load"}, close{"Close"};
    juce::ListBox list;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<std::atomic<bool>> scanToken;
    std::vector<Entry> entries;
    std::vector<size_t> results;
    bool indexed = false, scanning = false;

    String title() const {
        switch (kind) {
            case Kind::midi: return "MIDI Library";
            case Kind::drums: return "Drum Sound Library";
            case Kind::oneShots: return "One-Shot Library";
            case Kind::samples: return "Sample Library";
        }
        return {};
    }

    void chooseFolder() {
        using namespace juce;
        chooser = std::make_unique<FileChooser>("Choose a folder for " + title(), root);
        chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories,
            [safe = SafePointer<PersonalLibraryView>(this)] (const FileChooser& dialog) {
                if (!safe || !dialog.getResult().isDirectory()) return;
                safe->root = dialog.getResult();
                const auto file = safe->locationFile;
                if (file.getParentDirectory().createDirectory().failed() ||
                    !file.replaceWithText(safe->root.getFullPathName())) {
                    safe->location.setTooltip("The folder could not be saved for next time.");
                }
                safe->scan();
            });
    }

    void scan() {
        using namespace juce;
        if (scanToken) scanToken->store(true);
        entries.clear();
        indexed = false;
        scanning = false;
        location.setText(root == File{} ? "Choose a folder to index" : root.getFullPathName(), dontSendNotification);
        location.setTooltip(location.getText());
        filter();
        if (!root.isDirectory()) {
            summary.setText(root == File{} ? "Select a library folder." : "Library folder is unavailable.", dontSendNotification);
            return;
        }
        scanning = true;
        summary.setText("Indexing folder…", dontSendNotification);
        const auto cancelled = std::make_shared<std::atomic<bool>>(false);
        scanToken = cancelled;
        const auto directory = root;
        const auto extensions = kind == Kind::midi ? "*.mid;*.midi" : "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
        const bool launched = Thread::launch([directory, extensions, cancelled, safe = SafePointer<PersonalLibraryView>(this)] {
            std::vector<Entry> found;
            for (const auto& entry : RangedDirectoryIterator(directory, true, extensions, File::findFiles,
                                                            File::FollowSymlinks::no)) {
                if (cancelled->load()) return;
                const auto file = entry.getFile();
                found.push_back({file, file.getRelativePathFrom(directory).toLowerCase().replaceCharacters("_-", "  ")});
            }
            std::sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) { return a.searchKey < b.searchKey; });
            if (cancelled->load()) return;
            MessageManager::callAsync([safe, cancelled, found = std::move(found)] () mutable {
                if (!safe || cancelled->load()) return;
                safe->entries = std::move(found);
                safe->scanning = false;
                safe->indexed = true;
                safe->filter();
            });
        });
        if (!launched) {
            scanning = false;
            summary.setText("Could not start indexing.", dontSendNotification);
        }
    }

    void filter() {
        using namespace juce;
        auto words = StringArray::fromTokens(search.getText().toLowerCase().replaceCharacters("_-", "  "), " \t", {});
        words.removeEmptyStrings();
        results.clear();
        for (size_t i = 0; i < entries.size(); ++i)
            if (std::all_of(words.begin(), words.end(), [&](const String& word) { return entries[i].searchKey.contains(word); }))
                results.push_back(i);
        list.deselectAllRows();
        list.updateContent();
        list.repaint();
        if (!results.empty()) list.selectRow(0);
        if (indexed) summary.setText(String(int(results.size())) + " of " + String(int(entries.size())) + " files",
                                     dontSendNotification);
        updateActions();
    }

    int getNumRows() override { return int(results.size()); }

    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override {
        using namespace juce;
        if (!isPositiveAndBelow(row, int(results.size()))) return;
        if (selected) g.fillAll(Colour(0xff674329));
        g.setColour(Colours::white);
        g.setFont(FontOptions(14.f));
        g.drawFittedText(entries[results[size_t(row)]].file.getRelativePathFrom(root), 8, 0, width - 16, height,
                         Justification::centredLeft, 1);
    }

    void selectedRowsChanged(int) override { updateActions(); }
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override {
        list.selectRow(row);
        activate(onLoad);
    }

    void updateActions() {
        const bool selected = juce::isPositiveAndBelow(list.getSelectedRow(), int(results.size()));
        load.setEnabled(selected);
        preview.setEnabled(selected);
    }

    void activate(const std::function<void(const File&)>& action) {
        using namespace juce;
        const int selected = list.getSelectedRow();
        if (!action || !isPositiveAndBelow(selected, int(results.size()))) return;
        const auto file = entries[results[size_t(selected)]].file;
        if (!file.existsAsFile()) {
            summary.setText("File is missing. Refresh the library.", dontSendNotification);
            return;
        }
        action(file);
    }
};
}
