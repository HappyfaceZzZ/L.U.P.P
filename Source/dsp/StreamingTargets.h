#pragma once

// Loudness normalisation of streaming services, used for the "how will this sound
// on Spotify" preview. Spotify publishes its rules (target, and positive gain only
// up to 1 dB below full scale except in Loud mode, which uses a limiter). The other
// values are commonly reported/observed figures and are marked approximate.

#include <algorithm>
#include <cmath>

namespace lupp
{

struct StreamingPlatform
{
    const char* name;
    float targetLufs;
    enum class Boost { None, HeadroomLimited, Limiter } boost;
    bool approximate;
};

inline constexpr StreamingPlatform kStreamingPlatforms[] = {
    { "Spotify",        -14.0f, StreamingPlatform::Boost::HeadroomLimited, false },
    { "Spotify Loud",   -11.0f, StreamingPlatform::Boost::Limiter,         false },
    { "Spotify Quiet",  -19.0f, StreamingPlatform::Boost::HeadroomLimited, false },
    { "Apple Music",    -16.0f, StreamingPlatform::Boost::HeadroomLimited, true  },
    { "YouTube",        -14.0f, StreamingPlatform::Boost::None,            true  },
    { "TIDAL",          -14.0f, StreamingPlatform::Boost::None,            true  },
    { "Amazon Music",   -14.0f, StreamingPlatform::Boost::None,            true  },
    { "Deezer",         -15.0f, StreamingPlatform::Boost::None,            true  },
};
inline constexpr int kNumStreamingPlatforms = (int) (sizeof (kStreamingPlatforms) / sizeof (kStreamingPlatforms[0]));

// Gain (dB) the platform applies to a track with this integrated loudness and true peak.
// Returns 0 when the loudness is unknown.
inline float streamingGainDb (const StreamingPlatform& p, float integratedLufs, float truePeakDb)
{
    if (std::isnan (integratedLufs) || integratedLufs < -69.0f)
        return 0.0f;

    float gain = p.targetLufs - integratedLufs;
    if (gain > 0.0f)
    {
        switch (p.boost)
        {
            case StreamingPlatform::Boost::None:            gain = 0.0f; break;
            case StreamingPlatform::Boost::HeadroomLimited: gain = std::max (0.0f, std::min (gain, -1.0f - truePeakDb)); break;
            case StreamingPlatform::Boost::Limiter:         break;
        }
    }
    return gain;
}

} // namespace lupp
