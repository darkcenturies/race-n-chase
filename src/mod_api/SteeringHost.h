#pragma once
#include "common.h"
#include <vector>
class CPed; class CAutomobile;
class Re3SteeringPose {
    RpHAnimHierarchy* hierarchy=nullptr;
    std::vector<RwMatrix> saved;
    std::vector<int> touched;
    RwFrame* frames[12]{};
    RwMatrix frameSaved[12]{};
    bool active=false;
    int boneCount=0;
public:
    explicit Re3SteeringPose(CPed*);
    bool Changed() const { return active; }
    ~Re3SteeringPose();
};
struct Re3SteeringMesh;
bool Re3ReadSteeringWheel(CAutomobile*, Re3SteeringMesh&);
void Re3SteeringWheel(CAutomobile*);
void Re3SteeringSeat(CPed*,CVector&);
