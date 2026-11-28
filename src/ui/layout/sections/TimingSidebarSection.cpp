/*
    MultiScoper - Timing Sidebar Section Implementation
    Timing controls section for the sidebar (TIME/MELODIC modes)
*/

#include "ui/layout/sections/TimingSidebarSection.h"

#include "ui/theme/ColorTheme.h"
#include "ui/theme/Typography.h"

#include <array>

namespace multiscoper
{

TimingSidebarSection::TimingSidebarSection(ServiceContext& context) : TimingSidebarSection(context.themeService) {}

TimingSidebarSection::TimingSidebarSection(IThemeService& themeService)
    : ThemedComponent(themeService)
    , presenter_(std::make_unique<TimingPresenter>())
{
    // See note in ServiceContext constructor above — no duplicate test ID.
    setupComponents();
    setupPresenterCallbacks();
    // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
    updateModeVisibility();
}

TimingSidebarSection::~TimingSidebarSection() = default;

void TimingSidebarSection::setupPresenterCallbacks()
{
    presenter_->setOnTimingModeChanged(
        [this](TimingMode mode) { listeners_.call([mode](Listener& l) { l.timingModeChanged(mode); }); });

    presenter_->setOnNoteIntervalChanged([this](NoteInterval interval) {
        listeners_.call([interval](Listener& l) { l.noteIntervalChanged(interval); });
    });

    presenter_->setOnTimeIntervalChanged(
        [this](float ms) { listeners_.call([ms](Listener& l) { l.timeIntervalChanged(ms); }); });

    presenter_->setOnHostSyncChanged(
        [this](bool enabled) { listeners_.call([enabled](Listener& l) { l.hostSyncChanged(enabled); }); });

    presenter_->setOnWaveformModeChanged(
        [this](WaveformMode mode) { listeners_.call([mode](Listener& l) { l.waveformModeChanged(mode); }); });

    presenter_->setOnBPMChanged([this](float bpm) { listeners_.call([bpm](Listener& l) { l.bpmChanged(bpm); }); });

    presenter_->setOnTriggerEdgeChanged(
        [this](TriggerEdge edge) { listeners_.call([edge](Listener& l) { l.triggerEdgeChanged(edge); }); });

    presenter_->setOnTriggerLevelChanged(
        [this](float level) { listeners_.call([level](Listener& l) { l.triggerLevelChanged(level); }); });

    presenter_->setOnStateChanged([this] {
        updateUi();
        updateModeVisibility();
    });
}

void TimingSidebarSection::setupModeToggle()
{
    modeToggle_ = std::make_unique<SegmentedButtonBar>(getThemeService());
    modeToggle_->addButton("TIME", static_cast<int>(TimingMode::TIME), "sidebar_timing_modeToggle_time",
                           "Time Mode: Display fixed time intervals (milliseconds)");
    modeToggle_->addButton("MELODIC", static_cast<int>(TimingMode::MELODIC), "sidebar_timing_modeToggle_melodic",
                           "Melodic Mode: Display musical note intervals (syncs with BPM)");
    modeToggle_->setSelectedId(static_cast<int>(presenter_->getTimingMode()), juce::dontSendNotification);
    modeToggle_->onSelectionChanged = [this](int id) {
        if (id >= 0 && id <= static_cast<int>(TimingMode::MELODIC))
            presenter_->setTimingMode(static_cast<TimingMode>(id));
    };
    addAndMakeVisible(*modeToggle_);
    MULTISCOPER_REGISTER_CHILD_TEST_ID(*modeToggle_, "sidebar_timing_modeToggle");

    waveformModeLabel_ = std::make_unique<juce::Label>();
    waveformModeLabel_->setText("Mode", juce::dontSendNotification);
    waveformModeLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*waveformModeLabel_);

