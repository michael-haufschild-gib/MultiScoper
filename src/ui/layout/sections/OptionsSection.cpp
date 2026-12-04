/*
    MultiScoper - Options Sidebar Section Implementation
    Combined section with gain control and display options
*/

#include "ui/layout/sections/OptionsSection.h"

#include "ui/components/ListItemIcons.h"
#include "ui/theme/Typography.h"

#include <cmath>

namespace multiscoper
{

OptionsSection::OptionsSection(ServiceContext& context) : OptionsSection(context.themeService) {}

OptionsSection::OptionsSection(IThemeService& themeService) : ThemedComponent(themeService)
{
    MULTISCOPER_REGISTER_TEST_ID("sidebar_options");
    setupComponents();
}

OptionsSection::~OptionsSection() = default;

void OptionsSection::setupComponents()
{
    setupGainControls();
    setupDisplayToggles();
    setupLayoutAndTheme();
    setupRenderingControls();
    setupCaptureQualityControls();
    setupInterfaceControls();

    // Keep quality preset interactability consistent with default auto-adjust state.
    qualityPresetDropdown_->setEnabled(!autoAdjustQualityEnabled_);

    // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
    onThemeChanged(getThemeService().getCurrentTheme());
}

void OptionsSection::setupGainControls()
{
    gainSlider_ = std::make_unique<MultiScoperSlider>(getThemeService(), "sidebar_options_gainSlider");
    gainSlider_->setLabel("Gain");
    gainSlider_->setRange(MIN_GAIN_DB, MAX_GAIN_DB);
    gainSlider_->setStep(0.1);
    gainSlider_->setValue(currentGainDb_, false);
    gainSlider_->setValueFormatter([](double db) {
        // Signed so a boost reads differently from a cut at a glance. The sign follows the shown
        // (rounded) value: the 0.1 dB steps land a hair off zero, which must still read "0.0 dB".
        double const shown = std::round(db * 10.0) / 10.0;
        return juce::String(shown > 0.0 ? "+" : "") + juce::String(juce::exactlyEqual(shown, 0.0) ? 0.0 : shown, 1) +
               " dB";
    });
    gainSlider_->onValueChanged = [this](double value) {
        currentGainDb_ = static_cast<float>(value);
        notifyGainChanged();
    };
    addAndMakeVisible(*gainSlider_);
}

void OptionsSection::setupDisplayToggles()
{
    displayLabel_ = std::make_unique<juce::Label>();
    displayLabel_->setText("DISPLAY", juce::dontSendNotification);
    displayLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*displayLabel_);

    showGridToggle_ = std::make_unique<MultiScoperToggle>(getThemeService(), "Show Grid", "sidebar_options_gridToggle");
    showGridToggle_->setValue(showGridEnabled_, false);
    showGridToggle_->onValueChanged = [this](bool value) {
        showGridEnabled_ = value;
        notifyShowGridChanged();
    };
    addAndMakeVisible(*showGridToggle_);

    autoScaleToggle_ =
        std::make_unique<MultiScoperToggle>(getThemeService(), "Auto-Scale", "sidebar_options_autoScaleToggle");
    autoScaleToggle_->setValue(autoScaleEnabled_, false);
    autoScaleToggle_->onValueChanged = [this](bool value) {
        autoScaleEnabled_ = value;
        gainSlider_->setEnabled(!value);
        notifyAutoScaleChanged();
    };
    addAndMakeVisible(*autoScaleToggle_);
}

