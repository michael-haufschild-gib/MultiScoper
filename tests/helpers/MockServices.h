/*
    MultiScoper - Mock services for isolated component tests
    MockInstanceRegistry and MockThemeService: complete IInstanceRegistry / IThemeService fakes that track listeners.
*/

#pragma once

#include "core/interfaces/IInstanceRegistry.h"
#include "ui/theme/IThemeService.h"
#include "ui/theme/ThemeManager.h"

#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

namespace multiscoper::test
{

// =============================================================================
// Mock Implementations for Isolated Testing
// =============================================================================

/**
 * Complete mock of IInstanceRegistry for isolated component tests.
 * Unlike incomplete mocks, this one properly tracks listeners.
 */
class MockInstanceRegistry : public IInstanceRegistry
{
public:
    SourceId registerInstance(const juce::String& /*trackIdentifier*/, std::shared_ptr<IAudioBuffer> /*captureBuffer*/,
                              const juce::String& /*name*/ = "Track", int /*channelCount*/ = 2,
                              double /*sampleRate*/ = 44100.0,
                              std::shared_ptr<AnalysisEngine> /*analysisEngine*/ = nullptr) override
    {
        return SourceId::generate();
    }

    void unregisterInstance(const SourceId& sourceId) override
    {
        sources_.erase(sourceId.id);
        buffers_.erase(sourceId.id);

        const auto snapshot = listeners_;
        for (auto* listener : snapshot)
            listener->sourceRemoved(sourceId);
    }

    std::vector<SourceInfo> getAllSources() const override
    {
        std::vector<SourceInfo> result;
        for (const auto& [key, info] : sources_)
            result.push_back(info);
        return result;
    }

    std::optional<SourceInfo> getSource(const SourceId& sourceId) const override
    {
        auto it = sources_.find(sourceId.id);
        if (it != sources_.end())
            return it->second;
        return std::nullopt;
    }

    std::shared_ptr<IAudioBuffer> getCaptureBuffer(const SourceId& sourceId) const override
    {
        auto it = buffers_.find(sourceId.id);
        if (it != buffers_.end())
            return it->second;
        return nullptr;
    }

    void updateSource(const SourceId& sourceId, const juce::String& name, int numChannels, double sampleRate) override
    {
        auto it = sources_.find(sourceId.id);
        if (it != sources_.end())
        {
            it->second.name = name;
            it->second.channelCount = numChannels;
            it->second.sampleRate = sampleRate;

            const auto snapshot = listeners_;
            for (auto* listener : snapshot)
                listener->sourceUpdated(sourceId);
        }
    }

    size_t getSourceCount() const override { return sources_.size(); }

    void addListener(InstanceRegistryListener* listener) override { listeners_.insert(listener); }

    void removeListener(InstanceRegistryListener* listener) override { listeners_.erase(listener); }

    // Test helpers

    void addSource(const SourceId& id, const juce::String& sourceName)
    {
        SourceInfo info;
        info.sourceId = id;
        info.name = sourceName;
        sources_[id.id] = info;
        // Snapshot to handle re-entrant removal during callback
        const auto snapshot = listeners_;
        for (auto* listener : snapshot)
            listener->sourceAdded(id);
    }

    void removeSource(const SourceId& id)
    {
        sources_.erase(id.id);
        buffers_.erase(id.id);
        const auto snapshot = listeners_;
        for (auto* listener : snapshot)
            listener->sourceRemoved(id);
    }

    void updateSourceNotify(const SourceId& id)
    {
        const auto snapshot = listeners_;
        for (auto* listener : snapshot)
            listener->sourceUpdated(id);
    }

    void clear()
    {
        sources_.clear();
        buffers_.clear();
    }

    int getListenerCount() const { return static_cast<int>(listeners_.size()); }

private:
    std::map<juce::String, SourceInfo> sources_;
    std::map<juce::String, std::shared_ptr<IAudioBuffer>> buffers_;
    std::set<InstanceRegistryListener*> listeners_;
};

/**
 * Complete mock of IThemeService for isolated component tests.
 * Properly initializes theme and tracks listeners.
 */
class MockThemeService : public IThemeService
{
public:
    MockThemeService()
    {
        // Initialize with a valid default theme
        currentTheme_.name = "Test Theme";
        currentTheme_.initializeDefaultWaveformColors();
        currentTheme_.backgroundPrimary = juce::Colour(0xFF1E1E1E);
        currentTheme_.backgroundSecondary = juce::Colour(0xFF252526);
        currentTheme_.backgroundPane = juce::Colour(0xFF2D2D2D);
        currentTheme_.textPrimary = juce::Colour(0xFFD4D4D4);
        currentTheme_.textSecondary = juce::Colour(0xFF808080);
        currentTheme_.controlBackground = juce::Colour(0xFF3C3C3C);
        currentTheme_.controlBorder = juce::Colour(0xFF474747);
        currentTheme_.controlHighlight = juce::Colour(0xFF094771);
        currentTheme_.controlActive = juce::Colour(0xFF0E639C);
    }

    const ColorTheme& getCurrentTheme() const override { return currentTheme_; }

    bool setCurrentTheme(const juce::String& themeName) override
    {
        currentTheme_.name = themeName;
        notifyListeners();
        return true;
    }

    std::vector<juce::String> getAvailableThemes() const override { return {"Test Theme", "Dark", "Light"}; }

    const ColorTheme* getTheme(const juce::String& name) const override
    {
        if (name == currentTheme_.name)
            return &currentTheme_;
        return nullptr;
    }

    bool isSystemTheme(const juce::String&) const override { return false; }

    bool createTheme(const juce::String& name, const juce::String&) override { return !name.isEmpty(); }

    bool updateTheme(const juce::String&, const ColorTheme&) override { return true; }
    bool deleteTheme(const juce::String&) override { return true; }
    bool renameTheme(const juce::String& oldName, const juce::String& newName) override
    {
        if (oldName != currentTheme_.name || newName.isEmpty())
            return false;
        currentTheme_.name = newName;
        notifyListeners();
        return true;
    }
    bool cloneTheme(const juce::String&, const juce::String&) override { return true; }
    bool importTheme(const juce::String&) override { return true; }
    juce::String exportTheme(const juce::String&) const override { return "{}"; }

    void addListener(ThemeManagerListener* listener) override { listeners_.insert(listener); }

    void removeListener(ThemeManagerListener* listener) override { listeners_.erase(listener); }

    // Test helpers

    void setTheme(const ColorTheme& theme)
    {
        currentTheme_ = theme;
        notifyListeners();
    }

    void notifyListeners()
    {
        const auto snapshot = listeners_;
        for (auto* listener : snapshot)
            listener->themeChanged(currentTheme_);
    }

    int getListenerCount() const { return static_cast<int>(listeners_.size()); }

private:
    ColorTheme currentTheme_;
    std::set<ThemeManagerListener*> listeners_;
};

} // namespace multiscoper::test
