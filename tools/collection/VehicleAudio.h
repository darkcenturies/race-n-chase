#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

// Original mono effects. A short bank built at load time keeps every voice in
// the game's spatial mixer, including pause, mute, pitch and channel stealing.
namespace VehicleAudio {
enum Voice { Relay, Motor, Compression, Catch, Cut, Click, Pop, Flap, Bump, Grind, Crunch, Count };
constexpr unsigned Rate = 24000;
inline std::vector<int16_t> Render(Voice voice)
{
    constexpr unsigned ms[] = {145,800,800,425,570,230,1270,800,180,800,420};
    static_assert(sizeof(ms)/sizeof(*ms) == Count);
    std::vector<int16_t> pcm(ms[voice]*Rate/1000);
    uint32_t seed = 907673u + unsigned(voice);
    float bass = 0, mid = 0, high = 0;
    for(unsigned i=0; i<pcm.size(); ++i) {
        seed = seed*1664525u+1013904223u;
        const float noise = (seed>>8)/8388608.f-1.f;
        bass += .045f*(noise-bass);
        mid += .32f*(noise-mid);
        high += .76f*(noise-high);
        const float air = high-mid, body = mid-bass;
        const float t = float(i)/Rate;
        auto wave = [](float cycles) { return std::sin(6.2831853f*cycles); };
        auto impulse = [&](float start,float decay,float hz) {
            float u = t-start;
            return u<0 ? 0.f : std::exp(-decay*u)*(.58f*wave(u*hz)+.28f*wave(u*hz*2.37f)+body);
        };
        float v = 0;
        switch(voice) {
        case Relay: case Click:
            v = impulse(0,83,625)+impulse(.021f,59,318)+
                impulse(voice==Click ? .128f : .052f,105,467)*.54f;
            break;
        case Motor: {
            // Periodic load on the armature as each cylinder compresses.
            float load = wave(t*6.25f), phase = 287.5f*t+.54f*load+.06f*wave(t*12.5f);
            v = (.73f-.22f*load)*(.41f*wave(phase)+.21f*wave(phase*2)+
                .14f*wave(phase*5)+.52f*body+.32f*air);
            break;
        }
        case Compression: {
            float u = std::fmod(t,.16f);
            v = std::exp(-u*17)*(.82f*wave(104*u-162*u*u)+.37f*wave(211*u)+
                .72f*bass+.47f*body)+.15f*wave(t*51.25f);
            break;
        }
        case Catch: case Cut: {
            float cycles = voice==Catch ? (14+37*t)*t : (27-22*t)*t;
            float env = std::exp(-t*(voice==Catch ? 6.f : 4.7f));
            v = env*(wave(cycles*3)+.47f*wave(cycles*6)+1.6f*bass+.59f*body)*
                (.82f+.36f*wave(cycles)) + impulse(voice==Catch ? .03f : .26f,32,115)*.64f;
            break;
        }
        case Pop:
            v = impulse(0,38,136)*1.6f + impulse(.012f,21,75)+
                std::exp(-t*9)*(2.2f*body+1.6f*air)+std::exp(-t*2.4f)*(.66f*air+.31f*body);
            break;
        case Flap:
            for(int j=0;j<4;++j)
                v += impulse(.009f+j*.2f,35,86+j*3)*.95f + impulse(.046f+j*.2f,52,157)*.42f;
            v += .33f*body+.61f*bass;
            break;
        case Bump: v = impulse(0,29,79)+.7f*impulse(.026f,37,248); break;
        case Grind:
            v = (.56f+.26f*wave(15*t)+.18f*wave(33.75f*t))*
                (air+body+.27f*wave(1565*t+1.8f*wave(t*58.75f))+.19f*wave(t*2480));
            break;
        case Crunch:
            v = impulse(0,19,66)+impulse(.027f,23,172)+impulse(.053f,27,337)+
                impulse(.116f,29,219)+impulse(.22f,42,683)+2.f*std::exp(-12*t)*(air+body);
            break;
        case Count: break;
        }
        // Short edge ramps also bound the seam of the repeating samples.
        float edge = float(i<pcm.size()-1-i ? i : pcm.size()-1-i)/42.f;
        pcm[i] = int16_t((edge<1 ? edge : 1)*30000.f*v/(.78f+std::fabs(v)));
    }
    return pcm;
}
}