void OptionsSection::setupLayoutAndTheme()
{
    layoutLabel_ = std::make_unique<juce::Label>();
    layoutLabel_->setText("LAYOUT", juce::dontSendNotification);
    layoutLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*layoutLabel_);

    layoutDropdown_ =
        std::make_unique<MultiScoperDropdown>(getThemeService(), "Select layout", "sidebar_options_layoutDropdown");
    layoutDropdown_->addItem("1 Column", "1");
    layoutDropdown_->addItem("2 Columns", "2");
    layoutDropdown_->addItem("3 Columns", "3");
    layoutDropdown_->setSelectedIndex(currentColumnCount_ - 1, false);
    layoutDropdown_->onSelectionChanged = [this](int index) {
        currentColumnCount_ = index + 1;
        notifyLayoutChanged();
    };
    addAndMakeVisible(*layoutDropdown_);

    themeLabel_ = std::make_unique<juce::Label>();
    themeLabel_->setText("THEME", juce::dontSendNotification);
    themeLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*themeLabel_);

    themeDropdown_ =
        std::make_unique<MultiScoperDropdown>(getThemeService(), "Select theme", "sidebar_options_themeDropdown");
    themeDropdown_->onSelectionChangedId = [this](const juce::String& themeId) {
        currentThemeName_ = themeId;
        notifyThemeChanged();
    };
    addAndMakeVisible(*themeDropdown_);

    editThemesButton_ = std::make_unique<MultiScoperButton>(getThemeService(), "", "sidebar_options_editThemesButton");
    editThemesButton_->setVariant(ButtonVariant::Icon);
    editThemesButton_->setIconPath(ListItemIcons::createGearIcon(static_cast<float>(SectionLayout::DROPDOWN_HEIGHT)));
    editThemesButton_->setTooltip("Create, edit, import or export themes");
    editThemesButton_->onClick = [this] { listeners_.call([](Listener& l) { l.themeEditorRequested(); }); };
    addAndMakeVisible(*editThemesButton_);
}

void OptionsSection::setupRenderingControls()
{
    renderingLabel_ = std::make_unique<juce::Label>();
    renderingLabel_->setText("RENDERING", juce::dontSendNotification);
    renderingLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*renderingLabel_);

    gpuRenderingToggle_ = std::make_unique<MultiScoperToggle>(getThemeService(), "GPU Acceleration",
                                                              "sidebar_options_gpuRenderingToggle");
    gpuRenderingToggle_->setValue(gpuRenderingEnabled_, false);
    gpuRenderingToggle_->onValueChanged = [this](bool value) {
        gpuRenderingEnabled_ = value;
        notifyGpuRenderingChanged();
    };
    addAndMakeVisible(*gpuRenderingToggle_);
}

void OptionsSection::setupCaptureQualityControls()
{
    qualityLabel_ = std::make_unique<juce::Label>();
    qualityLabel_->setText("CAPTURE QUALITY", juce::dontSendNotification);
    qualityLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*qualityLabel_);

    qualityPresetDropdown_ =
        std::make_unique<MultiScoperDropdown>(getThemeService(), "Quality", "sidebar_options_qualityPresetDropdown");
    qualityPresetDropdown_->addItem("Eco (11 kHz)", "eco");
    qualityPresetDropdown_->addItem("Standard (22 kHz)", "standard");
    qualityPresetDropdown_->addItem("High (44 kHz)", "high");
    qualityPresetDropdown_->addItem("Ultra (Source)", "ultra");
    qualityPresetDropdown_->setSelectedIndex(static_cast<int>(currentQualityPreset_), false);
    qualityPresetDropdown_->onSelectionChanged = [this](int index) {
        currentQualityPreset_ = static_cast<QualityPreset>(index);
        notifyQualityPresetChanged();
    };
    addAndMakeVisible(*qualityPresetDropdown_);

    bufferDurationDropdown_ =
        std::make_unique<MultiScoperDropdown>(getThemeService(), "Buffer", "sidebar_options_bufferDurationDropdown");
    // One item per length the capture keeps, in enum order (the item index is the value)
    for (auto const duration :
         {BufferDuration::Short, BufferDuration::Medium, BufferDuration::Long, BufferDuration::VeryLong})
        bufferDurationDropdown_->addItem(bufferDurationToDisplayName(duration), bufferDurationToString(duration));
    bufferDurationDropdown_->setSelectedIndex(static_cast<int>(currentBufferDuration_), false);
    bufferDurationDropdown_->onSelectionChanged = [this](int index) {
        currentBufferDuration_ = static_cast<BufferDuration>(index);
        notifyBufferDurationChanged();
    };
    addAndMakeVisible(*bufferDurationDropdown_);

    autoAdjustQualityToggle_ =
        std::make_unique<MultiScoperToggle>(getThemeService(), "Auto-Adjust", "sidebar_options_autoAdjustToggle");
    autoAdjustQualityToggle_->setValue(autoAdjustQualityEnabled_, false);
    autoAdjustQualityToggle_->onValueChanged = [this](bool value) {
        autoAdjustQualityEnabled_ = value;
        qualityPresetDropdown_->setEnabled(!value);
        notifyAutoAdjustQualityChanged();
    };
    addAndMakeVisible(*autoAdjustQualityToggle_);
}