    waveformModeSelector_ = std::make_unique<MultiScoperDropdown>(getThemeService(), "Select mode...",
                                                                  "sidebar_timing_waveformModeDropdown");
    populateWaveformModeSelector();
    waveformModeSelector_->onSelectionChanged = [this](int index) {
        if (index >= 0 && index <= static_cast<int>(WaveformMode::Triggered))
            presenter_->setWaveformMode(static_cast<WaveformMode>(index));
    };
    addAndMakeVisible(*waveformModeSelector_);
}

void TimingSidebarSection::setupTriggerControls()
{
    triggerEdgeLabel_ = std::make_unique<juce::Label>();
    triggerEdgeLabel_->setText("Edge", juce::dontSendNotification);
    triggerEdgeLabel_->setJustificationType(juce::Justification::centredLeft);
    addChildComponent(*triggerEdgeLabel_);

    triggerEdgeToggle_ = std::make_unique<SegmentedButtonBar>(getThemeService());
    triggerEdgeToggle_->addButton("Rise", static_cast<int>(TriggerEdge::Rising), "sidebar_timing_triggerEdge_rising",
                                  "Start each frame where the signal rises through the level");
    triggerEdgeToggle_->addButton("Fall", static_cast<int>(TriggerEdge::Falling), "sidebar_timing_triggerEdge_falling",
                                  "Start each frame where the signal falls through the level");
    triggerEdgeToggle_->addButton("Both", static_cast<int>(TriggerEdge::Both), "sidebar_timing_triggerEdge_both",
                                  "Start each frame at the latest crossing in either direction");
    triggerEdgeToggle_->setSelectedId(static_cast<int>(presenter_->getTriggerEdge()), juce::dontSendNotification);
    triggerEdgeToggle_->onSelectionChanged = [this](int id) {
        if (id >= 0 && id <= static_cast<int>(TriggerEdge::Both))
            presenter_->setTriggerEdge(static_cast<TriggerEdge>(id));
    };
    addChildComponent(*triggerEdgeToggle_);
    MULTISCOPER_REGISTER_CHILD_TEST_ID(*triggerEdgeToggle_, "sidebar_timing_triggerEdge");

    triggerLevelLabel_ = std::make_unique<juce::Label>();
    triggerLevelLabel_->setText("Level", juce::dontSendNotification);
    triggerLevelLabel_->setJustificationType(juce::Justification::centredLeft);
    addChildComponent(*triggerLevelLabel_);

    // Full-scale units: +/-1.0 is 0 dBFS, 0.0 triggers on zero crossings.
    triggerLevelField_ = std::make_unique<MultiScoperTextField>(getThemeService(), TextFieldVariant::Number,
                                                                "sidebar_timing_triggerLevelField");
    triggerLevelField_->setAccessibleName("Level");
    triggerLevelField_->setRange(-1.0, 1.0);
    triggerLevelField_->setStep(0.01);
    triggerLevelField_->setDecimalPlaces(2);
    triggerLevelField_->setNumericValue(presenter_->getTriggerLevel(), false);
    triggerLevelField_->onValueChanged = [this](double value) {
        presenter_->setTriggerLevel(static_cast<float>(value));
    };
    addChildComponent(*triggerLevelField_);
}

void TimingSidebarSection::setupTimeControls()
{
    timeIntervalField_ = std::make_unique<MultiScoperTextField>(getThemeService(), TextFieldVariant::Number,
                                                                "sidebar_timing_intervalField");
    timeIntervalField_->setAccessibleName("Time interval");
    timeIntervalField_->setRange(0.1, 4000.0);
    timeIntervalField_->setStep(0.1);
    timeIntervalField_->setDecimalPlaces(1);
    timeIntervalField_->setSuffix("ms");
    timeIntervalField_->setNumericValue(presenter_->getTimeIntervalMs(), false);
    timeIntervalField_->onValueChanged = [this](double value) {
        presenter_->setTimeIntervalMs(static_cast<float>(value));
    };
    addAndMakeVisible(*timeIntervalField_);
}

