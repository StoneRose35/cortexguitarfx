#include "pipicofx/AudioProcessor.hpp"
#include "memoryRegions.h"
#include "globalConfig.h"
using namespace PiPicoFX;
__QSPI_CODE
void AudioProcessor::processSample(const float* input, float* output)
{
    for (uint32_t c = 0; c < AUDIO_BUFFER_SIZE; c++)
    {
        output[c] = input[c]*0.0f;
    }
}
