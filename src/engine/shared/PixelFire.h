#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace pixel_fire {
enum class Source : unsigned char { Open, Engine, Pool, Jet, Bay, Pedestrian, World, Flash };

// Source tags change the dimensions and momentum of a native flame, never
// the mesh, thermal field, colour ramp or plume solver. World emitters
// survive longer, jets overlap in groups, flashes expire before a plume forms.
struct FlameTuning {
    float height, radius, energy, baseDrop, momentum, plumeHeat;
    unsigned stride;
};
inline FlameTuning Tune(Source source)
{
    switch(source){
        case Source::Jet:        return {1.50f,1.34f,.89f,.45f,20.f,.20f,3};
        case Source::Pool:       return {1.96f,1.25f,1.76f,.04f,5.f,.14f,1};
        case Source::Pedestrian: return {2.35f,1.10f,1.62f,.12f,5.f,.14f,1};
        case Source::World:      return {2.94f,1.48f,2.02f*.32f,.16f,5.f,.14f,1};
        case Source::Flash:      return {2.94f,1.48f,2.02f,.16f,0.f,0.f,0};
        case Source::Bay:        return {}; // The panel outlet supplies geometry directly.
        default:                 return {2.94f,1.48f,2.02f,.16f,5.f,.14f,1};
    }
}
inline bool OpenSmoke(Source source)
{
    return source==Source::Open || source==Source::Pedestrian ||
           source==Source::Pool || source==Source::World;
}

// The cloud pass must keep a native puff if its attached stream was
// culled, lost the bounded draw budget or was reassigned to another car.
struct SmokeClaim {
    int id=-1;
    unsigned index=0;
    template<class Slots> bool replaced(const Slots& slots)const{
        return id>=0 && index<slots.size() && slots[index].id==id && slots[index].emitted;
    }
};

inline float Exposure(float opening,float clearance)
{
    const float t=std::clamp(opening,0.f,1.f);
    const float gap=std::clamp((clearance-.08f)/.65f,0.f,.65f);
    return gap+(1.f-gap)*t*t*(3.f-2.f*t);
}

