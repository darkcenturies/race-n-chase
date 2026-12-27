#pragma once
#include "common.h"
#include <vector>
class CPed;
class CEntity;
class CVehicle;
class Re3FirstPersonArmScope {
    RpHAnimHierarchy* hierarchy=nullptr;
    std::vector<RwMatrix> saved;
    RwFrame* frames[3]{};
    RwMatrix local[3]{};
    bool active=false;
public:
    explicit Re3FirstPersonArmScope(CPed*);
    bool Changed() const { return active; }
    ~Re3FirstPersonArmScope();
    Re3FirstPersonArmScope(const Re3FirstPersonArmScope&)=delete;
    Re3FirstPersonArmScope& operator=(const Re3FirstPersonArmScope&)=delete;
};
void Re3FirstPersonDriveByCamera(CVehicle*,bool,CVector&,const CVector&);
bool Re3FirstPersonDriveByMuzzle(CPed*,const CVector&,CVector&);
// Native ownership: restore the exact borrowed matrix after this draw scope.
class Re3FirstPersonHeadScope {
    struct Child {RwMatrix* matrix;RwMatrix saved;};
    std::vector<Child> children;
    RwMatrix* matrix=nullptr;
    RwFrame* frame=nullptr;
    RwMatrix saved{};
public:
    explicit Re3FirstPersonHeadScope(CPed*);
    bool Changed() const { return matrix != nullptr; }
    ~Re3FirstPersonHeadScope();
    Re3FirstPersonHeadScope(const Re3FirstPersonHeadScope&)=delete;
    Re3FirstPersonHeadScope& operator=(const Re3FirstPersonHeadScope&)=delete;
};
class Re3FirstPersonMaterialScope {
    struct Saved {RpMaterial* material;unsigned char alpha;};
    std::vector<Saved> saved;
public:
    explicit Re3FirstPersonMaterialScope(CEntity*, bool mainViewPublication = false);
    bool Changed() const { return !saved.empty(); }
    ~Re3FirstPersonMaterialScope();
    Re3FirstPersonMaterialScope(const Re3FirstPersonMaterialScope&)=delete;
    Re3FirstPersonMaterialScope& operator=(const Re3FirstPersonMaterialScope&)=delete;
};