void OptionsSection::setupInterfaceControls()
{
    interfaceLabel_ = std::make_unique<juce::Label>();
    interfaceLabel_->setText("INTERFACE", juce::dontSendNotification);
    interfaceLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*interfaceLabel_);

    statusBarToggle_ =
        std::make_unique<MultiScoperToggle>(getThemeService(), "Status Bar", "sidebar_options_statusBarToggle");
    statusBarToggle_->setValue(statusBarShown_, false);
    statusBarToggle_->onValueChanged = [this](bool value) {
        statusBarShown_ = value;
        listeners_.call([value](Listener& l) { l.statusBarChanged(value); });
    };
    addAndMakeVisible(*statusBarToggle_);

    tooltipsToggle_ =
        std::make_unique<MultiScoperToggle>(getThemeService(), "Tooltips", "sidebar_options_tooltipsToggle");
    tooltipsToggle_->setValue(tooltipsEnabled_, false);
    tooltipsToggle_->onValueChanged = [this](bool value) {
        tooltipsEnabled_ = value;
        listeners_.call([value](Listener& l) { l.tooltipsChanged(value); });
    };
    addAndMakeVisible(*tooltipsToggle_);
}

void OptionsSection::paint(juce::Graphics& g)
{
    const auto& theme = getTheme();
    auto const bounds = getLocalBounds();

    // Background
    g.setColour(theme.backgroundPane);
    g.fillRect(bounds);
}

void OptionsSection::resized()
{
    using namespace SectionLayout;

    auto const bounds = getLocalBounds().reduced(SECTION_PADDING);
    int y = bounds.getY();

    // Gain slider (MultiScoperSlider has integrated label)
    gainSlider_->setBounds(bounds.getX(), y, bounds.getWidth(), 40);
    y += 40 + SPACING_LARGE;

    // Display section label
    displayLabel_->setBounds(bounds.getX(), y, bounds.getWidth(), LABEL_HEIGHT);
    y += LABEL_HEIGHT + SPACING_MEDIUM;

    // Display toggles
    showGridToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_MEDIUM;

    autoScaleToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    // Layout section label and dropdown
    layoutLabel_->setBounds(bounds.getX(), y, bounds.getWidth(), LABEL_HEIGHT);
    y += LABEL_HEIGHT + SPACING_MEDIUM;

    layoutDropdown_->setBounds(bounds.getX(), y, bounds.getWidth(), DROPDOWN_HEIGHT);
    y += DROPDOWN_HEIGHT + SPACING_LARGE;

    // Theme section label and dropdown
    themeLabel_->setBounds(bounds.getX(), y, bounds.getWidth(), LABEL_HEIGHT);
    y += LABEL_HEIGHT + SPACING_MEDIUM;

    auto themeRow = juce::Rectangle<int>(bounds.getX(), y, bounds.getWidth(), DROPDOWN_HEIGHT);
    editThemesButton_->setBounds(themeRow.removeFromRight(DROPDOWN_HEIGHT));
    themeRow.removeFromRight(SPACING_MEDIUM);
    themeDropdown_->setBounds(themeRow);
    y += DROPDOWN_HEIGHT + SPACING_LARGE;

    // Rendering section label and toggle
    renderingLabel_->setBounds(bounds.getX(), y, bounds.getWidth(), LABEL_HEIGHT);
    y += LABEL_HEIGHT + SPACING_MEDIUM;

    gpuRenderingToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    // Capture quality section label and controls
    qualityLabel_->setBounds(bounds.getX(), y, bounds.getWidth(), LABEL_HEIGHT);
    y += LABEL_HEIGHT + SPACING_MEDIUM;

    qualityPresetDropdown_->setBounds(bounds.getX(), y, bounds.getWidth(), DROPDOWN_HEIGHT);
    y += DROPDOWN_HEIGHT + SPACING_MEDIUM;

    bufferDurationDropdown_->setBounds(bounds.getX(), y, bounds.getWidth(), DROPDOWN_HEIGHT);
    y += DROPDOWN_HEIGHT + SPACING_MEDIUM;

    autoAdjustQualityToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    // Interface preferences
    interfaceLabel_->setBounds(bounds.getX(), y, bounds.getWidth(), LABEL_HEIGHT);
    y += LABEL_HEIGHT + SPACING_MEDIUM;

    statusBarToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_MEDIUM;

    tooltipsToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
}

