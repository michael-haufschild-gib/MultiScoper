/*
    MultiScoper Test Harness - client-supplied file paths

    /state/save, /state/load and the project bundle endpoints take a path from the
    HTTP client. JUCE asserts on a relative path (File's constructor) and when
    File::replaceWithText cannot create its temporary file beside the target, so a
    path that cannot work is refused here, with the reason, before JUCE sees it.
*/

#pragma once

#include <juce_core/juce_core.h>

#include <string>

namespace multiscoper::test
{

/// A client path resolved to a file, or the reason it was refused (file is then unset).
struct ResolvedPath
{
    juce::File file;
    juce::String error;

    /// True when the path can be used.
    [[nodiscard]] bool ok() const noexcept { return error.isEmpty(); }
};

/// The client path as JUCE text, or the reason it is unusable as given: an embedded NUL
/// would silently cut the path short (juce::String stops there), and JUCE asserts on
/// relative paths.
[[nodiscard]] inline ResolvedPath checkAbsolutePath(const std::string& path)
{
    if (path.find('\0') != std::string::npos)
        return {.file = {}, .error = "path contains a NUL character"};
    const juce::String text(path);
    if (!juce::File::isAbsolutePath(text))
        return {.file = {}, .error = "path must be absolute: '" + text + "'"};
    return {.file = juce::File(text), .error = {}};
}

/// A file the harness can write: an absolute path, not a directory, inside an existing
/// directory the harness may write to (and, if the file exists, writable itself).
[[nodiscard]] inline ResolvedPath resolvePathForWriting(const std::string& path)
{
    auto checked = checkAbsolutePath(path);
    if (!checked.ok())
        return checked;
    const juce::File file = checked.file;
    if (file.isDirectory())
        return {.file = {}, .error = "path is a directory: " + file.getFullPathName()};
    const auto parent = file.getParentDirectory();
    if (!parent.isDirectory())
        return {.file = {}, .error = "directory does not exist: " + parent.getFullPathName()};
    if (!parent.hasWriteAccess() || (file.exists() && !file.hasWriteAccess()))
        return {.file = {}, .error = "not writable: " + file.getFullPathName()};
    return {.file = file, .error = {}};
}

/// A file the harness can read: an absolute path to an existing regular file.
[[nodiscard]] inline ResolvedPath resolvePathForReading(const std::string& path)
{
    auto checked = checkAbsolutePath(path);
    if (!checked.ok())
        return checked;
    if (!checked.file.existsAsFile())
        return {.file = {}, .error = "File not found: " + checked.file.getFullPathName()};
    return checked;
}

} // namespace multiscoper::test
