#pragma once

// User-sample library: the 9 embedded Catalyst WAVs plus the 16 embedded
// TR-Patches WAVs (Björn Fogelberg's TR-707/808/909 patch set) and WAV files
// imported into Documents/SCHLAG/samples. Engine osc waveform bytes 0..5 are
// the stock waveforms; 6..6+N-1 index these samples (OSC_SAMPLE_START = 6).

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace schlag
{
struct SampleEntry
{
    juce::String displayName; // canonical stem ("00-cut")
    juce::String label;       // dropdown label without slot/order prefix ("cut")
    juce::String fileName;    // canonical filename for preset references ("00-cut.wav")
    juce::String engineName;  // <= 3 chars stored in the firmware SampleInfo
    std::vector<int16_t> pcm; // mono 16-bit frames
    uint32_t sampleRate = 44100u; // source WAV sample rate (original-speed playback)
    bool looped = false;
    bool userImported = false; // true = from Documents/SCHLAG/samples
    juce::String folder;      // menu bank/folder display name ("Catalyst", "TR-Patches", "Imported Samples")
};

class SampleLibrary
{
public:
    static constexpr int kStockWaves = 6;
    static constexpr int kMaxSamples = 248;

    // Sample bank / folder display names used by the wave menu.
    static constexpr const char* kFolderCatalystSamples = "Catalyst";
    static constexpr const char* kFolderTrPatches = "TR-Patches";
    static constexpr const char* kFolderImportedSamples = "Imported Samples";

    // One submenu group: folder name plus the flat sample indices it contains
    // (indices stay 0..N-1 in library order; folders only group the menu).
    struct SampleFolder
    {
        juce::String name;
        std::vector<int> indices;
    };

    static SampleLibrary& instance();

    // Rescans the user sample folder (embedded samples stay first).
    void rescan();

    int count() const
    {
        const auto snapshot = current();
        return snapshot != nullptr ? (int) snapshot->size() : 0;
    }
    bool hasSample (int index) const
    {
        const auto snapshot = current();
        return snapshot != nullptr && index >= 0 && index < (int) snapshot->size();
    }
    // Immutable snapshot; safe to hold on any thread while a rescan swaps in
    // new samples on the message thread.
    std::shared_ptr<const std::vector<SampleEntry>> current() const;

    // Increments whenever the library content changed (processor re-uploads
    // the samples to the engine when the generation differs).
    int generation() const { return generationCounter.load (std::memory_order_acquire); }

    // Dropdown leaf label for a sample index 0..N-1: just the sample name,
    // without a slot prefix ("s0") and without a leading order number plus
    // hyphen ("00-cut" -> "cut").
    juce::String sampleDisplayName (int sampleIndex) const;

    // Applies the same display rule to a raw sample stem (shared by the
    // embedded Catalyst/TR-Patches samples and the user sample folder).
    static juce::String displayLabelForName (const juce::String& rawStem);

    // Canonical filename for a sample index (preset references use this name).
    juce::String fileNameForIndex (int sampleIndex) const;
    // Resolves a stored filename/display name case-insensitively (-1 = missing).
    int findIndexByName (const juce::String& fileName) const;

    // Full wave choice list for the oscillator wave parameters: 6 stock
    // waveforms followed by up to kMaxSamples sample slots (existing samples
    // by name, free slots as "sN").
    juce::StringArray waveChoiceNames() const;

    // Non-empty sample folders in deterministic first-appearance order
    // (Catalyst, TR-Patches, Imported Samples), with flat indices.
    std::vector<SampleFolder> sampleFolders() const;
    // Folder display name of one flat sample index (empty when out of range).
    juce::String folderForIndex (int sampleIndex) const;

    // Slot overflow bookkeeping for the most recent rescan(): number of WAV
    // files in the user sample folder that could not be loaded because all
    // kMaxSamples slots were already taken.
    int overflowCount() const { return overflowCounter.load (std::memory_order_acquire); }
    int occupiedSlots() const;
    int freeSlots() const;
    // Human-readable warning body (248 limit, occupied/free slots, skipped
    // files, folder path); empty when nothing was skipped.
    juce::String overflowWarningText() const;
    static juce::String overflowWarningText (int occupied, int maxSlots, int skipped,
                                             const juce::String& folderPath);

    static juce::File userSamplesDir();

    // Test hook: redirect the user sample folder scan to another directory
    // (empty file restores Documents/SCHLAG/samples). The caller must rescan
    // afterwards and restore/clear the override when done.
    void setUserSamplesDirOverride (const juce::File& dir);
    juce::File activeUserSamplesDir() const;

    // Copies every .wav found under sourceFolder (recursively) into the user
    // sample folder and rescans. Files whose relative path or parent folder
    // mentions "loop" are stored under loops/ (engine looped flag).
    // Returns the number of WAV files copied.
    int importFolder (const juce::File& sourceFolder);

    // Decodes a PCM WAV file to mono int16 frames (empty on failure).
    static std::vector<int16_t> decodeWavFile (const juce::File& file,
                                               uint32_t* outSampleRate = nullptr);

private:
    SampleLibrary() = default;
    void ensureScanned() const;

    mutable std::mutex entriesMutex;
    mutable std::mutex dirOverrideMutex;
    std::shared_ptr<const std::vector<SampleEntry>> entriesPtr;
    std::atomic<int> generationCounter { 0 };
    std::atomic<int> overflowCounter { 0 };
    std::atomic<bool> scanned { false };
    juce::File userDirOverride;
    bool hasUserDirOverride = false;
};
} // namespace schlag
