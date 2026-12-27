#pragma once

#include "common.h"
#include <vector>

class CPed;
class Re3MinigunGripScope {
    struct Bone {
        RwFrame* frame = nullptr;
        RwMatrix* skin = nullptr;
        RwMatrix saved{};
    };
    Bone bones[6]{};
    RpHAnimHierarchy* hierarchy = nullptr;
    std::vector<RwMatrix> savedSkin;
    bool active = false;
public:
    explicit Re3MinigunGripScope(CPed& ped);
    bool Changed() const { return active; }
    ~Re3MinigunGripScope();
    Re3MinigunGripScope(const Re3MinigunGripScope&) = delete;
    Re3MinigunGripScope& operator=(const Re3MinigunGripScope&) = delete;
};
