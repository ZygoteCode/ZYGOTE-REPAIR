#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

namespace zygote::presets
{
/** Versioned, human-readable preset files (docs/ARCHITECTURE.md section 7).

    {
      "schema": "zygote-repair-preset", "schemaVersion": 2,
      "name": "...", "category": "...", "description": "...", "intendedSource": "...",
      "expectedBehavior": "...", "limitations": "...", "author": "...", "version": "1.0.0",
      "parameters": { "<parameter id>": <value in the parameter's natural unit>, "mode": "<Mode name>" }
    }

    Parameters missing from a file take their default value, so presets stay valid when new
    parameters are added; in a file of schema version 1, written up to 0.2.1, what 0.2.1 took for them.
    Unknown keys are ignored. Values are clamped by the parameter range. */
struct PresetInfo
{
    juce::String key;          // "factory:<name>" or "user:<file name>"
    juce::String name, category, description, intendedSource, expectedBehavior, limitations;
    bool factory = false;
    juce::File file;           // user presets
    juce::String json;         // factory presets (embedded text)
    int schema = 0;            // version of the rules it was written with
};

inline constexpr const char* kSchemaName = "zygote-repair-preset";
inline constexpr int kSchemaVersion = 2;
/** Bundle: { "schema": "zygote-repair-bundle", "schemaVersion": 1, "presets": [ <preset>, ... ] },
    file extension .zgbundle. */
inline constexpr const char* kBundleSchemaName = "zygote-repair-bundle";
inline constexpr const char* kBundleExtension = ".zgbundle";

class PresetManager
{
public:
    explicit PresetManager (juce::AudioProcessorValueTreeState& state);

    /** Rescans the user folder (factory presets are read once from the binary). */
    void refresh();

    [[nodiscard]] const std::vector<PresetInfo>& getPresets() const noexcept { return presets; }
    [[nodiscard]] int getCurrentIndex() const;
    [[nodiscard]] juce::String getCurrentName() const;
    /** Sets the name shown as the current preset (undo / redo and A/B restore it with the values). */
    void setCurrentName (const juce::String& name);

    /** Message thread only. Applies the preset as host-visible parameter changes. */
    bool load (int index);
    bool loadNext (int direction);
    juce::Result applyJson (const juce::String& jsonText, const juce::String& displayName);

    juce::Result saveUser (const juce::String& name, const juce::String& category, const juce::String& description);
    juce::Result renameUser (int index, const juce::String& newName);
    juce::Result duplicate (int index);
    juce::Result deleteUser (int index);

    /** Writes the user presets (and the factory presets if includeFactory) into one bundle file. */
    juce::Result exportBundle (const juce::File& file, bool includeFactory) const;
    /** Imports a bundle (or a single preset file) into the user folder; a name that already exists
        gets " (imported)" appended. Invalid entries are skipped and counted. */
    juce::Result importBundle (const juce::File& file, int& imported, int& skipped);

    void toggleFavourite (int index);
    [[nodiscard]] bool isFavourite (int index) const;

    /** Serialises the current parameter values as preset JSON. */
    [[nodiscard]] juce::String captureCurrent (const juce::String& name, const juce::String& category,
                                               const juce::String& description) const;

    /** Parses and validates preset text; on success fills info (without key/file). */
    static juce::Result parse (const juce::String& jsonText, PresetInfo& info, juce::var& parameters);

    static juce::File getRootDirectory();
    static juce::File getUserPresetDirectory();

    /** Tests only: redirects user presets and favourites to another folder (empty = default). */
    static void setRootDirectoryOverride (const juce::File& folder);

private:
    void loadFactoryPresets();
    void loadFavourites();
    void saveFavourites() const;

    juce::AudioProcessorValueTreeState& state;
    std::vector<PresetInfo> factory, presets;
    juce::StringArray favourites;
};

} // namespace zygote::presets
