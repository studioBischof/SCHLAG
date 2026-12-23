#include "SampleLibrary.h"

#include "SchlagSamplesData.h"

#include <algorithm>
#include <cstring>

namespace schlag
{
namespace
{
struct EmbeddedSample
{
    const char* displayName;
    const char* engineName;
    const char* data;
    int size;
    const char* folder;
};

// Order matters: waveform byte 6 + index references these samples. The 9
// Catalyst samples come first (indices 0..8, matching the Catalyst demo SD
// card), then 16 TR-Patches samples (indices 9..24, Björn Fogelberg's
// TR-707/808/909 patch set). The converted TR-Patches factory presets use
// wave values 15..30 (6 + 9..24) for those samples. The folder field only
// groups the wave popup menu; flat indices stay stable.
const EmbeddedSample kEmbeddedSamples[] = {
    { "00-cut", "s00", SchlagSamples::_00cut_wav, SchlagSamples::_00cut_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "01-unohit", "s01", SchlagSamples::_01unohit_wav, SchlagSamples::_01unohit_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "02-dee", "s02", SchlagSamples::_02dee_wav, SchlagSamples::_02dee_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "03-lah", "s03", SchlagSamples::_03lah_wav, SchlagSamples::_03lah_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "04-re", "s04", SchlagSamples::_04re_wav, SchlagSamples::_04re_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "06-ta", "s06", SchlagSamples::_06ta_wav, SchlagSamples::_06ta_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "08-stik", "s08", SchlagSamples::_08stik_wav, SchlagSamples::_08stik_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "09-klang", "s09", SchlagSamples::_09klang_wav, SchlagSamples::_09klang_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "10-sproing", "s10", SchlagSamples::_10sproing_wav, SchlagSamples::_10sproing_wavSize, SampleLibrary::kFolderCatalystSamples },
    { "01-TR-707 Kick", "t01", SchlagSamples::_01TR707_Kick_wav, SchlagSamples::_01TR707_Kick_wavSize, SampleLibrary::kFolderTrPatches },
    { "02-TR-707 Snare", "t02", SchlagSamples::_02TR707_Snare_wav, SchlagSamples::_02TR707_Snare_wavSize, SampleLibrary::kFolderTrPatches },
    { "03-TR-808 Snare", "t03", SchlagSamples::_03TR808_Snare_wav, SchlagSamples::_03TR808_Snare_wavSize, SampleLibrary::kFolderTrPatches },
    { "04-TR-909 Snare", "t04", SchlagSamples::_04TR909_Snare_wav, SchlagSamples::_04TR909_Snare_wavSize, SampleLibrary::kFolderTrPatches },
    { "05-TR-909 Clap", "t05", SchlagSamples::_05TR909_Clap_wav, SchlagSamples::_05TR909_Clap_wavSize, SampleLibrary::kFolderTrPatches },
    { "06-DR-110 Hat Closed", "t06", SchlagSamples::_06DR110_Hat_Closed_wav, SchlagSamples::_06DR110_Hat_Closed_wavSize, SampleLibrary::kFolderTrPatches },
    { "07-TR-808 Hat Open", "t07", SchlagSamples::_07TR808_Hat_Open_wav, SchlagSamples::_07TR808_Hat_Open_wavSize, SampleLibrary::kFolderTrPatches },
    { "08-TR-808 Ride", "t08", SchlagSamples::_08TR808_Ride_wav, SchlagSamples::_08TR808_Ride_wavSize, SampleLibrary::kFolderTrPatches },
    { "09-TR-909 Hat Open", "t09", SchlagSamples::_09TR909_Hat_Open_wav, SchlagSamples::_09TR909_Hat_Open_wavSize, SampleLibrary::kFolderTrPatches },
    { "10-TR-909 Crash", "t10", SchlagSamples::_10TR909_Crash_wav, SchlagSamples::_10TR909_Crash_wavSize, SampleLibrary::kFolderTrPatches },
    { "11-TR-909 Ride", "t11", SchlagSamples::_11TR909_Ride_wav, SchlagSamples::_11TR909_Ride_wavSize, SampleLibrary::kFolderTrPatches },
    { "12-Superkick", "t12", SchlagSamples::_12Superkick_wav, SchlagSamples::_12Superkick_wavSize, SampleLibrary::kFolderTrPatches },
    { "13-TR-808 Rimshot", "t13", SchlagSamples::_13TR808_Rimshot_wav, SchlagSamples::_13TR808_Rimshot_wavSize, SampleLibrary::kFolderTrPatches },
    { "14-TR-808 Cowbell", "t14", SchlagSamples::_14TR808_Cowbell_wav, SchlagSamples::_14TR808_Cowbell_wavSize, SampleLibrary::kFolderTrPatches },
    { "15-TR-707 Rimshot", "t15", SchlagSamples::_15TR707_Rimshot_wav, SchlagSamples::_15TR707_Rimshot_wavSize, SampleLibrary::kFolderTrPatches },
    { "16-TR-707 Hat Open", "t16", SchlagSamples::_16TR707_Hat_Open_wav, SchlagSamples::_16TR707_Hat_Open_wavSize, SampleLibrary::kFolderTrPatches }
};

bool readLe16 (const uint8_t* p, size_t size, size_t at, uint16_t& v)
{
    if (at + 2 > size)
        return false;
    v = (uint16_t) ((uint16_t) p[at] | ((uint16_t) p[at + 1] << 8));
    return true;
}

bool readLe32 (const uint8_t* p, size_t size, size_t at, uint32_t& v)
{
    if (at + 4 > size)
        return false;
    v = (uint32_t) p[at] | ((uint32_t) p[at + 1] << 8)
        | ((uint32_t) p[at + 2] << 16) | ((uint32_t) p[at + 3] << 24);
    return true;
}

std::vector<int16_t> decodeWavData (const uint8_t* data, size_t size,
                                    uint32_t* outSampleRate = nullptr)
{
    std::vector<int16_t> out;
    if (outSampleRate != nullptr)
        *outSampleRate = 0u;
    if (data == nullptr || size < 12
        || std::memcmp (data, "RIFF", 4) != 0
        || std::memcmp (data + 8, "WAVE", 4) != 0)
        return out;

    uint16_t format = 0, channels = 0, bits = 0, blockAlign = 0;
    uint32_t sampleRate = 0;
    size_t pos = 12;
    const uint8_t* pcm = nullptr;
    size_t pcmBytes = 0;
    while (pos + 8 <= size)
    {
        uint32_t chunkSize = 0;
        if (! readLe32 (data, size, pos + 4, chunkSize))
            break;
        const size_t chunkData = pos + 8;
        if (std::memcmp (data + pos, "fmt ", 4) == 0 && chunkSize >= 16)
        {
            uint32_t rate = 0;
            readLe16 (data, size, chunkData, format);
            readLe16 (data, size, chunkData + 2, channels);
            readLe32 (data, size, chunkData + 4, rate);
            readLe16 (data, size, chunkData + 12, blockAlign);
            readLe16 (data, size, chunkData + 14, bits);
            sampleRate = rate;
        }
        else if (std::memcmp (data + pos, "data", 4) == 0)
        {
            pcm = data + chunkData;
            pcmBytes = std::min<size_t> (chunkSize, size - chunkData);
        }
        pos = chunkData + chunkSize + (chunkSize & 1u);
    }
    if (format != 1 || channels == 0 || bits == 0 || pcm == nullptr
        || pcmBytes == 0)
        return out;
    if (outSampleRate != nullptr && sampleRate > 0u)
        *outSampleRate = sampleRate;
    const size_t bytesPerSample = (size_t) bits / 8u;
    if (bytesPerSample == 0 || bytesPerSample > 3)
        return out;
    const size_t frameBytes = bytesPerSample * (size_t) channels;
    if (frameBytes == 0)
        return out;
    const size_t frames = pcmBytes / frameBytes;
    if (frames == 0)
        return out;
    out.resize (frames);
    for (size_t f = 0; f < frames; ++f)
    {
        int sum = 0;
        for (int c = 0; c < (int) channels; ++c)
        {
            const uint8_t* s = pcm + f * frameBytes + (size_t) c * bytesPerSample;
            int v = 0;
            if (bits == 8)
                v = ((int) s[0] - 128) << 8;
            else if (bits == 16)
                v = (int16_t) ((uint16_t) s[0] | ((uint16_t) s[1] << 8));
            else
                v = (int16_t) ((uint16_t) s[0] | ((uint16_t) s[1] << 8));
            sum += v;
        }
        out[f] = (int16_t) (sum / (int) channels);
    }
    return out;
}

} // namespace

SampleLibrary& SampleLibrary::instance()
{
    static SampleLibrary library;
    return library;
}

juce::File SampleLibrary::userSamplesDir()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("SCHLAG")
        .getChildFile ("samples");
}

