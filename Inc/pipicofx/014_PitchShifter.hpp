
#pragma once
#include "FxProgram.hpp"
extern "C" {
#include <stdint.h>
#include "stringFunctions.h"
#include "audio/gainstage.h"
#include "audio/pitchshifter.h"
#include "picofxCore.hpp"
}

namespace PiPicoFX {
    namespace PitchShifter {
        class PitchShifter : public FxProgram
        {
            public:
                PitchShifter() : FxProgram(6,"Pitchshifter",8192<<2,13){
                    this->setup(1);
                };
                PitchShifter(uint8_t discarded) : FxProgram(4,"Pitchshifter",8192<<2,13){
                    (void)discarded;
                    this->setup(0);
                };
                ~PitchShifter();
                float processOneSample(float);
                GainStageDataType presetVolume={
                    .gain=1.0f,
                    .offset=0.0f
                };
                GrainsDataType pitchShifter={

                };
                float mix;

            private:
                void setup(uint8_t);
        };

        class Param1:  public FxProgramParameter
        {
            public:
                Param1(PitchShifter* p) :FxProgramParameter(0,"ShiftAmt")
                {
                    rawValue = 0;
                    increment = 512;
                    pData=p;
                };
                void parameterCallback(uint16_t val);
                void parameterDisplay(char* chrbfr);
            private:
                PitchShifter * pData;
        };
        class Param2:  public FxProgramParameter
        {
            public:
                Param2(PitchShifter* p) :FxProgramParameter(1,"Mix")
                {
                    rawValue = 0;
                    increment = 1;
                    pData=p;
                };
                void parameterCallback(uint16_t val);
                void parameterDisplay(char* chrbfr);
            private:
                PitchShifter * pData;
        };
        class Param3:  public FxProgramParameter
        {
            public:
                Param3(PitchShifter* p) :FxProgramParameter(2,"AvgDelay")
                {
                    rawValue = 0;
                    increment = 1;
                    pData=p;
                };
                void parameterCallback(uint16_t val);
                void parameterDisplay(char* chrbfr);
            private:
                PitchShifter * pData;
        };
        class Param4: public FxProgramParameter
        {
            public:
                Param4(PitchShifter* p) :FxProgramParameter(255,"Interp")
                {
                    rawValue = 0;
                    increment = 1024;
                    pData=p;
                };
                void parameterCallback(uint16_t val);
                void parameterDisplay(char* chrbfr);
            private:
                PitchShifter * pData;
        };
        class Param5: public FxProgramParameter
        {
            public:
                Param5(PitchShifter* p) :FxProgramParameter(255,"EnvStp")
                {
                    rawValue = 0;
                    increment = 1024;
                    pData=p;
                };
                void parameterCallback(uint16_t val);
                void parameterDisplay(char* chrbfr);
            private:
                PitchShifter * pData;
        };
        class Param6:  public FxProgramParameter
        {
            public:
                Param6(PitchShifter* p) :FxProgramParameter(255,"Volume")
                {
                    rawValue = 1023;
                    increment = 1;
                    pData=p;
                };
                void parameterCallback(uint16_t val);
                void parameterDisplay(char* chrbfr);
            private:
                PitchShifter * pData;
        };
    }
}
