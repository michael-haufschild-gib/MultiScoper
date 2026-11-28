/*
    MultiScoper - Theme Editor Actions
    Dialog-based action handlers for ThemeEditorComponent
    Also contains AccentPresetRow implementation (split from ThemeEditorComponent.cpp)
*/

#include "ui/theme/ThemeEditorComponent.h"
#include "ui/theme/ThemeManager.h"
#include "ui/theme/Typography.h"

#include <cmath>

namespace multiscoper
{

//==============================================================================
// AccentPresetRow
//==============================================================================

AccentPresetRow::AccentPresetRow(IThemeService& themeService) : themeService_(themeService)
{
    presets_ = {
        {.hue = 190.0f, .saturation = 0.7f, .lightness = 0.65f, .name = "Cyan"},
        {.hue = 145.0f, .saturation = 0.8f, .lightness = 0.65f, .name = "Green"},
        {.hue = 330.0f, .saturation = 0.8f, .lightness = 0.60f, .name = "Magenta"},
        {.hue = 35.0f, .saturation = 0.8f, .lightness = 0.65f, .name = "Orange"},
        {.hue = 220.0f, .saturation = 0.7f, .lightness = 0.60f, .name = "Blue"},
        {.hue = 270.0f, .saturation = 0.8f, .lightness = 0.60f, .name = "Violet"},
        {.hue = 5.0f, .saturation = 0.8f, .lightness = 0.55f, .name = "Red"},
    };

    setInterceptsMouseClicks(true, false);
}

void AccentPresetRow::paint(juce::Graphics& g)
{
    const auto& theme = themeService_.getCurrentTheme();
    g.setColour(theme.textPrimary);
    g.setFont(Typography::smallBold());
    g.drawText("Accent Color", getLocalBounds().removeFromTop(20), juce::Justification::centredLeft);

    // Draw colour circles
    auto bounds = getLocalBounds();
    bounds.removeFromTop(22);

    int const numButtons = static_cast<int>(presets_.size());
    int const spacing = 6;
    int const btnSize = juce::jmin(28, (bounds.getWidth() - (spacing * (numButtons - 1))) / numButtons);
    int x = bounds.getX();
    int const y = bounds.getY() + (bounds.getHeight() - btnSize) / 2;

    for (const auto& preset : presets_)
    {
        auto const colour = juce::Colour::fromHSL(preset.hue / 360.0f, preset.saturation, preset.lightness, 1.0f);
        auto const btnBounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                      static_cast<float>(btnSize), static_cast<float>(btnSize))
                                   .reduced(2.0f);
        g.setColour(colour);
        g.fillEllipse(btnBounds);

        g.setColour(theme.textPrimary.withAlpha(0.12f));
        g.drawEllipse(btnBounds, 1.0f);

        // Highlight ring if this is the current accent hue
        if (std::abs(theme.accentHue - preset.hue) < 5.0f)
        {
            g.setColour(theme.textPrimary.withAlpha(0.5f));
            g.drawEllipse(btnBounds.expanded(2.0f), 1.5f);
        }

        x += btnSize + spacing;
    }
}

void AccentPresetRow::resized() {}

void AccentPresetRow::setRowEnabled(bool enabled)
{
    setEnabled(enabled);
    setAlpha(enabled ? 1.0f : 0.5f);
}

void AccentPresetRow::mouseUp(const juce::MouseEvent& e)
{
    if (!isEnabled())
        return;

    auto const pos = e.getPosition();
    auto bounds = getLocalBounds();
    bounds.removeFromTop(22);

    int const numButtons = static_cast<int>(presets_.size());
    int const spacing = 6;
    int const btnSize = juce::jmin(28, (bounds.getWidth() - (spacing * (numButtons - 1))) / numButtons);
    int x = bounds.getX();
    int const y = bounds.getY() + (bounds.getHeight() - btnSize) / 2;

    for (const auto& preset : presets_)
    {
        auto const btnBounds = juce::Rectangle<int>(x, y, btnSize, btnSize);
        if (btnBounds.contains(pos))
        {
            if (onAccentSelected)
                onAccentSelected(preset.hue, preset.saturation, preset.lightness);
            return;
        }
        x += btnSize + spacing;
    }
}

