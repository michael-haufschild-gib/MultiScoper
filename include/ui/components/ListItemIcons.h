/*
    MultiScoper - List Item Icons
    SVG-based icons for oscillator list item buttons (delete, settings, visibility)
    Loaded from BinaryData resources for theme-aware coloring
*/

#pragma once

#include "BinaryData.h"

#include <juce_graphics/juce_graphics.h>
#include <juce_gui_basics/juce_gui_basics.h>

namespace multiscoper::ListItemIcons
{

namespace detail
{

/**
 * An SVG icon reduced to a single fillable outline plus the bounds it was
 * authored in. Parsing goes through JUCE's SVG parser once per icon; callers
 * get cheap scaled copies via fitIconToSize().
 */
struct IconOutline
{
    juce::Path path;
    juce::Rectangle<float> bounds;
};

/**
 * Parse an SVG resource and flatten every nested group and shape into one
 * outline. Drawable::getOutlineAsPath() applies each group's transform, so
 * icons built from nested <g> elements keep their geometry.
 */
inline IconOutline parseIconOutline(const char* data, int dataSize)
{
    auto drawable = juce::Drawable::createFromSVGString(juce::String::fromUTF8(data, dataSize));
    if (drawable == nullptr)
        return {};

    return {.path = drawable->getOutlineAsPath(), .bounds = drawable->getDrawableBounds()};
}

/**
 * Scale an icon outline so its larger side fills targetSize minus 15% padding
 * on each side, anchored at the padding offset.
 */
inline juce::Path fitIconToSize(const IconOutline& icon, float targetSize)
{
    if (icon.bounds.isEmpty() || icon.path.isEmpty())
        return {};

    float const padding = targetSize * 0.15f;
    float const availableSize = targetSize - (padding * 2);
    float const scale = availableSize / juce::jmax(icon.bounds.getWidth(), icon.bounds.getHeight());

    juce::Path path = icon.path;
    path.applyTransform(juce::AffineTransform::scale(scale).translated(padding - (icon.bounds.getX() * scale),
                                                                       padding - (icon.bounds.getY() * scale)));
    return path;
}

} // namespace detail

/**
 * Get trash/delete icon as a path
 */
inline juce::Path createTrashIcon(float size)
{
    static const detail::IconOutline icon = detail::parseIconOutline(BinaryData::bin_svg, BinaryData::bin_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get gear/settings icon as a path
 */
inline juce::Path createGearIcon(float size)
{
    static const detail::IconOutline icon = detail::parseIconOutline(BinaryData::cog_svg, BinaryData::cog_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get eye/visibility (visible) icon as a path
 */
inline juce::Path createEyeOpenIcon(float size)
{
    static const detail::IconOutline icon = detail::parseIconOutline(BinaryData::eye_svg, BinaryData::eye_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get eye-blocked/hidden icon as a path
 */
inline juce::Path createEyeClosedIcon(float size)
{
    static const detail::IconOutline icon =
        detail::parseIconOutline(BinaryData::eyeblocked_svg, BinaryData::eyeblocked_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get close/cross icon as a path (for modal close buttons)
 */
inline juce::Path createCloseIcon(float size)
{
    static const detail::IconOutline icon = detail::parseIconOutline(BinaryData::cross_svg, BinaryData::cross_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get checkmark/confirm icon as a path (for save/confirm buttons)
 */
inline juce::Path createCheckmarkIcon(float size)
{
    static const detail::IconOutline icon =
        detail::parseIconOutline(BinaryData::checkmark_svg, BinaryData::checkmark_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get stats bars icon as a path (for statistics toggle)
 */
inline juce::Path createStatsIcon(float size)
{
    static const detail::IconOutline icon =
        detail::parseIconOutline(BinaryData::statsbars_svg, BinaryData::statsbars_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get pause icon as a path
 */
inline juce::Path createPauseIcon(float size)
{
    static const detail::IconOutline icon =
        detail::parseIconOutline(BinaryData::pause2_svg, BinaryData::pause2_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get play icon as a path
 */
inline juce::Path createPlayIcon(float size)
{
    static const detail::IconOutline icon = detail::parseIconOutline(BinaryData::play3_svg, BinaryData::play3_svgSize);
    return detail::fitIconToSize(icon, size);
}

/**
 * Get redo/reset icon as a path
 */
inline juce::Path createRedoIcon(float size)
{
    static const detail::IconOutline icon = detail::parseIconOutline(BinaryData::redo_svg, BinaryData::redo_svgSize);
    return detail::fitIconToSize(icon, size);
}

} // namespace multiscoper::ListItemIcons