// Quadrature points on the engine deck, independent of the vent count.
constexpr int Directions=40;
// Deterministic area samples. The panel state, frame counter and camera
// never participate in picking a location on the engine material.
struct Weights { float a,b,c; };
inline Weights TrianglePoint(int i)
{
    const float r=std::sqrt(std::fmod(.42f+i*.754877666f,1.f));
    const float s=std::fmod(.31f+i*.569840296f,1.f);
    return {1.f-r,r*(1.f-s),r*s};
}
// Position and phase belong to the burning surface. Removing a panel
// cannot change either the heat input or the phase of a rising fold.
struct Tongue { float height,width,heat,phase; };
inline Tongue DancingFlame(float time,int index,float x,float y)
{
    const float phase=time+index*2.399963f;
    const float gust=std::sin(time*.61f+x*5.f+y*3.f);
    const float surge=.5f+.5f*std::sin(phase*.83f+.85f*gust);
    const float lick=surge*surge;
    return {.74f+.88f*lick+.23f*gust+.15f*std::sin(1.43f*phase),
            .30f+.123f*surge+.052f*std::sin(phase*1.17f),
            .48f+.43f*surge+.085f*gust,phase};
}
// A row across the flame. Height and lateral distance are normalized so
// the same profile also works on a small jet particle or an engine vent.
// The connecting path is hidden when a closed panel leaves no
// vertical room for the foot of the flame. Reveal it continuously.
inline float UnderPanel(float gap)
{
    const float t=std::clamp((gap-.07f)/.22f,0.f,1.f);
    return t*t*(3.f-2.f*t);
}
inline float TextureHeight(bool guided,float under,float lift,float travel,float h)
{
    // Unguided roots must start transparent, even when the flame is
    // suspended above the road. Only a routed flame has a preceding run.
    return guided?under*lift+(1.f-under)*(.105f*travel+.895f*h):h;
}
// Pixel offsets at 720p. Two speeds give the rising air a changing
// outline, with no abrupt reset when the phase clock wraps at 64s.
struct RefractionSample { float x,y,weight; };
inline RefractionSample Refraction(float x,float y,float u,float v,float seconds)
{
    const float t=seconds*(6.283185307f/64.f);
    const float a=std::sin(.041f*y+.023f*x+97.f*t);
    const float b=std::sin(.068f*y-.038f*x+151.f*t+.8f*a);
    const float mask=std::max(0.f,1.f-u*u-v*v);
    return {3.6f*a+2.25f*b,2.4f*b-1.6f*a,mask*mask*(3.f-2.f*mask)};
}
// Include the first unlit row to preserve the final interpolated band.
constexpr float AttachedEnergy(float h){return std::clamp(1.37f-2.23f*h,0.f,1.f);}
constexpr int AttachedRows(int rows){
    for(int i=1;i<rows;++i)if(AttachedEnergy(float(i)/(rows-1))==0.f)return i+1;
    return rows;
}
struct Fold { float width, sway, energy; };
inline Fold FlameFold(float t,float phase)
{
    const float h=std::clamp(t,0.f,1.f);
    const float billow=std::sin(phase-5.3f*h);
    const float ripple=std::sin(phase*1.63f-10.f*h);
    const float taper=1.f-h*h;
    return {(.78f+.36f*std::sin(h*4.f)+(.08f+.16f*h)*billow+.09f*ripple)*taper+.035f,
            h*(.42f*billow+.18f*ripple),
            std::min(1.f,h*9.f)*taper*(.91f+.09f*ripple)};
}
// Keep the white area small. Both texture and vertex colour contribute
// to the result, and multiple additive tongues often share a root.
// The native flame raster is warm. Reserve full RGB for the inner lobe.
struct Colour { float red,green,blue; };
inline float CoreMask(float height,float distance)
{
    const float x=std::clamp(1.f-std::abs(distance)*2.f,0.f,1.f);
    return x*std::clamp(1.f-std::abs(height-.27f)*3.45f,0.f,1.f);
}
inline Colour FireColour(float height,float core)
{
    const float h=std::clamp(height,0.f,1.f);
    const float white=std::clamp(core*(1.32f-2.f*h),0.f,1.f);
    return {255.f, (199.f-152.f*h)*(1.f-white)+255.f*white,
            (53.f-48.f*h)*(1.f-white)+255.f*white};
}
inline float Ignition(std::uint32_t age)
{
    // One fast expansion followed by a much slower collapse.
    const float t=std::min(1.f,age/380.f);
    return std::min(1.f,age/55.f)*(1.f-t)*(1.f-t)*1.36f;
}
struct BurnClock {
    std::uint32_t start=0,last=0;
    bool lit=false;
    void update(std::uint32_t now,bool same,bool burning){
        if(!same || now-last>500)lit=false;
        if(!burning)return;
        if(!lit)start=now;
        last=now;
        lit=true;
    }
};
// Absolute counts preserve the initial spray and ongoing rate even
// when a render frame spans several birth times.
inline int Cinders(std::uint32_t age)
{
    return int(std::min(age,156u)/6u + age/53u);
}
struct Spark { float x,y,z,life,width; };
inline Spark Scatter(unsigned seed,float burst)
{
    // Private variation only. Never advance the game's random sequence.
    const auto random=[&](){
        seed=1664525u*seed+1013904223u;
        return float(seed>>8)*(1.f/16777216.f);
    };
    seed*=2654435761u;
    const float angle=6.2831853f*random();
    const float u=random();
    const float speed=.38f+1.32f*random()+burst*2.35f;
    return {speed*std::cos(angle),speed*std::sin(angle),2.3f+3.3f*random()+burst*1.3f,
            .31f+.46f*random(),.005f+.006f*u};
}
struct Heat {
    float temperature=0,rise=0;
    void advance(float strength,float dt){
        const float k=strength>temperature?9.f:2.6f;
        temperature+=(strength-temperature)*(1.f-std::exp(-k*dt));
        rise+=temperature*dt*.93f;
    }
};
struct Route {
    static constexpr int Steps=24;
    float ceiling[Steps]{};
    int covered=0;
    float step=0;
};
struct Aerosol {
    float radius,density,heat,tint;
};
inline Aerosol Cool(float age,bool jet,float growth)
{
    const float t=std::clamp(age/(jet?1.82f:2.55f),0.f,1.f);
    const float warm=std::clamp(1.f-(jet?(age-.46f)/1.12f:age/.47f),0.f,1.f);
    const float mix=warm*warm*(3.f-2.f*warm);
    // Keep the underlying vapour cool. The multicolour detail comes
    // from the Alpha Edition pointlight, independently of flame heat.
    return {.16f+growth*std::sqrt(t), (1.f-t)*(1.f-.42f*t)*std::min(1.f,age*9.f),
            mix*mix, std::clamp(1.24f-age*(jet?.86f:1.04f),0.f,1.f)*(jet?.68f:.35f)};
}