void SampleLibrary::setUserSamplesDirOverride (const juce::File& dir)
{
    std::lock_guard<std::mutex> lock (dirOverrideMutex);
    userDirOverride = dir;
    hasUserDirOverride = dir.getFullPathName().isNotEmpty();
}

juce::File SampleLibrary::activeUserSamplesDir() const
{
    {
        std::lock_guard<std::mutex> lock (dirOverrideMutex);
        if (hasUserDirOverride)
            return userDirOverride;
    }
    return userSamplesDir();
}

std::vector<int16_t> SampleLibrary::decodeWavFile (const juce::File& file,
                                                   uint32_t* outSampleRate)
{
    if (outSampleRate != nullptr)
        *outSampleRate = 0u;
    if (! file.existsAsFile() || file.getSize() < 12 || file.getSize() > 8 * 1024 * 1024)
        return {};
    juce::MemoryBlock block;
    if (! file.loadFileAsData (block))
        return {};
    return decodeWavData (static_cast<const uint8_t*> (block.getData()), block.getSize(),
                          outSampleRate);
}

juce::String SampleLibrary::displayLabelForName (const juce::String& rawStem)
{
    const auto trimmed = rawStem.trim();
    int digits = 0;
    while (digits < trimmed.length()
           && juce::CharacterFunctions::isDigit (trimmed[digits]))
        ++digits;
    if (digits > 0 && digits + 1 < trimmed.length() && trimmed[digits] == '-')
    {
        const auto withoutPrefix = trimmed.substring (digits + 1).trim();
        if (withoutPrefix.isNotEmpty())
            return withoutPrefix;
    }
    return trimmed;
}

