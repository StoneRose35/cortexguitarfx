#include "pipicofx/019_XAmp.hpp"

extern "C" {
#include <stdint.h>
#include "stringFunctions.h"
#include "ln.h"
#include "audio/gainstage.h"
#include "audio/multimodefilter.h"
#include "audio/genericDistortionSimple.h"
#include "memoryRegions.h"
#include "globalConfig.h"
}

using namespace PiPicoFX;

__ITCM_CODE
float XAmp::XAmp::processOneSample(float sampleIn)
{
    float newIn=0.0f;
    if (this->isOn())
    {
        newIn = sampleIn;
    }
    newIn = gainStageProcessSample(newIn,&gain);
    newIn = gdsGetValue(newIn,&distortion)*0.5f;
    newIn = MMFilterProcessSample(newIn,&lowpass);
    if (!this->isOn())
    {
        return (sampleIn + newIn);
    }
    return newIn;
}

void XAmp::XAmp::setup(uint8_t allocateMemory)
{
    /*
    float  points[8];
    points[0]=0.1f;
    points[1]=0.1f;
    points[2]=0.2f;
    points[3]=0.2f;
    points[4]=0.6f;
    points[5]=0.6f;
    points[6]=0.7f;
    points[7]=0.7f;
    */
   if (allocateMemory)
    {
        float  points[4];
        points[0]=0.1f;
        points[1]=0.1f;
        points[2]=0.6f;
        points[3]=0.93f;
        MMFilterSetResonance(0.3f,&this->lowpass);
        gdsSetAllPoints(points,&distortion);
    }
    this->addParameter(new Param1(this));
    this->addParameter(new Param2(this));
    this->addParameter(new Param3(this));
    FxProgram::setup(allocateMemory);
}

XAmp::XAmp::~XAmp()
{
}

void XAmp::Param1::parameterCallback(uint16_t val)
{
    pData->gain.gain = 1.0f + ((float)val)/64.0f; // 1.0f up to 64.0f
    rawValue = val;
}

void XAmp::Param1::parameterDisplay(char*res)
{
    uint16_t dVal;
    dVal=(uint16_t)(pData->gain.gain*1000.0f);
    decimalUInt16ToChar(dVal,res,1);
    appendToString(res,"%");
}


void XAmp::Param2::parameterCallback(uint16_t val)// lowpass cut
{
    MMFilterSetCutoff(0.001f*toExp((float)(val)*0.0016868f),&this->pData->lowpass);
    rawValue=val;
}

void XAmp::Param2::parameterDisplay(char* res)
{
    decimalUInt16ToChar(rawValue/41,res,2);
}



void XAmp::Param3::parameterCallback(uint16_t val)
{
    pData->presetVolume.gain = ((float)val)/1024.0f; // 0.0f up to 4.0f
    rawValue = val;
}

void XAmp::Param3::parameterDisplay(char*res)
{
    uint16_t dVal;
    dVal=(uint16_t)(pData->presetVolume.gain*10000.0f);
    decimalUInt16ToChar(dVal,res,2);
    appendToString(res,"%");
}

