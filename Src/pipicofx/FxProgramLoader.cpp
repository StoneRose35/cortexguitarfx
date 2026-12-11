#include "stdint.h"
#include "memoryRegions.h"
#include "pipicofx/FxProgram.hpp"
#include "pipicofx/001_AmpModel.hpp"
#include "pipicofx/002_VibChorus.hpp"
#include "pipicofx/003_Boost.hpp"
#include "pipicofx/004_MonsterCrusher.hpp"
#include "pipicofx/005_Delay.hpp"
#include "pipicofx/006_Compressor.hpp"
#include "pipicofx/007_AmpModelHighGain.hpp"
#include "pipicofx/008_Reverb.hpp"
#include "pipicofx/009_SineModulation.hpp"
#include "pipicofx/010_Reverb2.hpp"
#include "pipicofx/011_Reverb3.hpp"
#include "pipicofx/012_Eq.hpp"
#include "pipicofx/013_AcousticProc.hpp"
#include "pipicofx/014_PitchShifter.hpp"
#include "pipicofx/015_ShimmerVerb.hpp"
#include "pipicofx/016_Tremolo.hpp"
#include "pipicofx/017_FreeVerb.hpp"
#include "pipicofx/018_MultimodeFilter.hpp"
#include "pipicofx/019_XAmp.hpp"
#include "pipicofx/020_Phaser.hpp"
#include "pipicofx/021_PitchShifterExp.hpp"
#include "pipicofx/022_NamA2Lite.hpp"
#include <new>
namespace PiPicoFX {
    __QSPI_CODE
    PiPicoFX::FxProgram * loadProgram(uint8_t index)
    {
        PiPicoFX::FxProgram * res=nullptr;
        switch(index)
        {
            case 0:
                res = new(std::nothrow)  PiPicoFX::AmpModel::AmpModel();
                break;
            case 1:
                res = new(std::nothrow) PiPicoFX::VibChorus::VibChorus();
                break;
            case 2:
                res = new(std::nothrow) PiPicoFX::Boost::Boost();
                break;
            case 3:
                res = new(std::nothrow) PiPicoFX::MonsterCrusher::MonsterCrusher();
                break;
            case 4:
                res = new(std::nothrow) PiPicoFX::Delay::Delay();
                break;
            case 5:
                res = new(std::nothrow) PiPicoFX::Compressor::Compressor();
                break;
            case 6:
                res = new(std::nothrow) PiPicoFX::AmpModelHighGain::AmpModelHighGain();
                break;
            case 7:
                res = new(std::nothrow) PiPicoFX::Reverb::Reverb();
                break;
            case 8:
                res = new(std::nothrow) PiPicoFX::SineModulation::SineModulation();
                break;
            case 9:
                res = new(std::nothrow) PiPicoFX::Reverb2::Reverb2();
                break;
            case 10:
                res = new(std::nothrow) PiPicoFX::Reverb3::Reverb3();
                break;
            case 11:
                res = new(std::nothrow) PiPicoFX::Eq::Eq();
                break;
            case 12:
                res = new(std::nothrow) PiPicoFX::AcousticProc::AcousticProc();
                break;
            case 13:
                res = new(std::nothrow) PiPicoFX::PitchShifter::PitchShifter();
                break;
            case 14:
                res = new(std::nothrow) PiPicoFX::ShimmerVerb::ShimmerVerb();
                break;
            case 15:
                res = new(std::nothrow) PiPicoFX::Tremolo::Tremolo();
                break;
            case 16:
                res = new(std::nothrow) PiPicoFX::FreeVerb::FreeVerb();
                break;
            case 17:
                res = new(std::nothrow) PiPicoFX::MultimodeFilter::MultimodeFilter();
                break;
            case 18:
                res = new(std::nothrow) PiPicoFX::XAmp::XAmp();
                break;
            case 19:
                res = new(std::nothrow) PiPicoFX::Phaser::Phaser();
                break;
            case 20:
                res = new(std::nothrow) PiPicoFX::PitchShifterExp::PitchShifterExp();
                break;
            case 21:
                res = new(std::nothrow) PiPicoFX::NamA2Lite::NamA2Lite();
                break;
            default:
                break;

        }
        return res;
    }
    

    PiPicoFX::FxProgram * loadProgramWithoutSetup(uint8_t index)
    {
        PiPicoFX::FxProgram * res=nullptr;
        switch(index)
        {
            case 0:
                res = new(std::nothrow) PiPicoFX::AmpModel::AmpModel(1);
                break;
            case 1:
                res = new(std::nothrow) PiPicoFX::VibChorus::VibChorus(1);
                break;
            case 2:
                res = new(std::nothrow) PiPicoFX::Boost::Boost(1);
                break;
            case 3:
                res = new(std::nothrow) PiPicoFX::MonsterCrusher::MonsterCrusher(1);
                break;
            case 4:
                res = new(std::nothrow) PiPicoFX::Delay::Delay(1);
                break;
            case 5:
                res = new(std::nothrow) PiPicoFX::Compressor::Compressor(1);
                break;
            case 6:
                res = new(std::nothrow) PiPicoFX::AmpModelHighGain::AmpModelHighGain(1);
                break;
            case 7:
                res = new(std::nothrow) PiPicoFX::Reverb::Reverb(1);
                break;
            case 8:
                res = new(std::nothrow) PiPicoFX::SineModulation::SineModulation(1);
                break;
            case 9:
                res = new(std::nothrow) PiPicoFX::Reverb2::Reverb2(1);
                break;
            case 10:
                res = new(std::nothrow) PiPicoFX::Reverb3::Reverb3(1);
                break;
            case 11:
                res = new(std::nothrow) PiPicoFX::Eq::Eq(1);
                break;
            case 12:
                res = new(std::nothrow) PiPicoFX::AcousticProc::AcousticProc(1);
                break;
            case 13:
                res = new(std::nothrow) PiPicoFX::PitchShifter::PitchShifter(1);
                break;
            case 14:
                res = new(std::nothrow) PiPicoFX::ShimmerVerb::ShimmerVerb(1);
                break;
            case 15:
                res = new(std::nothrow) PiPicoFX::Tremolo::Tremolo(1);
                break;
            case 16:
                res = new(std::nothrow) PiPicoFX::FreeVerb::FreeVerb(1);
                break;
            case 17:
                res = new(std::nothrow) PiPicoFX::MultimodeFilter::MultimodeFilter(1);
                break;
            case 18:
                res = new(std::nothrow) PiPicoFX::XAmp::XAmp(1);
                break;
            case 19:
                res = new(std::nothrow) PiPicoFX::Phaser::Phaser(1);
                break;
            case 20:
                res = new(std::nothrow) PiPicoFX::PitchShifterExp::PitchShifterExp(1);
                break;
            case 21:
                res = new(std::nothrow) PiPicoFX::NamA2Lite::NamA2Lite(1);
                break;
            default:
                break;
        }
        return res;
    }
}