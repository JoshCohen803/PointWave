// Command-line checks for PointWave's analysis code.
//   PointWaveTests loudness <file>   prints EBU R128 statistics for an audio file
//   PointWaveTests truepeak          checks true-peak accuracy on test tones (exit code 1 = fail)
//   PointWaveTests effects           checks the built-in effects (exit code 1 = fail)
//   PointWaveTests multitrack        checks the multitrack mixer (exit code 1 = fail)
//   PointWaveTests stretch           checks the playback-speed time stretcher (exit code 1 = fail)
//   PointWaveTests envelope          checks the volume envelope (exit code 1 = fail)
//   PointWaveTests render            checks MP3/WAV/FLAC rendering (exit code 1 = fail)
//   PointWaveTests markers           checks markers and WAV cue points (exit code 1 = fail)
//   PointWaveTests open             checks opening odd and damaged files (exit code 1 = fail)
#include "analysis/Loudness.h"
#include "audio/AudioData.h"
#include "audio/Render.h"
#include "tests/EffectsTest.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <iostream>

int runMultitrackTests();
int runStretchTests();
int runEnvelopeTests();
int runRenderTests();
int runMarkerTests();
int runOpenTests();
int runMp3Tests();

int main (int argc, char* argv[])
{
    if (argc >= 2 && juce::String (argv[1]) == "multitrack")
        return runMultitrackTests() == 0 ? 0 : 1;
    if (argc >= 2 && juce::String (argv[1]) == "stretch")
        return runStretchTests() == 0 ? 0 : 1;
    if (argc >= 2 && juce::String (argv[1]) == "envelope")
        return runEnvelopeTests() == 0 ? 0 : 1;
    if (argc >= 2 && juce::String (argv[1]) == "render")
        return runRenderTests() == 0 ? 0 : 1;
    if (argc >= 2 && juce::String (argv[1]) == "markers")
        return runMarkerTests() == 0 ? 0 : 1;
    if (argc >= 2 && juce::String (argv[1]) == "open")
        return runOpenTests() == 0 ? 0 : 1;
    if (argc >= 2 && juce::String (argv[1]) == "mp3")
        return runMp3Tests() == 0 ? 0 : 1;

    // bench <file>: time opening a file the way the app does (decode + peaks), then loudness.
    if (argc >= 3 && juce::String (argv[1]) == "bench")
    {
        std::atomic<float> progress { 0.0f };
        auto t0 = juce::Time::getMillisecondCounterHiRes();
        auto result = pointwave::loadAudioFile (juce::File (juce::String (argv[2])), progress, [] { return false; });
        auto t1 = juce::Time::getMillisecondCounterHiRes();
        if (result.data == nullptr)
        {
            std::cout << "load failed: " << result.error << "\n";
            return 1;
        }
        const auto stats = pointwave::analyseLoudness (result.data->buffer, result.data->sampleRate, 0, result.data->numSamples);
        auto t2 = juce::Time::getMillisecondCounterHiRes();
        // The same through the serial meter, to check the parallel analysis matches it exactly.
        pointwave::LoudnessMeter serial;
        serial.prepare (result.data->sampleRate, result.data->buffer.getNumChannels(), true);
        serial.process (result.data->buffer.getArrayOfReadPointers(), result.data->buffer.getNumChannels(), result.data->buffer.getNumSamples());
        auto t3 = juce::Time::getMillisecondCounterHiRes();
        std::cout << "parallel: " << stats.integrated << " LUFS, " << stats.truePeak << " dBTP; serial (" << (t3 - t2) / 1000.0 << " s): "
                  << serial.computeIntegrated() << " LUFS, " << serial.getTruePeakDb() << " dBTP\n";
        std::cout << "length " << result.data->getLengthSeconds() << " s, load " << (t1 - t0) / 1000.0 << " s, loudness " << (t2 - t1) / 1000.0
                  << " s (" << stats.integrated << " LUFS), memory " << (double) result.data->buffer.getNumChannels() * result.data->numSamples * 4 / 1048576.0 << " MB\n";
        // How long each render step takes, to share out the progress bar (and the time left) fairly.
        {
            auto timeRender = [&] (pointwave::RenderSettings s, const char* what)
            {
                const auto target = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pw-bench" + s.extension());
                std::atomic<float> p { 0.0f };
                const auto a = juce::Time::getMillisecondCounterHiRes();
                const auto error = pointwave::renderToFile (*result.data, s, target, p, [] { return false; });
                std::cout << what << ": " << (juce::Time::getMillisecondCounterHiRes() - a) / 1000.0 << " s " << error << "\n";
                target.deleteFile();
            };
            pointwave::RenderSettings s;
            timeRender (s, "WAV 24");
            s.loudness = -16.0f;
            timeRender (s, "WAV 24 + loudness");
            s.loudness = 0.0f;
            s.format = pointwave::RenderSettings::Format::mp3;
            timeRender (s, "MP3 192");
            s.loudness = -16.0f;
            timeRender (s, "MP3 192 + loudness");
        }
        return 0;
    }

    if (argc >= 2 && juce::String (argv[1]) == "effects")
        return runEffectTests() == 0 ? 0 : 1;

    if (argc >= 2 && juce::String (argv[1]) == "truepeak")
    {
        // Sines of known amplitude (-6 dBFS) at many frequencies and phases.
        double worstOver = 0.0, worstUnder = 0.0;
        for (double rate : { 44100.0, 48000.0 })
            for (double freq = 100.0; freq < rate * 0.45; freq *= 1.15)
                for (double phase = 0.0; phase < 1.0; phase += 0.1)
                {
                    juce::AudioBuffer<float> b (1, (int) rate);
                    for (int i = 0; i < b.getNumSamples(); ++i)
                        b.setSample (0, i, (float) juce::jmin (1.0, i / 4000.0) * 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * (freq * i / rate + phase)));
                    const auto s = pointwave::analyseLoudness (b, rate, 0, b.getNumSamples());
                    const double err = s.truePeak - (-6.0206);
                    worstOver = juce::jmax (worstOver, err);
                    worstUnder = juce::jmin (worstUnder, err);
                    if (std::abs (err) > 0.2)
                        std::cout << rate << " Hz rate, " << (int) freq << " Hz, phase " << phase << ": error " << err << " dB\n";
                }
        std::cout << "worst over-read " << worstOver << " dB, worst under-read " << worstUnder << " dB\n";
        return (worstOver > 0.1 || worstUnder < -0.1) ? 1 : 0;
    }

    if (argc < 3 || juce::String (argv[1]) != "loudness")
    {
        std::cout << "usage: PointWaveTests loudness <file>\n";
        return 2;
    }

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (juce::File (juce::String (argv[2]))));
    if (reader == nullptr)
    {
        std::cout << "can't read file\n";
        return 1;
    }

    juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buffer, 0, buffer.getNumSamples(), 0, true, true);

    const auto s = pointwave::analyseLoudness (buffer, reader->sampleRate, 0, buffer.getNumSamples());
    std::cout << "I=" << s.integrated << " LRA=" << s.loudnessRange << " TP=" << s.truePeak
              << " Mmax=" << s.maxMomentary << " Smax=" << s.maxShortTerm << "\n";
    return 0;
}
