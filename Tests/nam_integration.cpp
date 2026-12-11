#include "pipicofx/022_NamA2Lite.hpp"
#include "pipicofx/MultiAudioProcessor.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

extern "C" {
#include "nam_a2lite.h"
#include "namb_reader.h"
extern const unsigned char nam_capture_start[], nam_capture_end[];
}

class Stateful : public PiPicoFX::AudioProcessor
{
public:
    explicit Stateful(float factor) : factor(factor) {}
    float processSample(float input) override
    {
        previous = input * factor + previous * 0.1f;
        return previous;
    }
private:
    float factor, previous = 0;
};

static void checkRoutings()
{
    for (int routing = 0; routing < 5; ++routing)
        for (int mask = 0; mask < 8; ++mask)
        {
            PiPicoFX::MultiAudioProcessor sample, block;
            Stateful s0(0.7f), s1(0.8f), s2(0.9f);
            Stateful b0(0.7f), b1(0.8f), b2(0.9f);
            PiPicoFX::AudioProcessor* s[] = {&s0, &s1, &s2};
            PiPicoFX::AudioProcessor* b[] = {&b0, &b1, &b2};
            sample.setRouting(routing);
            block.setRouting(routing);
            for (int p = 0; p < 3; ++p)
                if (mask & (1 << p))
                {
                    sample.addFxProgram(s[p], p);
                    block.addFxProgram(b[p], p);
                }
            float input[37], expected[37], actual[37];
            for (int i = 0; i < 37; ++i) input[i] = std::sin(i * 0.13f);
            for (int i = 0; i < 37; ++i) expected[i] = sample.processSample(input[i]);
            block.processBlock(input, actual, 37);
            for (int i = 0; i < 37; ++i) assert(std::fabs(expected[i] - actual[i]) < 1e-6f);
            for (int p = 0; p < 3; ++p) { sample.removeFxProgram(p); block.removeFxProgram(p); }
        }
}

static void checkNam()
{
    using PiPicoFX::NamA2Lite::Program;
    Program metadata(true);
    assert(!metadata.ready() && metadata.getIndex() == 21 && metadata.getParameterCount() == 1);
    Program nam;
    Program second;
    assert(nam.ready() && second.ready());

    namb_model_t model;
    size_t size = nam_capture_end - nam_capture_start;
    assert(namb_parse(nam_capture_start, size, &model) == NAMB_OK);
    assert(namb_verify_crc(nam_capture_start, size) == NAMB_OK);
    assert(namb_check_a2lite(&model) == NAMB_OK);
    static nam_a2lite_weights_t weights;
    static nam_a2lite_state_t state;
    static nam_a2lite_t reference;
    assert(nam_a2lite_load_weights(&weights, model.weights, model.weight_count) == 0);
    nam_a2lite_init(&reference, &weights, &state);
    nam_a2lite_prewarm(&reference);
    nam.switchOn();
    second.switchOn();

    float input[16], expected[16], actual[16], other[16];
    for (int block = 0; block < 40; ++block)
    {
        for (int i = 0; i < 16; ++i) input[i] = 0.2f * std::sin((block * 16 + i) * 0.031f);
        const float* in[] = {input};
        float* out[] = {expected};
        nam_a2lite_process(&reference, in, out, 16);
        nam.processBlock(input, actual, 16);
        second.processBlock(input, other, 16);
        for (int i = 0; i < 16; ++i)
        {
            assert(std::fabs(expected[i] - actual[i]) < 1e-6f);
            assert(std::fabs(expected[i] - other[i]) < 1e-6f);
        }
    }
    nam.switchOff();
    nam.processBlock(input, actual, 16);
    for (int i = 0; i < 16; ++i) assert(actual[i] == input[i]);
    nam.switchOn();
    nam.getParameter(0)->parameterCallback(0);
    nam.processBlock(input, actual, 16);
    for (float value : actual) assert(value == 0.0f);
}

static void checkNamInRoutings()
{
    for (int routing = 0; routing < 5; ++routing)
        for (int position = 0; position < 3; ++position)
        {
            PiPicoFX::NamA2Lite::Program sampleNam, blockNam;
            assert(sampleNam.ready() && blockNam.ready());
            sampleNam.switchOn();
            blockNam.switchOn();
            Stateful s0(0.7f), s1(0.8f), s2(0.9f);
            Stateful b0(0.7f), b1(0.8f), b2(0.9f);
            PiPicoFX::AudioProcessor* s[] = {&s0, &s1, &s2};
            PiPicoFX::AudioProcessor* b[] = {&b0, &b1, &b2};
            s[position] = &sampleNam;
            b[position] = &blockNam;
            PiPicoFX::MultiAudioProcessor sample, block;
            sample.setRouting(routing);
            block.setRouting(routing);
            for (int p = 0; p < 3; ++p)
            {
                sample.addFxProgram(s[p], p);
                block.addFxProgram(b[p], p);
            }
            for (int batch = 0; batch < 8; ++batch)
            {
                float input[16], expected[16];
                for (int i = 0; i < 16; ++i)
                    input[i] = 0.2f * std::sin((batch * 16 + i) * 0.07f);
                for (int i = 0; i < 16; ++i) expected[i] = sample.processSample(input[i]);
                block.processBlock(input, input, 16);
                for (int i = 0; i < 16; ++i)
                    assert(std::fabs(expected[i] - input[i]) < 1e-4f);
            }
            for (int p = 0; p < 3; ++p) { sample.removeFxProgram(p); block.removeFxProgram(p); }
        }
}

int main()
{
    checkRoutings();
    checkNam();
    checkNamInRoutings();
    std::puts("NAM integration tests passed");
}