void TimingSidebarSection::setupMelodicControls()
{
    noteIntervalSelector_ =
        std::make_unique<MultiScoperDropdown>(getThemeService(), "Select note...", "sidebar_timing_noteDropdown");
    populateNoteIntervalSelector();
    noteIntervalSelector_->onSelectionChanged = [this](int index) {
        if (index >= 0 && index <= static_cast<int>(NoteInterval::TRIPLET_HALF))
            presenter_->setNoteInterval(static_cast<NoteInterval>(index));
    };
    addAndMakeVisible(*noteIntervalSelector_);

    syncToggle_ = std::make_unique<MultiScoperToggle>(getThemeService(), "Sync", "sidebar_timing_syncToggle");
    syncToggle_->setValue(presenter_->isHostSyncEnabled(), false);
    syncToggle_->onValueChanged = [this](bool value) { presenter_->setHostSyncEnabled(value); };
    syncToggle_->setTooltip("Follow the host's tempo instead of the BPM set here");
    addAndMakeVisible(*syncToggle_);

    bpmLabel_ = std::make_unique<juce::Label>();
    bpmLabel_->setText("BPM", juce::dontSendNotification);
    bpmLabel_->setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(*bpmLabel_);

    bpmField_ =
        std::make_unique<MultiScoperTextField>(getThemeService(), TextFieldVariant::Number, "sidebar_timing_bpmField");
    bpmField_->setAccessibleName("BPM");
    bpmField_->setRange(20.0, 300.0);
    bpmField_->setStep(0.1);
    bpmField_->setDecimalPlaces(1);
    bpmField_->setNumericValue(presenter_->getInternalBPM(), false);
    bpmField_->onValueChanged = [this](double value) { presenter_->setInternalBPM(static_cast<float>(value)); };
    addAndMakeVisible(*bpmField_);

    bpmValueLabel_ = std::make_unique<juce::Label>();
    bpmValueLabel_->setText(juce::String(presenter_->getHostBPM(), 1), juce::dontSendNotification);
    bpmValueLabel_->setJustificationType(juce::Justification::centredRight);
    addAndMakeVisible(*bpmValueLabel_);
    MULTISCOPER_REGISTER_CHILD_TEST_ID(*bpmValueLabel_, "sidebar_timing_bpmDisplay");

    syncStatusLabel_ = std::make_unique<juce::Label>();
    syncStatusLabel_->setJustificationType(juce::Justification::centred);
    addAndMakeVisible(*syncStatusLabel_);
}

void TimingSidebarSection::setupComponents()
{
    setupModeToggle();
    setupTriggerControls();
    setupTimeControls();
    setupMelodicControls();
    // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
    onThemeChanged(getThemeService().getCurrentTheme());
}

void TimingSidebarSection::populateWaveformModeSelector()
{
    waveformModeSelector_->clearItems();
    waveformModeSelector_->addItem("Free Running");
    waveformModeSelector_->addItem("Restart on Play");
    waveformModeSelector_->addItem("Restart on Note");
    waveformModeSelector_->addItem("Triggered");
    waveformModeSelector_->setSelectedIndex(static_cast<int>(presenter_->getWaveformMode()), false);
}

void TimingSidebarSection::populateNoteIntervalSelector()
{
    // Compact labels, indexed by NoteInterval (THIRTY_SECOND .. TRIPLET_HALF).
    static constexpr std::array<const char*, 17> kLabels{
        "1/32nd", "1/16th", "1/12th", "1/8th", "1/4",  "1/2",     "1 Bar", "2 Bars", "3 Bars",
        "4 Bars", "8 Bars", "1/8th.", "1/4.",  "1/2.", "1/8th T", "1/4 T", "1/2 T",
    };
    static_assert(kLabels.size() == static_cast<size_t>(NoteInterval::TRIPLET_HALF) + 1);

    noteIntervalSelector_->clearItems();
    for (const char* label : kLabels)
        noteIntervalSelector_->addItem(label);

    noteIntervalSelector_->setSelectedIndex(static_cast<int>(presenter_->getNoteInterval()), false);
}

