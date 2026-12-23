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
};

// Order matters: waveform byte 6 + index references these samples, matching
// the Catalyst demo SD card's sample numbering for this shipped set.
const EmbeddedSample kEmbeddedSamples[] = {
    { "00-cut", "s00", SchlagSamples::_00cut_wav, SchlagSamples::_00cut_wavSize },
    { "01-unohit", "s01", SchlagSamples::_01unohit_wav, SchlagSamples::_01unohit_wavSize },
    { "02-dee", "s02", SchlagSamples::_02dee_wav, SchlagSamples::_02dee_wavSize },
    { "03-lah", "s03", SchlagSamples::_03lah_wav, SchlagSamples::_03lah_wavSize },
    { "04-re", "s04", SchlagSamples::_04re_wav, SchlagSamples::_04re_wavSize },
    { "06-ta", "s06", SchlagSamples::_06ta_wav, SchlagSamples::_06ta_wavSize },
    { "08-stik", "s08", SchlagSamples::_08stik_wav, SchlagSamples::_08stik_wavSize },
    { "09-klang", "s09", SchlagSamples::_09klang_wav, SchlagSamples::_09klang_wavSize },
    { "10-sproing", "s10", SchlagSamples::_10sproing_wav, SchlagSamples::_10sproing_wavSize }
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
        if (entry.pcm.empty())
            continue;
        built->push_back (std::move (entry));
    }

    const auto dir = userSamplesDir();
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
    for (const auto& file : files)
    {
        if ((int) built->size() >= kMaxSamples)
            break;
        SampleEntry entry;
        entry.displayName = file.getFileNameWithoutExtension();
        entry.label = displayLabelForName (entry.displayName);
        entry.fileName = file.getFileName();
        entry.engineName = (entry.displayName + "???").substring (0, 3);
        entry.userImported = true;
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