// A parcel keeps the properties it had when it left the engine.
// These are visual controls in seconds, metres and relative optical density.
enum class Stage { Steam, HeavySteam, Smoke, Soot, Burning, OpenFlame };

// Gunfire reduces vehicle health without progressing the mechanical
// engine damage byte. Only infer the visible medium, never ignition.
constexpr float FirstSteamHealth=800.f;
inline bool HealthVapour(float health){
    return health>=250.f && health<=FirstSteamHealth;
}
inline Stage DamageMedium(Stage mechanical,float health){
    if(!HealthVapour(health))return mechanical;
    const auto loss=health<=300.f?Stage::Soot:health<=400.f?Stage::Smoke:
                    health<=600.f?Stage::HeavySteam:Stage::Steam;
    return std::max(mechanical,loss);
}
// A well-mixed cabin is a small reservoir, independent of the exterior
// plume lifetime. The coefficients are visual tuning, in inverse seconds.
struct Cabin {
    float mass=0;
    Stage medium=Stage::Steam;
    void advance(float dt,float source,Stage stage,float left,float right,float screen,
                 bool roof,float speed){
        if(dt<=0)return;
        const float cross=std::sqrt(left*right);
        const float openings=left+right+screen+(roof?0.f:3.f);
        const float loss=.36f+(.73f+.085f*std::min(speed,25.f))*(openings+cross);
        const float blend=1.f-std::exp(-loss*dt);
        mass+=(source/loss-mass)*blend;
        // Ventilation changes concentration, not the source material.
        // On shutoff the remaining haze keeps its last smoke colour.
        if(source>0)medium=stage;
    }
};
inline float DoorOpening(float angle,bool missing,bool glass)
{
    if(missing)return 1.f;
    const float gap=std::sin(std::min(std::abs(angle),1.5707963f));
    return glass?gap:.38f+.62f*gap;
}
// Steady, thin-layer approximation of the gas trapped against the panel.
// A one-cell air border makes a missing triangle and the outer rim the
// same boundary condition. Only engine samples can add mass.
struct Underhood {
    static constexpr int side=16, stride=side+2;
    struct Cell {
        float z=0, mobility=0, source=0, pressure=0, inverse=0;
        float g[4]{};
    };
    Cell cells[stride*stride]{};
    static constexpr int step[4]={-1,1,-stride,stride};
    static constexpr int at(int x,int y){return (y+1)*stride+x+1;}
    void cover(int x,int y,float z){
        auto& c=cells[at(x,y)];
        c.z=z;
        // A lifted panel offers less resistance than a narrow gap.
        c.mobility=1.f+10.f*std::clamp(z,0.f,.85f);
    }
    bool feed(int x,int y,float mass){
        if(x<0 || y<0 || x>=side || y>=side)return false;
        auto& c=cells[at(x,y)];
        if(!c.mobility)return false;
        c.source+=mass;
        return true;
    }
    template<class Emit> void solve(float dx,float dy,Emit emit){
        float mass=0;
        for(int y=0;y<side;y++)for(int x=0;x<side;x++){
            const int i=at(x,y);
            auto& c=cells[i];
            if(!c.mobility)continue;
            mass+=c.source;
            float total=0;
            for(int j=0;j<4;j++){
                const float m=cells[i+step[j]].mobility;
                // Harmonic mean of the two half-cell conductances.
                const float k=m?2*c.mobility*m/(c.mobility+m):2*c.mobility;
                total+=c.g[j]=k*(j<2?dy/dx:dx/dy);
            }
            c.inverse=1.f/total;
        }
        if(!mass)return;
        // Fixed cost, with no simulation history tied to the frame rate.
        for(int pass=0;pass<20;pass++)
            for(int y=0;y<side;y++)for(int x=0;x<side;x++){
                const int i=at(x,y);
                auto& c=cells[i];
                if(!c.mobility)continue;
                float sum=c.source;
                for(int j=0;j<4;j++)sum+=c.g[j]*cells[i+step[j]].pressure;
                c.pressure=std::max(0.f,c.pressure+1.62f*(sum*c.inverse-c.pressure));
            }
        // Normalize the boundary integral after the bounded solve.
        float flux=0;
        for(int pass=0;pass<2;pass++){
            for(int y=0;y<side;y++)for(int x=0;x<side;x++){
                const int i=at(x,y);
                const auto& c=cells[i];
                if(!c.pressure)continue;
                for(int j=0;j<4;j++){
                    if(cells[i+step[j]].mobility)continue;
                    const float f=c.pressure*c.g[j];
                    if(!pass)flux+=f;
                    else emit(x,y,j,c.z,mass*f/flux);
                }
            }
            if(!flux)return;
        }
    }
};