void TimingSidebarSection::paint(juce::Graphics& g)
{
    const auto& theme = getTheme();
    auto const bounds = getLocalBounds();

    // Background
    g.setColour(theme.backgroundPane);
    g.fillRect(bounds);

    // Top separator line
    g.setColour(theme.controlBorder);
    g.drawHorizontalLine(0, 0.0f, static_cast<float>(getWidth()));

    // Draw styled SYNCED pill badge if synced (MELODIC mode + Host Sync)
    if (presenter_->shouldShowSyncedBadge())
    {
        int const y = getPreferredHeight() - SectionLayout::SECTION_PADDING - SectionLayout::LABEL_HEIGHT;
        auto const badgeBounds =
            juce::Rectangle<float>(static_cast<float>(SectionLayout::SECTION_PADDING), static_cast<float>(y),
                                   static_cast<float>(getWidth() - (SectionLayout::SECTION_PADDING * 2)),
                                   static_cast<float>(SectionLayout::LABEL_HEIGHT));

        // Center the pill badge
        float const pillWidth = 70.0f;
        float const pillX = badgeBounds.getCentreX() - (pillWidth / 2);
        juce::Rectangle<float> const pillRect(pillX, badgeBounds.getY() + 2, pillWidth, badgeBounds.getHeight() - 4);

        // Green pill background
        constexpr float kBgAlpha = 0.2f;
        g.setColour(theme.statusActive.withAlpha(kBgAlpha));
        g.fillRect(pillRect);

        // Theme-aware text: status hue on status-tinted bg fails AA in light
        // themes (green on pale green). Pick contrast-safe text.
        g.setColour(ColorTheme::pickContrastingText(
            ColorTheme::compositeOnBackground(theme.statusActive.withAlpha(kBgAlpha), theme.backgroundPane)));
        // 10pt preserved — pill bounds pre-sized for this exact font.
        g.setFont(Typography::captionBold().withHeight(10.0f));
        g.drawText("SYNCED", pillRect.toNearestInt(), juce::Justification::centred);
    }
}