void OptionsSection::onThemeChanged(const ColorTheme& newTheme)
{
    auto const sectionFont = Typography::captionBold();

    for (auto* label : {displayLabel_.get(), layoutLabel_.get(), themeLabel_.get(), renderingLabel_.get(),
                        qualityLabel_.get(), interfaceLabel_.get()})
    {
        label->setColour(juce::Label::textColourId, newTheme.textSecondary);
        label->setFont(sectionFont);
    }
}

void OptionsSection::setGainDb(float dB)
{
    currentGainDb_ = juce::jlimit(MIN_GAIN_DB, MAX_GAIN_DB, dB);
    gainSlider_->setValue(currentGainDb_, false);
}

void OptionsSection::setShowGrid(bool enabled)
{
    showGridEnabled_ = enabled;
    showGridToggle_->setValue(enabled, false);
}

void OptionsSection::setAutoScale(bool enabled)
{
    autoScaleEnabled_ = enabled;
    autoScaleToggle_->setValue(enabled, false);
    // Disable gain slider when auto-scale is on (gain has no effect when auto-scaling)
    gainSlider_->setEnabled(!enabled);
}

void OptionsSection::addListener(Listener* listener) { listeners_.add(listener); }

void OptionsSection::removeListener(Listener* listener) { listeners_.remove(listener); }
int OptionsSection::getPreferredHeight() const
{
    using namespace SectionLayout;

    int height = SECTION_PADDING * 2;           // Top and bottom padding
    height += 40 + SPACING_LARGE;               // Gain slider
    height += LABEL_HEIGHT + SPACING_MEDIUM;    // Display label
    height += ROW_HEIGHT + SPACING_MEDIUM;      // Show Grid
    height += ROW_HEIGHT + SPACING_LARGE;       // Auto-Scale
    height += LABEL_HEIGHT + SPACING_MEDIUM;    // Layout label
    height += DROPDOWN_HEIGHT + SPACING_LARGE;  // Layout dropdown
    height += LABEL_HEIGHT + SPACING_MEDIUM;    // Theme label
    height += DROPDOWN_HEIGHT + SPACING_LARGE;  // Theme dropdown
    height += LABEL_HEIGHT + SPACING_MEDIUM;    // Rendering label
    height += ROW_HEIGHT + SPACING_LARGE;       // GPU toggle
    height += LABEL_HEIGHT + SPACING_MEDIUM;    // Capture quality label
    height += DROPDOWN_HEIGHT + SPACING_MEDIUM; // Quality preset dropdown
    height += DROPDOWN_HEIGHT + SPACING_MEDIUM; // Buffer duration dropdown
    height += ROW_HEIGHT + SPACING_LARGE;       // Auto-adjust toggle
    height += LABEL_HEIGHT + SPACING_MEDIUM;    // Interface label
    height += ROW_HEIGHT + SPACING_MEDIUM;      // Status bar toggle
    height += ROW_HEIGHT;                       // Tooltips toggle
    return height;
}

void OptionsSection::setColumnCount(int columns)
{
    currentColumnCount_ = juce::jlimit(1, 3, columns);
    if (layoutDropdown_ != nullptr)
        layoutDropdown_->setSelectedIndex(currentColumnCount_ - 1, false);
}

