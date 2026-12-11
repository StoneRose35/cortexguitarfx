#ifdef __cplusplus
#include "pipicofx/MultiAudioProcessor.hpp"
extern "C" {
#endif
#include "stdint.h"
#include "sai.h"
#include "timer.h"
#include "system.h"
#include "globalConfig.h"
#include "memoryRegions.h"
#include "audio/audiotools.h"
#include "usb/usb_audio.h"
#include "audio/looper.h"
#include "pipicofx/pipicofxui.h"

#define AVERAGING_LOWPASS_CUTOFF 0.000305f // 10/32768


__DTCM_DATA
volatile int16_t fadeCounter;
uint16_t bufferCnt;

extern MultiAudioProcessor audioProcessor;


__QSPI_CODE
void initAudioEngine(void)
{
    // set default NaN (bit 25) to status quiet nan
    // and flush to zero moe (bit 24) to convert denormalized ins and outs to 0.0 
    // for both the current fpscr and the default fpscr
    uint32_t fpscr;
    __asm__ volatile("vmrs %0, fpscr" : "=r"(fpscr));
    fpscr |= (1u << 24) | (1u << 25);
    __asm__ volatile("vmsr fpscr, %0" : : "r"(fpscr));
    *(volatile uint32_t*)0xE000EF3Cu |= (1u << 24) | (1u << 25);
    // initialize the multi fx processor
    audioProcessor=MultiAudioProcessor();
}

__ITCM_CODE
void processAudioBuffers(void)
{
    int32_t inputSampleInt,outputSampleInt,leftOutputSample,rightOutputSample;
    uint32_t ticStart,ticEnd;
    int32_t* audioBufferPtr,*audioBufferInputPtr;
    float inputSample,outputSample,avgIn,avgOut;
    float inputFrames[AUDIO_BUFFER_SIZE], outputFrames[AUDIO_BUFFER_SIZE];
    uint8_t frameCnt=0;


    extern volatile uint8_t programChangeState;
    extern volatile uint16_t audioState;
    extern volatile uint16_t audioTransferState;
    extern volatile uint32_t cpuLoad;
    extern float avgInOld,avgOutOld;
    extern uint32_t task;
    extern LooperDataType looper;
    ticStart = getTimeLW();
    audioBufferPtr = getEditableAudioBufferHiRes();
    audioBufferInputPtr = getInputAudioBufferHiRes();
    for (uint32_t c=0;c<AUDIO_BUFFER_SIZE*2;c+=2) // count in frame of 4 bytes or two  24bit samples
    {

        
        // convert raw input to float
        #ifdef EXTENSION_BOARD
            inputSampleInt = ((int32_t)(((uint32_t)*(audioBufferInputPtr + c + 1)) << 8) >> 8) + 
                             ((int32_t)(((uint32_t)*(audioBufferInputPtr + c)) << 8) >> 8);
        #else

            #ifdef PCM3060_CODEC_INTERNAL
            inputSampleInt = ((int32_t)(((uint32_t)*(audioBufferInputPtr + c + 1)) << 8) >> 8);
            #else
            inputSampleInt = ((int32_t)(((uint32_t)*(audioBufferInputPtr + c)) << 8) >> 8);
            #endif
        #endif
        inputSample=(float)inputSampleInt;
        inputSample /= 8388608.0f;
        #ifdef EXTENSION_BOARD
        if (inputSample < -1.0f || inputSample > 1.0f)
        {
            audioState |= AUDIO_STATE_INPUT_CLIPPED;
        }
        #endif


        if (inputSample < 0.0f)
        {
            avgIn = -inputSample;
        }
        else
        {
            avgIn = inputSample;
        }
        avgInOld = avgInOld + AVERAGING_LOWPASS_CUTOFF*(avgIn - avgInOld); //AVERAGING_LOWPASS_CUTOFF*avgIn + ((1.0f-AVERAGING_LOWPASS_CUTOFF)*avgInOld);

        inputFrames[frameCnt++] = inputSample;
    }


    // to do: array copy because of NAM processor which needs to process 16 samples at once
    if (programChangeState != 3) // processing
    {
        outputSample = audioProcessor.processSample(inputSample); 
    }
    else
    {
        outputSample = inputSample;
    }

    frameCnt = 0;
    for (uint32_t c=0;c<AUDIO_BUFFER_SIZE*2;c+=2) // count in frame of 4 bytes or two  24bit samples
    {
        inputSample = inputFrames[frameCnt];
        outputSample = outputFrames[frameCnt++];

            if (programChangeState == 2)// fadeout
            {
                outputSample = (((float)(32767 - fadeCounter)*inputSample) + (((float)fadeCounter*outputSample)))/32767.0f;
                fadeCounter -= 256;
                if (fadeCounter < 0)
                {
                    fadeCounter = 0;
                    programChangeState=3;
                }
            }
            else if (programChangeState==4) // fadein
            {
                outputSample = (((float)(32767 - fadeCounter)*inputSample) + (((float)fadeCounter*outputSample)))/32767.0f;
                fadeCounter += 256;
                if (fadeCounter < 0) // overrun
                {
                    programChangeState = 0;
                }
            }

            outputSample = LooperProcessSample(outputSample,&looper);

            if (programChangeState == 1)
            {
                fadeCounter = 32767;
                programChangeState = 2;
            }

            outputSample=clip(outputSample,getAudioStatePtr());
            outputSampleInt=((int32_t)(outputSample*8388607.0f));
            if (USBAudioMixSample(outputSampleInt, &leftOutputSample, &rightOutputSample) != 0U)
            {
                *getAudioStatePtr() |= (1U << AUDIO_STATE_OUTPUT_CLIPPED);
            }
            float leftMagnitude = (leftOutputSample < 0) ? -(float)leftOutputSample : (float)leftOutputSample;
            float rightMagnitude = (rightOutputSample < 0) ? -(float)rightOutputSample : (float)rightOutputSample;
            avgOut = (leftMagnitude + rightMagnitude) / 16777216.0f;
            avgOutOld = avgOutOld + AVERAGING_LOWPASS_CUTOFF*(avgOut - avgOutOld);
            *(audioBufferPtr+c) = leftOutputSample;
            *(audioBufferPtr+c+1) = rightOutputSample;
        
    }
    task &= ~((1 << TASK_PROCESS_AUDIO) | (1 << TASK_PROCESS_AUDIO_INPUT));
    bufferCnt++;
    if (bufferCnt == UI_UPDATE_IN_SAMPLE_BUFFERS)
    {
        bufferCnt = 0;
        task |= (1 << TASK_UPDATE_AUDIO_UI);
    }

    ticEnd = getTimeLW();
    if(ticEnd > ticStart)
    {
        cpuLoad = ticEnd-ticStart;
        cpuLoad = cpuLoad*196; // *256*256*F_SAMPLING/AUDIO_BUFFER_SIZE/1000000;
        cpuLoad = cpuLoad >> 8;
    }
    audioTransferState=0;
}

#ifdef __cplusplus
}
#endif