std::shared_ptr<const std::vector<SampleEntry>> SampleLibrary::current() const
{
    ensureScanned();
    std::lock_guard<std::mutex> lock (entriesMutex);
    return entriesPtr;
}

void SampleLibrary::ensureScanned() const
{
    if (! scanned.load (std::memory_order_acquire))
        const_cast<SampleLibrary*> (this)->rescan();
}

void SampleLibrary::rescan()
{
    auto built = std::make_shared<std::vector<SampleEntry>>();
    for (const auto& embedded : kEmbeddedSamples)
    {
        if (embedded.data == nullptr || embedded.size <= 0)
            continue;
        SampleEntry entry;
        entry.displayName = embedded.displayName;
        entry.label = displayLabelForName (entry.displayName);
        entry.fileName = juce::String (embedded.displayName) + ".wav";
        entry.engineName = embedded.engineName;
        uint32_t rate = 44100u;
        entry.pcm = decodeWavData (reinterpret_cast<const uint8_t*> (embedded.data),
                                   (size_t) embedded.size, &rate);
        entry.sampleRate = rate > 0u ? rate : 44100u;
        entry.folder = embedded.folder != nullptr ? juce::String (embedded.folder)
                                                   : juce::String (kFolderCatalystSamples);
        if (entry.pcm.empty())
            continue;
        built->push_back (std::move (entry));
    }

    const auto dir = activeUserSamplesDir();
    // SCHLAG always provides its user sample folder (Documents/SCHLAG/samples).
    dir.createDirectory();
    std::vector<juce::File> files;
    if (dir.isDirectory())
        for (const auto& e : juce::RangedDirectoryIterator (dir, true, "*.wav",
                                                            juce::File::findFiles))
            files.push_back (e.getFile());
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
    });
    int skippedForCapacity = 0;
    for (int fileIndex = 0; fileIndex < (int) files.size(); ++fileIndex)
    {
        if ((int) built->size() >= kMaxSamples)
        {
            skippedForCapacity = (int) files.size() - fileIndex;
            break;
        }
        const auto& file = files[(size_t) fileIndex];
        SampleEntry entry;
        entry.displayName = file.getFileNameWithoutExtension();
        entry.label = displayLabelForName (entry.displayName);
        entry.fileName = file.getFileName();
        entry.engineName = (entry.displayName + "???").substring (0, 3);
        entry.userImported = true;
        entry.folder = kFolderImportedSamples;
        const auto relative = file.getRelativePathFrom (dir).replaceCharacter ('\\', '/');
        entry.looped = relative.containsIgnoreCase ("loop");
        uint32_t rate = 44100u;
        entry.pcm = decodeWavFile (file, &rate);
        entry.sampleRate = rate > 0u ? rate : 44100u;
        if (entry.pcm.empty())
            continue;
        built->push_back (std::move (entry));
    }
    {
        std::lock_guard<std::mutex> lock (entriesMutex);
        entriesPtr = std::move (built);
    }
    overflowCounter.store (skippedForCapacity, std::memory_order_release);
    scanned.store (true, std::memory_order_release);
    generationCounter.fetch_add (1, std::memory_order_acq_rel);
}

