#pragma once

#include "audio/RenderSource.h"

namespace pointwave
{
// Writes a CBR MP3 with LAME, encoding pieces of the audio on all CPU cores at once.
//
// Each piece is encoded from a few frames before its start (so the encoder is warmed up and
// its frames line up with a single-pass encode) to a few frames after its end, and the extra
// frames are dropped. With more than one piece the bit reservoir is off, so every frame stands
// alone and the pieces join without a seam (at 128 kbps and up this costs nothing audible).
// Background thread. `threads` 0 = one per core. Returns an error, or empty on success.
juce::String encodeMp3 (const RenderSource& source, int kbps, const juce::File& target,
                        std::atomic<float>& progress, const std::function<bool()>& shouldCancel,
                        int threads = 0);

// Pieces shorter than this aren't worth splitting: one piece, encoded the usual way.
constexpr double mp3MinPieceSeconds = 45.0;
} // namespace pointwave