void OptionsSection::setAvailableThemes(const std::vector<juce::String>& themeNames)
{
    if (themeDropdown_ == nullptr)
        return;

    themeDropdown_->clearItems();
    for (const auto& name : themeNames)
        themeDropdown_->addItem(name, name);

    // Re-select current theme if it exists
    for (int i = 0; i < themeDropdown_->getNumItems(); ++i)
    {
        if (themeDropdown_->getItem(i).id == currentThemeName_)
        {
            themeDropdown_->setSelectedIndex(i, false);
            break;
        }
    }
}

void OptionsSection::setCurrentTheme(const juce::String& themeName)
{
    currentThemeName_ = themeName;
    if (themeDropdown_ == nullptr)
        return;

    for (int i = 0; i < themeDropdown_->getNumItems(); ++i)
    {
        if (themeDropdown_->getItem(i).id == themeName)
        {
            themeDropdown_->setSelectedIndex(i, false);
            break;
        }
    }
}

void OptionsSection::notifyLayoutChanged()
{
    listeners_.call([this](Listener& l) { l.layoutChanged(currentColumnCount_); });
}

void OptionsSection::notifyThemeChanged()
{
    listeners_.call([this](Listener& l) { l.themeChanged(currentThemeName_); });
}

void OptionsSection::notifyGainChanged()
{
    listeners_.call([this](Listener& l) { l.gainChanged(currentGainDb_); });
}

void OptionsSection::notifyShowGridChanged()
{
    listeners_.call([this](Listener& l) { l.showGridChanged(showGridEnabled_); });
}
void OptionsSection::notifyAutoScaleChanged()
{
    listeners_.call([this](Listener& l) { l.autoScaleChanged(autoScaleEnabled_); });
}

void OptionsSection::setGpuRenderingEnabled(bool enabled)
{
    gpuRenderingEnabled_ = enabled;
    if (gpuRenderingToggle_ != nullptr)
        gpuRenderingToggle_->setValue(enabled, false);
}

void OptionsSection::notifyGpuRenderingChanged()
{
    listeners_.call([this](Listener& l) { l.gpuRenderingChanged(gpuRenderingEnabled_); });
}

void OptionsSection::setQualityPreset(QualityPreset preset)
{
    currentQualityPreset_ = preset;
    if (qualityPresetDropdown_ != nullptr)
        qualityPresetDropdown_->setSelectedIndex(static_cast<int>(preset), false);
}

void OptionsSection::setBufferDuration(BufferDuration duration)
{
    currentBufferDuration_ = duration;
    if (bufferDurationDropdown_ != nullptr)
        bufferDurationDropdown_->setSelectedIndex(static_cast<int>(duration), false);
}

void OptionsSection::setAutoAdjustQuality(bool enabled)
{
    autoAdjustQualityEnabled_ = enabled;
    if (autoAdjustQualityToggle_ != nullptr)
        autoAdjustQualityToggle_->setValue(enabled, false);
    if (qualityPresetDropdown_ != nullptr)
        qualityPresetDropdown_->setEnabled(!enabled);
}

void OptionsSection::setStatusBarShown(bool shown)
{
    statusBarShown_ = shown;
    statusBarToggle_->setValue(shown, false);
}

void OptionsSection::setTooltipsEnabled(bool enabled)
{
    tooltipsEnabled_ = enabled;
    tooltipsToggle_->setValue(enabled, false);
}

void OptionsSection::notifyQualityPresetChanged()
{
    listeners_.call([this](Listener& l) { l.qualityPresetChanged(currentQualityPreset_); });
}

void OptionsSection::notifyBufferDurationChanged()
{
    listeners_.call([this](Listener& l) { l.bufferDurationChanged(currentBufferDuration_); });
}

void OptionsSection::notifyAutoAdjustQualityChanged()
{
    listeners_.call([this](Listener& l) { l.autoAdjustQualityChanged(autoAdjustQualityEnabled_); });
}

} // namespace multiscoper