juce::String SampleLibrary::sampleDisplayName (int sampleIndex) const
{
    auto snapshot = current();
    if (snapshot == nullptr || sampleIndex < 0
        || sampleIndex >= (int) snapshot->size())
        return {};
    const auto& entry = (*snapshot)[(size_t) sampleIndex];
    return entry.label.isNotEmpty() ? entry.label
                                    : displayLabelForName (entry.displayName);
}

juce::String SampleLibrary::fileNameForIndex (int sampleIndex) const
{
    auto snapshot = current();
    if (snapshot == nullptr || sampleIndex < 0
        || sampleIndex >= (int) snapshot->size())
        return {};
    const auto& entry = (*snapshot)[(size_t) sampleIndex];
    return entry.fileName.isNotEmpty() ? entry.fileName : entry.displayName;
}

int SampleLibrary::findIndexByName (const juce::String& fileName) const
{
    const auto wanted = fileName.trim();
    if (wanted.isEmpty())
        return -1;
    auto snapshot = current();
    if (snapshot == nullptr)
        return -1;
    juce::String stem = wanted;
    if (stem.endsWithIgnoreCase (".wav"))
        stem = stem.dropLastCharacters (4);
    const auto wantedLower = wanted.toLowerCase();
    const auto stemLower = stem.toLowerCase();
    for (int i = 0; i < (int) snapshot->size(); ++i)
    {
        const auto& entry = (*snapshot)[(size_t) i];
        if (entry.fileName.isNotEmpty()
            && entry.fileName.toLowerCase() == wantedLower)
            return i;
        if (entry.displayName.toLowerCase() == stemLower)
            return i;
        if (entry.label.toLowerCase() == stemLower)
            return i;
        auto fileStem = entry.fileName;
        if (fileStem.endsWithIgnoreCase (".wav"))
            fileStem = fileStem.dropLastCharacters (4);
        if (fileStem.toLowerCase() == stemLower)
            return i;
    }
    return -1;
}

juce::StringArray SampleLibrary::waveChoiceNames() const
{
    const auto snapshot = current();
    juce::StringArray names { "Sin", "Tri", "Saw", "Rec", "Noi", "PWM" };
    for (int i = 0; i < kMaxSamples; ++i)
    {
        if (snapshot != nullptr && i < (int) snapshot->size())
        {
            const auto& entry = (*snapshot)[(size_t) i];
            names.add (entry.label.isNotEmpty() ? entry.label
                                                : displayLabelForName (entry.displayName));
        }
        else
            names.add ("s" + juce::String (i));
    }
    return names;
}

