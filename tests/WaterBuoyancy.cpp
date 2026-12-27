#include "../src/engine/shared/WaterWaveSpectrum.h"
#include <chrono>
#include <cstdio>

int main()
{
    using namespace gta2k::water;
    float worst=0.f;
    int samples=0;
    constexpr float profiles[][3]={{.48f,1.09f,.34f},{1.f,.95f,.73f},{1.32f,.85f,.84f}};
    // Generate world points using the shader's forward displacement and
    // check the CPU can find the height at displaced XY, including crests.
    for(auto& profile:profiles) for(float storm:{0.f,.5f,1.f}) for(float time:{0.f,7.1f,81.f,8972.f}) {
        const auto waves=BuildSpectrum({time,storm,60.f,profile[0],profile[1],profile[2]});
        for(float depth:{.2f,2.f,5.f,8.f}) for(int i=0;i<2000;++i) {
            const float u=4000.f*UnitNoise(2*i+1)-2000.f, v=4000.f*UnitNoise(2*i+2)-2000.f;
            const float t=std::clamp((depth-.4f)/5.6f,0.f,1.f);
            const float w=.14f+.86f*t*t*(3.f-2.f*t);
            float x=u,y=v,z=0;
            for(unsigned k=0;k<4;++k) {
                const auto& a=waves.axes[k];
                const float p=(u*a[0]+v*a[1])*a[2]+a[3];
                const float slide=w*std::cos(p)*waves.strengths[1][k]/a[2];
                x+=a[0]*slide;
                y+=a[1]*slide;
                z+=w*std::sin(p)*waves.strengths[0][k];
            }
            const float actual=SurfaceRise(waves,x,y,1.f-depth/8.f);
            if(!std::isfinite(actual))return 1;
            worst=std::max(worst,std::abs(actual-z));
            ++samples;
        }
    }
    std::printf("%d samples, max vertical error %.6f m\n",samples,worst);
    auto waves=BuildSpectrum({44.f,1.f,70.f,1.f,.95f,.73f});
    float sum=0;
    const auto start=std::chrono::steady_clock::now();
    for(int i=0;i<1000000;++i)
        sum+=SurfaceRise(waves,float(i%1700),float(i/2000),.1f);
    const auto elapsed=std::chrono::steady_clock::now()-start;
    std::printf("%.3f ns/sample (checksum %f)\n",std::chrono::duration<double>(elapsed).count()*1000,sum);
    return worst<.005f ? 0 : 2;
}
