#pragma once
void Re3IndustryUpdate();
void Re3IndustryRenderArcs();
void Re3IndustryReset();
class CParticle;
bool Re3IndustryOwnsParticle(const CParticle*);
bool Re3IndustryParticle(CParticle*,bool& remove);
void Re3IndustryForgetParticle(CParticle*);
void Re3IndustryForgetParticles();
class CPed;
class Re3IndustryShockShade {
    struct Data;
    Data* data=nullptr;
public:
    explicit Re3IndustryShockShade(CPed&);
    ~Re3IndustryShockShade();
    bool UsesNeutralAmbient() const;
    bool HasMaterialOverrides() const { return data != nullptr; }
    Re3IndustryShockShade(const Re3IndustryShockShade&)=delete;
    Re3IndustryShockShade& operator=(const Re3IndustryShockShade&)=delete;
};

class CEntity;
bool Re3IndustryModelDeforms(int model);
class Re3IndustryPipeMotion {
    struct Data;
    Data* data=nullptr;
public:
    explicit Re3IndustryPipeMotion(CEntity&);
    ~Re3IndustryPipeMotion();
    Re3IndustryPipeMotion(const Re3IndustryPipeMotion&)=delete;
    Re3IndustryPipeMotion& operator=(const Re3IndustryPipeMotion&)=delete;
};
