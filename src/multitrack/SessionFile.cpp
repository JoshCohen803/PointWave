#include "multitrack/SessionFile.h"
#include "audio/AudioWriter.h"
#include "edit/EditOps.h"
#include <map>

namespace pointwave
{
namespace
{
juce::String safeFileName (const juce::String& name)
{
    auto s = juce::File::createLegalFileName (name).trim();
    return s.isEmpty() ? juce::String ("Clip") : s;
}
} // namespace

juce::String saveSessionFile (Session& session, const juce::File& target)
{
    const auto folder = target.getParentDirectory();
    const auto audioFolder = folder.getChildFile (target.getFileNameWithoutExtension() + " Audio");

    // Audio that isn't in a file (or whose file has changed) goes into the session's audio folder.
    std::map<const AudioData*, juce::File> written;
    for (auto& track : session.tracks)
        for (auto& clip : track.clips)
        {
            if (clip.data == nullptr || clip.isBackedByFile())
                continue;

            if (auto it = written.find (clip.data.get()); it != written.end())
            {
                clip.file = it->second;
                clip.fileOffset = 0;
                clip.fileTime = clip.file.getLastModificationTime();
                continue;
            }

            if (! audioFolder.isDirectory() && ! audioFolder.createDirectory())
                return "Couldn't create the folder " + audioFolder.getFullPathName();

            auto file = audioFolder.getNonexistentChildFile (safeFileName (clip.name), ".wav", false);
            SaveOptions options;
            options.bitsPerSample = 32; // float: nothing lost
            std::atomic<float> progress { 0.0f };
            const auto error = saveAudioFile (*clip.data, file, options, progress, [] { return false; });
            if (error.isNotEmpty())
                return "Couldn't write " + file.getFileName() + ": " + error;

            written[clip.data.get()] = file;
            clip.file = file;
            clip.fileOffset = 0;
            clip.fileTime = file.getLastModificationTime();
        }

    juce::XmlElement root ("PointWaveSession");
    root.setAttribute ("version", 1);
    root.setAttribute ("sampleRate", session.sampleRate);

    for (const auto& track : session.tracks)
    {
        auto* t = root.createNewChildElement ("Track");
        t->setAttribute ("name", track.name);
        t->setAttribute ("gainDb", track.gainDb);
        t->setAttribute ("pan", track.pan);
        t->setAttribute ("mute", track.mute);
        t->setAttribute ("solo", track.solo);

        for (const auto& clip : track.clips)
        {
            if (clip.data == nullptr)
                continue;
            auto* c = t->createNewChildElement ("Clip");
            c->setAttribute ("name", clip.name);
            c->setAttribute ("start", clip.start);
            c->setAttribute ("file", clip.file.getFullPathName());
            c->setAttribute ("relativeFile", clip.file.getRelativePathFrom (folder));
            c->setAttribute ("offset", juce::String (clip.fileOffset));
            c->setAttribute ("length", juce::String (clip.data->numSamples));
        }
    }

    // Temporary file first, so a failed save never damages an existing session.
    juce::TemporaryFile temp (target);
    if (! root.writeTo (temp.getFile()))
        return "Couldn't write " + target.getFullPathName();
    if (! temp.overwriteTargetFileWithTemporary())
        return "Couldn't replace " + target.getFullPathName();
    return {};
}

LoadedSession loadSessionFile (const juce::File& file, const std::function<bool()>& shouldCancel)
{
    LoadedSession result;
    auto root = juce::XmlDocument::parse (file);
    if (root == nullptr || ! root->hasTagName ("PointWaveSession"))
    {
        result.error = file.getFileName() + " isn't a PointWave session.";
        return result;
    }

    const auto folder = file.getParentDirectory();
    result.session.sampleRate = root->getDoubleAttribute ("sampleRate", 0.0);

    struct Source
    {
        std::shared_ptr<const AudioData> data;
        juce::Time time;
    };
    std::map<juce::String, Source> sources; // by full path; null data = couldn't load

    auto findFile = [&] (const juce::XmlElement& c)
    {
        const auto relative = c.getStringAttribute ("relativeFile");
        if (relative.isNotEmpty())
            if (auto f = folder.getChildFile (relative); f.existsAsFile())
                return f;
        return juce::File (c.getStringAttribute ("file"));
    };

    for (auto* t : root->getChildWithTagNameIterator ("Track"))
    {
        Track track;
        track.name = t->getStringAttribute ("name", "Track");
        track.gainDb = (float) t->getDoubleAttribute ("gainDb", 0.0);
        track.pan = (float) t->getDoubleAttribute ("pan", 0.0);
        track.mute = t->getBoolAttribute ("mute", false);
        track.solo = t->getBoolAttribute ("solo", false);

        for (auto* c : t->getChildWithTagNameIterator ("Clip"))
        {
            if (shouldCancel())
                return result;

            const auto source = findFile (*c);
            auto it = sources.find (source.getFullPathName());
            if (it == sources.end())
            {
                std::atomic<float> progress { 0.0f };
                auto loaded = source.existsAsFile() ? loadAudioFile (source, progress, shouldCancel) : LoadResult {};
                if (loaded.data == nullptr)
                    result.missing.addIfNotAlreadyThere (source.getFullPathName());
                it = sources.emplace (source.getFullPathName(), Source { loaded.data, source.getLastModificationTime() }).first;
            }
            if (it->second.data == nullptr)
                continue;

            const auto& whole = *it->second.data;
            const auto offset = juce::jlimit<juce::int64> (0, whole.numSamples, c->getStringAttribute ("offset").getLargeIntValue());
            const auto length = juce::jlimit<juce::int64> (0, whole.numSamples - offset,
                                                           c->getStringAttribute ("length", juce::String (whole.numSamples)).getLargeIntValue());
            if (length <= 0)
                continue;

            Clip clip;
            clip.name = c->getStringAttribute ("name", source.getFileNameWithoutExtension());
            clip.start = juce::jmax (0.0, c->getDoubleAttribute ("start", 0.0));
            clip.file = source;
            clip.fileOffset = offset;
            clip.fileTime = it->second.time;

            if (offset == 0 && length == whole.numSamples)
            {
                clip.data = it->second.data;
            }
            else
            {
                auto part = std::make_shared<AudioData>();
                part->sampleRate = whole.sampleRate;
                part->numChannels = whole.numChannels;
                part->numSamples = length;
                part->buffer = edit::copyRange (whole, offset, length);
                part->buildPeaks();
                clip.data = std::move (part);
            }
            track.clips.push_back (std::move (clip));
        }

        std::stable_sort (track.clips.begin(), track.clips.end(), [] (const Clip& a, const Clip& b) { return a.start < b.start; });
        result.session.tracks.push_back (std::move (track));
    }

    if (result.session.sampleRate <= 0.0)
        for (const auto& t : result.session.tracks)
            if (! t.clips.empty())
            {
                result.session.sampleRate = t.clips.front().data->sampleRate;
                break;
            }

    return result;
}
} // namespace pointwave
