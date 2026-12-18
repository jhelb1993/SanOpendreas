// NDSP owns one mono channel per shared sound-manager slot.
#include <3ds.h>
#include "audio/aehardware.h"
#include <cstring>

namespace aehw {
namespace {
struct Channel {
    ndspWaveBuf wave[2];
    unsigned volume, pan;
    void mix(int channel) const {
        float gain = volume / float(VOL_MAX), right = pan / 127.f;
        float levels[12] = {gain * (1 - right), gain * right};
        ndspChnSetMix(channel, levels);
    }
};
Channel channels[SFX_CHANNELS];
} // namespace
void stop(int ch) {
    ndspChnWaveBufClear(ch);
    auto &v = channels[ch];
    if (v.wave[0].data_pcm16)
        linearFree(v.wave[0].data_pcm16);
    v = {};
}
void play(int ch, const Sample &sample, unsigned volume, unsigned pan, unsigned hz) {
    stop(ch);
    auto &v = channels[ch];
    auto &first = v.wave[0];
    first.data_pcm16 = (s16 *)linearAlloc(sample.bytes);
    if (!first.data_pcm16)
        return;
    memcpy(first.data_pcm16, sample.data, sample.bytes);
    DSP_FlushDataCache(first.data_pcm16, sample.bytes);
    first.nsamples = sample.numSamples;
    first.looping = sample.loopStart == 0;
    v.volume = volume;
    v.pan = pan;
    v.mix(ch);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    ndspChnSetRate(ch, hz);
    ndspChnWaveBufAdd(ch, &first);
    if (sample.loopStart > 0 && unsigned(sample.loopStart) < sample.numSamples) {
        auto &loop = v.wave[1];
        loop.data_pcm16 = first.data_pcm16 + sample.loopStart;
        loop.nsamples = sample.numSamples - sample.loopStart;
        loop.looping = true;
        ndspChnWaveBufAdd(ch, &loop);
    }
}
void setVolume(int ch, unsigned vol) {
    channels[ch].volume = vol;
    channels[ch].mix(ch);
}
void setPan(int ch, unsigned pan) {
    channels[ch].pan = pan;
    channels[ch].mix(ch);
}
void setFreq(int ch, unsigned hz) { ndspChnSetRate(ch, hz); }
uint32_t sfxMask() { return (1u << SFX_CHANNELS) - 1; }
uint32_t activeMask() {
    uint32_t mask = 0;
    for (int ch = 0; ch < SFX_CHANNELS; ch++) {
        auto &v = channels[ch];
        if (!v.wave[0].data_pcm16)
            continue;
        if (v.wave[0].status != NDSP_WBUF_DONE || v.wave[1].looping)
            mask |= 1u << ch;
        else
            stop(ch);
    }
    return mask;
}
} // namespace aehw