// Only the free wake is coarsened. Split each outgoing flux between
// neighbouring azimuths to avoid popping as a fold moves across a bin.
constexpr int WakeBins=8;
template<class Add> void ScatterWake(float x,float y,float weight,Add add){
    const float a=std::atan2(y,x)*(WakeBins/6.2831853f)+WakeBins;
    const int k=int(a);
    const float t=a-k;
    add(k%WakeBins,weight*(1-t));
    add((k+1)%WakeBins,weight*t);
}
// Sample a continuous stream at fixed travel times. The stations stay
// occupied while density, colour and momentum travel down the line.
// Neighbouring samples overlap, including when a source shuts off.
struct StreamStep {
    float fraction,dt;
    StreamStep(float seconds,float spacing)
        :fraction(std::clamp(seconds/spacing,0.f,1.f)),dt(std::min(seconds,spacing)){}
    float carry(float value,float upstream)const{return value+(upstream-value)*fraction;}
};
struct Inside {
    float height,radius;
};
inline Inside Contain(float height,float radius,float ceiling,float floor,float wall)
{
    // Use the entire support of the cloud kernel, not just its centre.
    const float r=std::max(0.f,std::min({radius,wall-.025f,(ceiling-floor)*.49f}));
    return {std::min(height,ceiling-r-.018f),r};
}
// Fuel haze belongs to combustion. Coolant steam and cold exhaust stay neutral.
inline float Fuel(Stage stage){
    return stage==Stage::Burning || stage==Stage::OpenFlame ? 1.f :
           stage==Stage::Soot ? .32f : stage==Stage::Smoke ? .13f : 0.f;
}
struct BlastShape { float radius,height,lift,energy; };
inline BlastShape Blast(float frame,float size,float intensity){
    const float t=std::clamp(frame,0.f,1.f);
    const float spread=1.f-(1.f-t)*(1.f-t);
    const float r=std::clamp(size,.08f,3.8f)*(.77f+.62f*spread);
    return {r,r*(1.72f+.56f*t),r*t*.42f,
            std::clamp(intensity,0.f,1.f)*(1.55f-1.42f*t*t)};
}