//==============================================================================
// ThemeEditorComponent action handlers
//==============================================================================

void ThemeEditorComponent::finalizeCreateTheme(const juce::String& name)
{
    if (name.isEmpty())
        return;

    if (getThemeService().createTheme(name))
    {
        refreshThemeList();
        selectTheme(name);
    }
    else
    {
        showNotice(juce::MessageBoxIconType::WarningIcon, "Create Failed",
                   "Could not create theme. The name may already exist or contain invalid characters.");
    }
}

void ThemeEditorComponent::finalizeCloneTheme(const juce::String& sourceTheme, const juce::String& name)
{
    if (name.isEmpty())
        return;

    if (getThemeService().cloneTheme(sourceTheme, name))
    {
        refreshThemeList();
        selectTheme(name);
    }
    else
    {
        showNotice(juce::MessageBoxIconType::WarningIcon, "Clone Failed",
                   "Could not clone theme. The name may already exist or contain invalid characters.");
    }
}

void ThemeEditorComponent::showNotice(juce::MessageBoxIconType icon, const juce::String& title,
                                      const juce::String& message)
{
    messageBox_ = juce::AlertWindow::showScopedAsync(
        juce::MessageBoxOptions::makeOptionsOk(icon, title, message, {}, this), nullptr);
}

void ThemeEditorComponent::promptForThemeName(const juce::String& title, const juce::String& message,
                                              const juce::String& initialName, const juce::String& confirmText,
                                              std::function<void(const juce::String&)> onConfirm)
{
    if (namePrompt_ != nullptr)
        namePrompt_->exitModalState(0);

    // Raw new is intentional — JUCE's enterModalState(deleteWhenDismissed=true) takes ownership.
    auto* prompt = new juce::AlertWindow(title, message, juce::MessageBoxIconType::QuestionIcon, this);
    prompt->addTextEditor("name", initialName, "Name:");
    prompt->addButton(confirmText, 1, juce::KeyPress(juce::KeyPress::returnKey));
    prompt->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    namePrompt_ = prompt;

    // ModalComponentManager pops the window off the modal stack before it runs this
    // callback (and deletes it afterwards), so the window has to be reached through its
    // own SafePointer — getCurrentlyModalComponent() no longer returns it at this point.
    juce::Component::SafePointer<juce::AlertWindow> const promptRef(prompt);
    juce::Component::SafePointer<ThemeEditorComponent> const self(this);
    prompt->enterModalState(
        true, juce::ModalCallbackFunction::create([promptRef, self, confirm = std::move(onConfirm)](int result) {
            if (result != 1 || promptRef == nullptr || self == nullptr)
                return;
            confirm(promptRef->getTextEditorContents("name").trim());
        }),
        true);
}

void ThemeEditorComponent::handleCreateTheme()
{
    promptForThemeName("New Theme", "Enter a name for the new theme:", "My Theme", "Create",
                       [this](const juce::String& name) { finalizeCreateTheme(name); });
}

void ThemeEditorComponent::handleCloneTheme()
{
    if (selectedThemeName_.isEmpty())
        return;

    auto const sourceTheme = selectedThemeName_;
    promptForThemeName("Clone Theme", "Enter a name for the cloned theme:", sourceTheme + " Copy", "Clone",
                       [this, sourceTheme](const juce::String& name) { finalizeCloneTheme(sourceTheme, name); });
}

