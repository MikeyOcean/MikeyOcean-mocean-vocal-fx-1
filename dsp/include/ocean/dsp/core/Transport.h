#pragma once

namespace ocean::dsp
{
    /** Host transport for one block (or chunk). ppq is the position of the block's first sample. */
    struct TransportInfo
    {
        double bpm       = 120.0;
        bool   hasTempo  = false;
        bool   isPlaying = false;
        bool   hasPpq    = false;
        double ppq       = 0.0;
    };
}
