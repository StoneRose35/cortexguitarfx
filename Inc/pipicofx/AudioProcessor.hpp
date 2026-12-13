#pragma once
#include <stdint.h>
namespace PiPicoFX {
    class AudioProcessor
    {
        public:
            // processes AUDIO_BUFFER_SIZE samples; input and output must not overlap
            virtual void processSample(const float* input, float* output);
            virtual ~AudioProcessor()=default;
    };
};