struct Plume {
    float life,spread,density,lift,grey;
};
inline Plume Profile(Stage stage)
{
    switch(stage){
        case Stage::Steam:      return {1.38f,.62f,.34f,.73f,.84f};
        case Stage::HeavySteam: return {1.77f,.91f,.52f,.88f,.79f};
        case Stage::Smoke:      return {2.26f,1.21f,.73f,1.04f,.39f};
        case Stage::Soot:       return {2.73f,1.51f,.83f,1.22f,.078f};
        case Stage::OpenFlame:  return {2.06f,1.08f,.32f,1.54f,.105f};
        default:                return {3.04f,1.70f,.75f,1.41f,.066f};
    }
}
inline Aerosol EngineCloud(Stage stage,float age,float growth)
{
    const auto p=Profile(stage);
    const float t=std::clamp(age/p.life,0.f,1.f);
    const float fade=(1.f-t)*(1.f-t)*(1.f+2.f*t);
    const auto fuel=stage==Stage::Burning || stage==Stage::OpenFlame ? Cool(age,false,growth) : Aerosol{};
    // Hot open flames stay luminous at the root. Soot becomes opaque
    // as it leaves the flame, then dissipates higher up.
    const bool open=stage==Stage::OpenFlame;
    const float formation=open?std::clamp((age-.19f)*2.1f,0.f,1.f):std::min(1.f,age*8.f);
    return {.115f+p.spread*growth*std::sqrt(t),p.density*fade*formation,
            fuel.heat,fuel.tint};
}

struct Light {
    float height, radius, red, green, blue;
};

// Sample game time directly. Faster draws, pauses and additional camera passes
// must not advance flicker or consume any gameplay random numbers.
inline Light Illuminate(float strength, std::uint32_t ms, unsigned seed)
{
    const float size = std::clamp(strength, 0.f, 2.f);
    const float t = float(ms % 60000) * (6.2831853f / 60000.f);
    const float phase = float(seed % 251) * 2.399963f;
    const float pulse = .12f * std::sin(137*t + phase) +
                        .08f * std::sin(311*t - phase) +
                        .05f * std::sin(547*t + phase);
    const float power = size * (1.f + pulse);
    return { .24f + size * (.58f + pulse * .32f), 3.f + 6.f * std::sqrt(size),
             1.7f * power, (.62f + .38f * pulse) * power, .12f * power };
}

// All blasts use the same flash. A fuel spill hands off to its persistent
// ground fire sooner, so both lights only overlap briefly.
inline Light Flash(int ageMs, bool spill)
{
    const float t = std::clamp(ageMs / (spill ? 310.f : 680.f), 0.f, 1.f);
    const float power = ageMs < 0 ? 0.f : (1.f-t)*(1.f-t)*(spill ? 1.2f : 4.f);
    return {1.15f, spill ? 8.f : 15.f, power, power*(.58f-.32f*t), power*.2f*(1.f-t)};
}

struct Flame {
    float width, height, lean, heat;
};

inline Flame Shape(std::uint32_t ms, std::uint32_t expiry, int life, unsigned intensity)
{
    // Native additive flames already shrink and rise. Taper and cool the tip
    // as the particle fades. The expiry distinguishes overlapping emissions.
    const float remaining = float(std::int32_t(expiry - ms));
    const float heat = std::clamp(remaining / float((std::max)(life, 1)), 0.f, 1.f);
    const float phase = float(expiry % 997) * .043f - remaining * .015f;
    return { .32f + .50f * heat, .83f + .24f * std::sin(phase * 1.7f),
             (.34f - .20f * heat) * std::sin(phase),
             (intensity / 255.f) * (std::min)(1.f, heat * 5.f) };
}
}
