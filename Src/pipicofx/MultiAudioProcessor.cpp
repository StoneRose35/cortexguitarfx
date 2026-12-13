#include "pipicofx/MultiAudioProcessor.hpp"
#include "globalConfig.h"

using namespace PiPicoFX;

MultiAudioProcessor::MultiAudioProcessor()
{
    this->processors = new AudioProcessor*[MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH];
    for(uint8_t c=0;c<MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH;c++)
    {
        this->processors[c]=0;
    }
    this->routing = MULTI_AUDIO_PROCESSOR_ROUTING_3S;
    this->processorArrayLength=MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH;
}

uint8_t MultiAudioProcessor::addFxProgram(AudioProcessor*prg,uint8_t pos){
    if (pos < MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH)
    {
        this->processors[pos] = prg;
        return 0;
    }
    return 1;
}

AudioProcessor * MultiAudioProcessor::removeFxProgram(uint8_t pos)
{
    AudioProcessor * retval;
    if (pos < MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH && *(this->processors +pos) != 0)
    {
        retval = *(this->processors + pos);
        this->processors[pos]= 0;
        return retval;
    }
    return 0;
}

AudioProcessor * MultiAudioProcessor::getFxProgram(uint8_t pos)
{
    if (pos < MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH)
    {
        return this->processors[pos];
    }
    return nullptr;
}
/*
void MultiAudioProcessor::swapPrograms(uint8_t posA,uint8_t posB)
{
    AudioProcessor * swapBfr;
    if (posA < MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH && posB < MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH)
    {
        swapBfr = *(this->processors + posA);
        *(this->processors + posA) = *(this->processors + posB);
        *(this->processors + posB) = swapBfr;
    }
}
    */

uint8_t MultiAudioProcessor::getProgramListLength()
{
    return MULTI_AUDIO_PROCESSOR_DEFAULT_LENGTH;
}

MultiAudioProcessor::~MultiAudioProcessor()
{
    delete *this->processors;
}

uint8_t MultiAudioProcessor::getRouting()
{
    return this->routing;
}

uint8_t MultiAudioProcessor::setRouting(uint8_t r)
{
    if (r < 5)
    {
        this->routing = r;
        return 0;
    }
    return 1;
}

namespace {
// runs p on buf in place, tmp is scratch space
void applySerial(AudioProcessor* p, float* buf, float* tmp)
{
    p->processSample(buf, tmp);
    for (uint32_t c = 0; c < AUDIO_BUFFER_SIZE; c++) buf[c] = tmp[c];
}

// adds the output of p, fed with in, to acc
void addParallel(AudioProcessor* p, const float* in, float* acc, float* tmp)
{
    p->processSample(in, tmp);
    for (uint32_t c = 0; c < AUDIO_BUFFER_SIZE; c++) acc[c] += tmp[c];
}
}

void MultiAudioProcessor::processSample(const float* s, float* sampleOut)
{
    float tmp[AUDIO_BUFFER_SIZE];
    AudioProcessor* p0 = this->processors[0];
    AudioProcessor* p1 = this->processors[1];
    AudioProcessor* p2 = this->processors[2];
    uint32_t c;
    switch (this->routing)
    {
        case MULTI_AUDIO_PROCESSOR_ROUTING_3S:
            for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = s[c];
            if (p0 != 0) applySerial(p0, sampleOut, tmp);
            if (p1 != 0) applySerial(p1, sampleOut, tmp);
            if (p2 != 0) applySerial(p2, sampleOut, tmp);
            break;
        case MULTI_AUDIO_PROCESSOR_ROUTING_3P:
            if (p0 == 0 && p1 == 0 && p2 == 0)
            {
                for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = s[c];
                break;
            }
            for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = 0.0f;
            if (p0 != 0) addParallel(p0, s, sampleOut, tmp);
            if (p1 != 0) addParallel(p1, s, sampleOut, tmp);
            if (p2 != 0) addParallel(p2, s, sampleOut, tmp);
            break;
        case MULTI_AUDIO_PROCESSOR_ROUTING_S_2P:
            for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = s[c];
            if (p0 != 0) applySerial(p0, sampleOut, tmp);
            if (p1 != 0) addParallel(p1, sampleOut, sampleOut, tmp);
            if (p2 != 0) addParallel(p2, sampleOut, sampleOut, tmp);
            break;
        case MULTI_AUDIO_PROCESSOR_ROUTING_2P_S:
            if (p0 == 0 && p1 == 0)
            {
                for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = s[c];
            }
            else
            {
                for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = 0.0f;
                if (p0 != 0) addParallel(p0, s, sampleOut, tmp);
                if (p1 != 0) addParallel(p1, s, sampleOut, tmp);
            }
            if (p2 != 0) applySerial(p2, sampleOut, tmp);
            break;
        case MULTI_AUDIO_PROCESSOR_ROUTING_2S_P:
            for (c = 0; c < AUDIO_BUFFER_SIZE; c++) sampleOut[c] = s[c];
            if (p0 != 0) applySerial(p0, sampleOut, tmp);
            if (p1 != 0) applySerial(p1, sampleOut, tmp);
            if (p2 != 0) addParallel(p2, s, sampleOut, tmp);
            break;
    }
}
