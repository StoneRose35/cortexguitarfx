#include "pipicofx/022_NamA2Lite.hpp"
#include "pipicofx/MultiAudioProcessor.hpp"
#include "globalConfig.h"
#include "memoryRegions.h"
#ifndef HARDWARE
#include <cstdio>
#endif
extern "C" {
#include "nam_a2lite.h"
#include "namb_reader.h"
#include "stringFunctions.h"
extern const uint8_t nam_capture_start[], nam_capture_end[];
}

static_assert(F_SAMPLING == 48000, "NAM A2-Lite requires 48 kHz audio");
static_assert(AUDIO_BUFFER_SIZE <= NAM_A2LITE_MAX_BUFFER_SIZE, "NAM block size is too small");

namespace {
__DTCM_BSS nam_a2lite_weights_t weights;
__DTCM_BSS nam_a2lite_t engine;
nam_a2lite_state_t state;
uint8_t used[MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH];
uint8_t weightsReady;



bool loadCapture()
{
    if (weightsReady) return true;
    namb_model_t model;
    size_t size = nam_capture_end - nam_capture_start;
    namb_status_t status = namb_parse(nam_capture_start, size, &model);
    if (status == NAMB_OK) status = namb_verify_crc(nam_capture_start, size);
    if (status == NAMB_OK) status = namb_check_a2lite(&model);
    if (status != NAMB_OK)
    {
        return false;
    }
    if (model.sample_rate != F_SAMPLING ||
        nam_a2lite_load_weights(&weights, model.weights, model.weight_count) != 0)
    {
        return false;
    }
    weightsReady = true;
    return true;
}
}

using namespace PiPicoFX::NamA2Lite;
/*
NamA2Lite::NamA2Lite(bool metadataOnly) : FxProgram(1, "NAM A2 Lite", 0, 21)
{
    addParameter(new Param1(this));
    FxProgram::setup(!metadataOnly);
    if (metadataOnly || !loadCapture()) return;
    for (uint8_t i = 0; i < MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH; ++i)
        if (!used[i])
        {
            used[i] = true;
            slot = i;
            nam_a2lite_init(&engines[i], &weights, &states[i]);
            nam_a2lite_prewarm(&engines[i]);
            return;
        }
}
*/
NamA2Lite::~NamA2Lite()
{
    if (slot != 0xff) used[slot] = false;
}

bool NamA2Lite::ready() const { return slot != 0xff; }

__ITCM_CODE
float NamA2Lite::processSample(float input)
{
    float output;
    const float* inp[1];
    *inp = &input;
    float* out[]={&output};
    //processBlock(&input, &output, 1);
    nam_a2lite_process(&engine, inp, out, 1);
    output = output*presetVolume.gain;
    return output;
}
/*
void NamA2Lite::processBlock(const float* input, float* output, uint32_t count)
{
    if (!isOn())
    {
        for (uint32_t i = 0; i < count; ++i) output[i] = input[i];
        return;
    }
    while (count)
    {
        uint32_t n = count > NAM_A2LITE_MAX_BUFFER_SIZE ? NAM_A2LITE_MAX_BUFFER_SIZE : count;
        const float* in[] = {input};
        float* out[] = {output};
        nam_a2lite_process(&engines[slot], in, out, n);
        for (uint32_t i = 0; i < n; ++i) output[i] *= volume;
        input += n;
        output += n;
        count -= n;
    }
}*/

void NamA2Lite::Param1::parameterCallback(uint16_t val)
{
    pData->presetVolume.gain = ((float)val)/1024.0f; // 0.0f up to 4.0f
    rawValue = val;
}

void NamA2Lite::NamA2Lite::setup(uint8_t allocateMemory)
{
    if(allocateMemory)
    {
        loadCapture();
        nam_a2lite_init(&engine, &weights, &state);
        nam_a2lite_prewarm(&engine);
    }
}

void NamA2Lite::Param1::parameterDisplay(char*res)
{
    uint16_t dVal;
    dVal=(uint16_t)(pData->presetVolume.gain*10000.0f);
    decimalUInt16ToChar(dVal,res,2);
    appendToString(res,"%");
}