void ThemeEditorComponent::handleDeleteTheme()
{
    if (selectedThemeName_.isEmpty())
        return;

    if (getThemeService().isSystemTheme(selectedThemeName_))
    {
        showNotice(juce::MessageBoxIconType::WarningIcon, "Cannot Delete", "System themes cannot be deleted.");
        return;
    }

    constexpr int kDeleteResult = 1;
    constexpr int kCancelResult = 0;
    auto const themeName = selectedThemeName_;
    auto const options =
        juce::MessageBoxOptions()
            .withIconType(juce::MessageBoxIconType::QuestionIcon)
            .withTitle("Delete Theme")
            .withMessage("Are you sure you want to delete '" + themeName + "'?")
            .withButton(
                juce::MessageBoxButtonOptions("Delete", kDeleteResult).withRole(juce::MessageBoxButtonRole::destroy))
            .withButton(
                juce::MessageBoxButtonOptions("Cancel", kCancelResult).withRole(juce::MessageBoxButtonRole::cancel))
            .withAssociatedComponent(this);

    // messageBox_ closes the box if this editor goes away first, so capturing this is safe.
    messageBox_ = juce::AlertWindow::showScopedAsync(options, [this, themeName](int result) {
        if (result != kDeleteResult)
            return;
        getThemeService().deleteTheme(themeName);
        refreshThemeList();
        if (!themeNames_.empty())
            selectTheme(themeNames_[0]);
    });
}

void ThemeEditorComponent::handleImportTheme()
{
    auto const chooser = std::make_shared<juce::FileChooser>(
        "Import Theme", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.xml");

    // The native chooser can outlive this editor (host closes the window), so the
    // completion handler reaches the editor only through a SafePointer.
    juce::Component::SafePointer<ThemeEditorComponent> const self(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [self, chooser](const juce::FileChooser& fc) {
                             auto const file = fc.getResult();
                             if (self == nullptr || !file.existsAsFile())
                                 return;

                             if (self->getThemeService().importTheme(file.loadFileAsString()))
                             {
                                 self->refreshThemeList();
                                 self->showNotice(juce::MessageBoxIconType::InfoIcon, "Import Successful",
                                                  "Theme imported successfully.");
                             }
                             else
                             {
                                 self->showNotice(
                                     juce::MessageBoxIconType::WarningIcon, "Import Failed",
                                     "Failed to import theme. Check that the file is a valid MultiScoper theme.");
                             }
                         });
}

void ThemeEditorComponent::handleExportTheme()
{
    if (selectedThemeName_.isEmpty())
        return;

    auto const json = getThemeService().exportTheme(selectedThemeName_);
    if (json.isEmpty())
        return;

    auto const chooser = std::make_shared<juce::FileChooser>(
        "Export Theme",
        juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(selectedThemeName_ + ".xml"),
        "*.xml");

    juce::Component::SafePointer<ThemeEditorComponent> const self(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting,
                         [self, json, chooser](const juce::FileChooser& fc) {
                             auto const file = fc.getResult();
                             if (self == nullptr || file == juce::File())
                                 return;

                             if (file.replaceWithText(json))
                                 self->showNotice(juce::MessageBoxIconType::InfoIcon, "Export Successful",
                                                  "Theme exported successfully.");
                             else
                                 self->showNotice(juce::MessageBoxIconType::WarningIcon, "Export Failed",
                                                  "Failed to save theme file.");
                         });
}

void ThemeEditorComponent::handleApplyTheme()
{
    if (selectedThemeName_.isEmpty())
        return;

    bool const isSystem = getThemeService().isSystemTheme(selectedThemeName_);

    if (!isSystem)
    {
        auto const newName = nameEditor_->getText().trim();
        if (newName.isNotEmpty() && newName != selectedThemeName_)
        {
            if (!getThemeService().renameTheme(selectedThemeName_, newName))
            {
                showNotice(juce::MessageBoxIconType::WarningIcon, "Rename Failed",
                           "Could not rename theme. The name may already be in use or contain invalid characters.");
                return;
            }
            selectedThemeName_ = newName;
            refreshThemeList();
        }

        editingTheme_.name = selectedThemeName_;
        getThemeService().updateTheme(selectedThemeName_, editingTheme_);
    }

    getThemeService().setCurrentTheme(selectedThemeName_);
}

void ThemeEditorComponent::handleColorChanged() { repaint(); }

} // namespace multiscoper
