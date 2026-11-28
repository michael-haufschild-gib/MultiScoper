/*
    MultiScoper - Theme Editor Component Header
    UI for creating and editing themes
*/

#pragma once

#include "ui/components/MultiScoperButton.h"
#include "ui/components/MultiScoperTextField.h"
#include "ui/components/TestId.h"
#include "ui/components/ThemedComponent.h"
#include "ui/theme/IThemeService.h"

#include "ColorPickerComponent.h"
#include "ThemeManager.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

namespace multiscoper
{

/**
 * Color swatch button for quick color editing
 */
class ColorSwatchButton : public juce::Component
{
public:
    ColorSwatchButton(IThemeService& themeService, juce::String label, juce::Colour initialColor);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent& e) override;

    void setColour(juce::Colour colour);
    juce::Colour getColour() const { return colour_; }

    void onColourChanged(std::function<void(juce::Colour)> callback) { colourChangedCallback_ = std::move(callback); }

    static constexpr int PREFERRED_HEIGHT = 28;

private:
    IThemeService& themeService_;
    juce::String label_;
    juce::Colour colour_;
    std::function<void(juce::Colour)> colourChangedCallback_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ColorSwatchButton)
};

/**
 * Theme color section - groups related colors
 */
class ThemeColorSection : public juce::Component
{
public:
    ThemeColorSection(IThemeService& themeService, juce::String title);

    void paint(juce::Graphics& g) override;
    void resized() override;

    /// Add a named colour swatch row bound to the given colour variable.
    void addColorSwatch(const juce::String& label, juce::Colour* colorRef);
    /// Refresh all swatch displays from the given theme's current colour values.
    void updateFromTheme(ColorTheme& theme);
    /// Enables/disables the section and its child swatches.
    void setSectionEnabled(bool enabled);

    int getPreferredHeight() const;

    void onColorChanged(std::function<void()> callback) { colorChangedCallback_ = std::move(callback); }

private:
    IThemeService& themeService_;
    juce::String title_;
    std::vector<std::unique_ptr<ColorSwatchButton>> swatches_;
    std::vector<juce::Colour*> colorRefs_;
    std::function<void()> colorChangedCallback_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThemeColorSection)
};

/**
 * Row of accent color preset buttons for quick accent switching
 */
class AccentPresetRow : public juce::Component
{
public:
    explicit AccentPresetRow(IThemeService& themeService);

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent& e) override;

    /// Callback when an accent preset is clicked: (hue, saturation, lightness)
    std::function<void(float, float, float)> onAccentSelected;

    /// Enable or disable the row and its buttons.
    void setRowEnabled(bool enabled);

    static constexpr int PREFERRED_HEIGHT = 54;

private:
    struct AccentPreset
    {
        float hue;
        float saturation;
        float lightness;
        juce::String name;
    };

    IThemeService& themeService_;
    std::vector<AccentPreset> presets_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AccentPresetRow)
};

/**
 * Main theme editor component
 * Allows creating, editing, and deleting themes
 */
class ThemeEditorComponent
    : public ThemedComponent
    , public juce::ListBoxModel
    , public TestIdSupport
{
public:
    explicit ThemeEditorComponent(IThemeService& themeService);
    ~ThemeEditorComponent() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    /// Return the number of saved themes for the list box (ListBoxModel).
    int getNumRows() override;
    /// What a screen reader announces for a row: the theme's name, and whether it is built in.
    juce::String getNameForRow(int rowNumber) override;
    /// Draw a single row in the saved-themes list box (ListBoxModel).
    void paintListBoxItem(int rowNumber, juce::Graphics& g, int width, int height, bool rowIsSelected) override;
    /// Apply the selected theme when the list selection changes (ListBoxModel).
    void selectedRowsChanged(int lastRowSelected) override;

    /**
     * Callback when user wants to close the editor
     */
    void onClose(std::function<void()> callback) { closeCallback_ = std::move(callback); }

    /// Re-read the theme list and select the theme currently in use (before each showing).
    void reload();

    static constexpr int PREFERRED_WIDTH = 600;
    static constexpr int PREFERRED_HEIGHT = 500;

private:
    void createButtons();
    void layoutColorSections(int sectionWidth);
    void refreshThemeList();
    void selectTheme(const juce::String& name);
    void updateColorSections();
    void handleCreateTheme();
    void handleCloneTheme();
    /// Finalize theme creation after the "New Theme" modal closes. name has been trimmed.
    void finalizeCreateTheme(const juce::String& name);
    /// Finalize theme clone after the "Clone Theme" modal closes. name has been trimmed.
    void finalizeCloneTheme(const juce::String& sourceTheme, const juce::String& name);
    void handleDeleteTheme();
    void handleImportTheme();
    void handleExportTheme();
    void handleApplyTheme();
    void handleColorChanged();

    /// Show an OK-only notice tied to this editor's lifetime (closed with the editor).
    void showNotice(juce::MessageBoxIconType icon, const juce::String& title, const juce::String& message);
    /// Ask for a theme name; onConfirm receives the trimmed text only if the user confirms
    /// and this editor still exists.
    void promptForThemeName(const juce::String& title, const juce::String& message, const juce::String& initialName,
                            const juce::String& confirmText, std::function<void(const juce::String&)> onConfirm);

    // Theme list
    std::unique_ptr<juce::ListBox> themeList_;
    std::vector<juce::String> themeNames_;
    juce::String selectedThemeName_;
    ColorTheme editingTheme_; // Copy of theme being edited

    // Action buttons
    std::unique_ptr<MultiScoperButton> createButton_;
    std::unique_ptr<MultiScoperButton> cloneButton_;
    std::unique_ptr<MultiScoperButton> deleteButton_;
    std::unique_ptr<MultiScoperButton> importButton_;
    std::unique_ptr<MultiScoperButton> exportButton_;
    std::unique_ptr<MultiScoperButton> applyButton_;
    std::unique_ptr<MultiScoperButton> closeButton_;

    // Color sections (scrollable)
    std::unique_ptr<juce::Viewport> colorViewport_;
    std::unique_ptr<juce::Component> colorContainer_;
    std::unique_ptr<ThemeColorSection> backgroundSection_;
    std::unique_ptr<ThemeColorSection> gridSection_;
    std::unique_ptr<ThemeColorSection> textSection_;
    std::unique_ptr<ThemeColorSection> controlSection_;
    std::unique_ptr<ThemeColorSection> statusSection_;

    // Theme name editor
    std::unique_ptr<juce::Label> nameLabel_;
    std::unique_ptr<MultiScoperTextField> nameEditor_;

    // System theme indicator
    std::unique_ptr<juce::Label> systemThemeLabel_;

    // Accent color presets
    std::unique_ptr<AccentPresetRow> accentPresetRow_;

    std::function<void()> closeCallback_;

    // Name prompt currently on screen (owned by the modal manager; dismissed in the dtor).
    juce::Component::SafePointer<juce::AlertWindow> namePrompt_;
    // Declared last so an open notice/confirmation closes before any other member is torn down.
    juce::ScopedMessageBox messageBox_;

    // TestIdSupport
    MULTISCOPER_TESTABLE();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ThemeEditorComponent)
};

} // namespace multiscoper