std::vector<SampleLibrary::SampleFolder> SampleLibrary::sampleFolders() const
{
    std::vector<SampleFolder> folders;
    const auto snapshot = current();
    if (snapshot == nullptr)
        return folders;
    for (int i = 0; i < (int) snapshot->size(); ++i)
    {
        const auto& entry = (*snapshot)[(size_t) i];
        juce::String name = entry.folder;
        if (name.isEmpty())
            name = entry.userImported ? juce::String (kFolderImportedSamples)
                                      : juce::String (kFolderCatalystSamples);
        auto it = std::find_if (folders.begin(), folders.end(),
                                [&name] (const SampleFolder& f) { return f.name == name; });
        if (it == folders.end())
        {
            folders.push_back (SampleFolder { name, {} });
            it = folders.end() - 1;
        }
        it->indices.push_back (i);
    }
    return folders;
}

juce::String SampleLibrary::folderForIndex (int sampleIndex) const
{
    const auto snapshot = current();
    if (snapshot == nullptr || sampleIndex < 0
        || sampleIndex >= (int) snapshot->size())
        return {};
    const auto& entry = (*snapshot)[(size_t) sampleIndex];
    if (entry.folder.isNotEmpty())
        return entry.folder;
    return entry.userImported ? juce::String (kFolderImportedSamples)
                              : juce::String (kFolderCatalystSamples);
}

int SampleLibrary::occupiedSlots() const
{
    return juce::jmin (kMaxSamples, count());
}

int SampleLibrary::freeSlots() const
{
    return juce::jmax (0, kMaxSamples - count());
}

juce::String SampleLibrary::overflowWarningText (int occupied, int maxSlots, int skipped,
                                                 const juce::String& folderPath)
{
    const int freeCount = juce::jmax (0, maxSlots - occupied);
    juce::String text;
    text << "SCHLAG can load at most " << maxSlots << " samples in total "
         << "(25 embedded plus " << (maxSlots - 25) << " user sample slots).\n\n"
         << "Occupied slots: " << occupied << " / " << maxSlots << "\n"
         << "Free slots: " << freeCount << "\n"
         << "WAV files skipped because no slot was left: " << skipped << "\n\n"
         << "Folder: " << folderPath << "\n\n"
         << "Remove or rename unused WAV files in that folder, then press "
         << "SCAN SAMPLE FOLDER.";
    return text;
}

juce::String SampleLibrary::overflowWarningText() const
{
    const int skipped = overflowCount();
    if (skipped <= 0)
        return {};
    return overflowWarningText (occupiedSlots(), kMaxSamples, skipped,
                                activeUserSamplesDir().getFullPathName());
}

int SampleLibrary::importFolder (const juce::File& sourceFolder)
{
    if (! sourceFolder.isDirectory())
        return 0;
    const auto targetDir = userSamplesDir();
    targetDir.createDirectory();
    std::vector<juce::File> files;
    for (const auto& e : juce::RangedDirectoryIterator (sourceFolder, true, "*.wav",
                                                        juce::File::findFiles))
        files.push_back (e.getFile());
    std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b)
    {
        return a.getFullPathName().compareIgnoreCase (b.getFullPathName()) < 0;
    });

    int copied = 0;
    for (const auto& file : files)
    {
        const auto relative = file.getRelativePathFrom (sourceFolder).replaceCharacter ('\\', '/');
        const bool looped = relative.containsIgnoreCase ("loop");
        auto target = targetDir.getChildFile (file.getFileName());
        if (looped)
        {
            auto loopsDir = targetDir.getChildFile ("loops");
            loopsDir.createDirectory();
            target = loopsDir.getChildFile (file.getFileName());
        }
        if (target.existsAsFile() && target.getSize() == file.getSize())
            continue;
        target.deleteFile();
        if (file.copyFileTo (target))
            ++copied;
    }
    rescan();
    return copied;
}
} // namespace schlag
