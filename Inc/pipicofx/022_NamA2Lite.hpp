#pragma once
#include "FxProgram.hpp"
extern "C"
{
    #include "audio/gainstage.h"
}
namespace PiPicoFX {
namespace NamA2Lite {
class NamA2Lite : public FxProgram
{
    public:
        NamA2Lite() : FxProgram(1, "NAM A2 Lite", 0, 21)
        {
            this->setup(1);
        }
        NamA2Lite(uint8_t discarded) : FxProgram(1, "NAM A2 Lite", 0, 21)
        {
            (void)discarded;
            this->setup(0);
        }
        ~NamA2Lite() override;
        void processSample(const float* input, float* output) override;
        bool ready() const;
        GainStageDataType presetVolume={
            .gain=1.0f,
            .offset=0.0f
        };
    private:
        void setup(uint8_t);
        uint8_t slot = 0xff;

    class Param1 : public FxProgramParameter
    {
        public:
            Param1(NamA2Lite* program): FxProgramParameter(0xff,"Volume")
            {
                    rawValue = 0x3FF;
                    increment = 1;
                    pData=program;
            };
            void parameterCallback(uint16_t value) override;
            void parameterDisplay(char* output) override;
        private:
            NamA2Lite* pData;
    };

};


}
}