void TimingSidebarSection::resized()
{
    using namespace SectionLayout;

    auto const bounds = getLocalBounds().reduced(SECTION_PADDING);
    int y = bounds.getY();

    // MODE toggle (TIME/MELODIC) - First element now
    modeToggle_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    // Waveform mode dropdown (both modes)
    int const labelWidth = 40;
    waveformModeLabel_->setBounds(bounds.getX(), y, labelWidth, ROW_HEIGHT);
    int const selectorWidth = std::max(0, bounds.getWidth() - labelWidth - SPACING_MEDIUM);
    waveformModeSelector_->setBounds(bounds.getX() + labelWidth + SPACING_MEDIUM, y, selectorWidth, ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    y = layoutTriggerControls(bounds, y);

    // TIME mode controls
    if (presenter_->isTimeMode())
    {
        // Input field spans full width
        int const fieldHeight = 32;
        timeIntervalField_->setBounds(bounds.getX(), y, bounds.getWidth(), fieldHeight);
    }
    else // MELODIC mode
    {
        // Note interval dropdown spans full width
        noteIntervalSelector_->setBounds(bounds.getX(), y, bounds.getWidth(), ROW_HEIGHT);
        y += ROW_HEIGHT + SPACING_LARGE;

        // BPM row: BPM label + field/value + sync toggle (sized to show its whole label)
        int const bpmLabelWidth = 30;
        int const syncToggleWidth = syncToggle_->getPreferredWidth();
        int const bpmFieldWidth =
            std::max(0, bounds.getWidth() - bpmLabelWidth - syncToggleWidth - (SPACING_MEDIUM * 2));

        bpmLabel_->setBounds(bounds.getX(), y, bpmLabelWidth, ROW_HEIGHT);

        // The host's tempo (read-only) while synced, else the editable BPM field
        int const valueX = bounds.getX() + bpmLabelWidth + SPACING_MEDIUM;
        juce::Component& bpmValue = presenter_->shouldShowBPMValue() ? static_cast<juce::Component&>(*bpmValueLabel_)
                                                                     : static_cast<juce::Component&>(*bpmField_);
        bpmValue.setBounds(valueX, y, bpmFieldWidth, ROW_HEIGHT);
        syncToggle_->setBounds(valueX + bpmFieldWidth + SPACING_MEDIUM, y, syncToggleWidth, ROW_HEIGHT);
    }

    // Sync status - hide the label since we draw a styled pill badge in paint()
    syncStatusLabel_->setVisible(false);
}

int TimingSidebarSection::layoutTriggerControls(juce::Rectangle<int> bounds, int y)
{
    using namespace SectionLayout;

    if (!presenter_->isTriggeredMode())
        return y;

    int const labelWidth = 40;
    int const controlX = bounds.getX() + labelWidth + SPACING_MEDIUM;
    int const controlWidth = std::max(0, bounds.getWidth() - labelWidth - SPACING_MEDIUM);

    triggerEdgeLabel_->setBounds(bounds.getX(), y, labelWidth, ROW_HEIGHT);
    triggerEdgeToggle_->setBounds(controlX, y, controlWidth, ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    triggerLevelLabel_->setBounds(bounds.getX(), y, labelWidth, ROW_HEIGHT);
    triggerLevelField_->setBounds(controlX, y, controlWidth, ROW_HEIGHT);
    y += ROW_HEIGHT + SPACING_LARGE;

    return y;
}

void TimingSidebarSection::onThemeChanged(const ColorTheme& newTheme)
{
    // MultiScoper components handle their own theming
    // Style the remaining JUCE Labels

    // Waveform mode label
    waveformModeLabel_->setColour(juce::Label::textColourId, newTheme.textPrimary);
    triggerEdgeLabel_->setColour(juce::Label::textColourId, newTheme.textPrimary);
    triggerLevelLabel_->setColour(juce::Label::textColourId, newTheme.textPrimary);

    // MELODIC mode labels
    bpmLabel_->setColour(juce::Label::textColourId, newTheme.textPrimary);
    bpmValueLabel_->setColour(juce::Label::textColourId, newTheme.textHighlight);

    // Sync status
    syncStatusLabel_->setColour(juce::Label::textColourId,
                                presenter_->isSynced() ? newTheme.statusActive : newTheme.textSecondary);
}

void TimingSidebarSection::updateModeVisibility()
{
    // Triggered waveform mode controls
    const bool triggered = presenter_->isTriggeredMode();
    triggerEdgeLabel_->setVisible(triggered);
    triggerEdgeToggle_->setVisible(triggered);
    triggerLevelLabel_->setVisible(triggered);
    triggerLevelField_->setVisible(triggered);

    // TIME mode controls
    timeIntervalField_->setVisible(presenter_->isTimeMode());

    // MELODIC mode controls
    noteIntervalSelector_->setVisible(presenter_->isMelodicMode());
    syncToggle_->setVisible(presenter_->shouldShowSyncToggle());

    bpmLabel_->setVisible(presenter_->isMelodicMode());
    bpmField_->setVisible(presenter_->shouldShowBPMField());
    bpmValueLabel_->setVisible(presenter_->shouldShowBPMValue());

    // NOLINTNEXTLINE(clang-analyzer-optin.cplusplus.VirtualCall)
    resized();
    repaint();

    // Notify parent (CollapsibleSection) that our preferred height may have changed
    notifyHeightChanged();
}

void TimingSidebarSection::updateUi()
{
    modeToggle_->setSelectedId(static_cast<int>(presenter_->getTimingMode()), juce::dontSendNotification);
    waveformModeSelector_->setSelectedIndex(static_cast<int>(presenter_->getWaveformMode()), false);
    triggerEdgeToggle_->setSelectedId(static_cast<int>(presenter_->getTriggerEdge()), juce::dontSendNotification);
    triggerLevelField_->setNumericValue(presenter_->getTriggerLevel(), false);

    timeIntervalField_->setNumericValue(presenter_->getTimeIntervalMs(), false);

    noteIntervalSelector_->setSelectedIndex(static_cast<int>(presenter_->getNoteInterval()), false);

    syncToggle_->setValue(presenter_->isHostSyncEnabled(), false);

    bpmField_->setNumericValue(presenter_->getInternalBPM(), false);

    bpmValueLabel_->setText(juce::String(presenter_->getHostBPM(), 1), juce::dontSendNotification);

    const auto& theme = getTheme();
    syncStatusLabel_->setColour(juce::Label::textColourId,
                                presenter_->isSynced() ? theme.statusActive : theme.textSecondary);
    syncStatusLabel_->setText(presenter_->isSynced() ? "Synced" : "Not synced", juce::dontSendNotification);

    // Repaint to show/hide SYNCED pill badge which relies on paint() checking isSynced()
    repaint();
}

void TimingSidebarSection::setTimingMode(TimingMode mode) { presenter_->setTimingMode(mode); }

void TimingSidebarSection::setTimeIntervalMs(float ms) { presenter_->setTimeIntervalMs(ms); }

void TimingSidebarSection::setNoteInterval(NoteInterval interval) { presenter_->setNoteInterval(interval); }

void TimingSidebarSection::setHostSyncEnabled(bool enabled) { presenter_->setHostSyncEnabled(enabled); }

void TimingSidebarSection::setWaveformMode(WaveformMode mode) { presenter_->setWaveformMode(mode); }

void TimingSidebarSection::setHostBPM(float bpm) { presenter_->setHostBPM(bpm); }

void TimingSidebarSection::setTriggerEdge(TriggerEdge edge) { presenter_->setTriggerEdge(edge); }

void TimingSidebarSection::setTriggerLevel(float level) { presenter_->setTriggerLevel(level); }

void TimingSidebarSection::setInternalBPM(float bpm) { presenter_->setInternalBPM(bpm); }

void TimingSidebarSection::setSyncStatus(bool synced) { presenter_->setSyncStatus(synced); }

TimingMode TimingSidebarSection::getTimingMode() const { return presenter_->getTimingMode(); }

float TimingSidebarSection::getTimeIntervalMs() const { return presenter_->getTimeIntervalMs(); }

NoteInterval TimingSidebarSection::getNoteInterval() const { return presenter_->getNoteInterval(); }

bool TimingSidebarSection::isHostSyncEnabled() const { return presenter_->isHostSyncEnabled(); }

WaveformMode TimingSidebarSection::getWaveformMode() const { return presenter_->getWaveformMode(); }

float TimingSidebarSection::getInternalBPM() const { return presenter_->getInternalBPM(); }

TriggerEdge TimingSidebarSection::getTriggerEdge() const { return presenter_->getTriggerEdge(); }

float TimingSidebarSection::getTriggerLevel() const { return presenter_->getTriggerLevel(); }

void TimingSidebarSection::addListener(Listener* listener) { listeners_.add(listener); }

void TimingSidebarSection::removeListener(Listener* listener) { listeners_.remove(listener); }

int TimingSidebarSection::getPreferredHeight() const
{
    using namespace SectionLayout;

    int height = SECTION_PADDING * 2;     // Top and bottom padding
    height += ROW_HEIGHT + SPACING_LARGE; // Mode toggle (TIME/MELODIC)
    height += ROW_HEIGHT + SPACING_LARGE; // Waveform mode dropdown

    if (presenter_->isTriggeredMode())
        height += 2 * (ROW_HEIGHT + SPACING_LARGE); // Trigger edge + level rows

    if (presenter_->isTimeMode())
    {
        height += 32 + SPACING_LARGE; // Time interval input field (full width)
    }
    else
    {
        height += ROW_HEIGHT + SPACING_LARGE; // Note interval dropdown (full width)
        height += ROW_HEIGHT + SPACING_LARGE; // BPM label + field + sync toggle row

        if (presenter_->shouldShowSyncedBadge())
        {
            height += LABEL_HEIGHT; // Sync status badge
        }
    }

    return height;
}

void TimingSidebarSection::notifyHeightChanged()
{
    if (onPreferredHeightChanged)
        onPreferredHeightChanged();
}

} // namespace multiscoper
