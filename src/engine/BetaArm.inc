// Applied after the normal animation and grip updates, only during this draw.
// Both the weapon attachment and the right hand see the same wrist transform.
#include "BetaPress.h"

class BetaArmPose {
    RwMatrix saved[3], *target[3]{};
    RwFrame *frame[3]{};
    bool active = false;
public:
    explicit BetaArmPose(CPed *ped)
    {
        if (!BetaPress::kick.active || ped != FindPlayerPed()) return;
        const float strength = BetaPress::kick.sample(CTimer::GetTimeInMilliseconds());
        if (!strength || ped->InVehicle() || ped->DyingOrDead() ||
            ped->GetWeapon()->m_eWeaponType != WEAPONTYPE_COLT45 || !BetaPress::Recoil()) {
            BetaPress::kick.active = false;
            return;
        }
        auto *clump = ped->GetClump();
        auto *hier = IsClumpSkinned(clump) ? GetAnimHierarchyFromSkinClump(clump) : nullptr;
        const int tags[] = {BONE_upperarmr, BONE_lowerarmr, BONE_Rhand};
        RwMatrix posed[3];
        for (int i = 0; i < 3; ++i) {
            if (hier) {
                int j = RpHAnimIDGetIndex(hier, tags[i]);
                if (j < 0 || j >= hier->numNodes) return;
                target[i] = &hier->matrices[j];
                saved[i] = posed[i] = *target[i];
            } else {
                auto *node = RpAnimBlendClumpFindFrame(clump, ConvertBoneTag2BoneName(tags[i]));
                if (!node || !node->frame || !RwFrameGetParent(node->frame)) return;
                frame[i] = node->frame;
                target[i] = RwFrameGetMatrix(frame[i]);
                saved[i] = *target[i];
                posed[i] = *RwFrameGetLTM(frame[i]);
            }
        }

        // Rotate each joint plus its descendants around the current pivot.
        CVector axis = CrossProduct(ped->GetForward(), CVector(0,0,1));
        if (axis.MagnitudeSqr() < .0001f) return;
        axis.Normalise();
        static auto angle=RncPlugin::resolve<float(*)(int,float)>("WeaponRecoil","Angle");
        if (!angle) return;
        for (int j = 0; j < 3; ++j) {
            const CVector origin = posed[j].pos;
            const float a = angle(j,strength), c = Cos(a), s = Sin(a);
            auto rotate = [&](CVector v) {
                return v*c + CrossProduct(axis,v)*s + axis*(DotProduct(axis,v)*(1-c));
            };
            for (int i = j; i < 3; ++i) {
                auto &m = posed[i];
                m.right = rotate(m.right);
                m.up = rotate(m.up);
                m.at = rotate(m.at);
                m.pos = origin + rotate(CVector(m.pos) - origin);
                RwMatrixUpdate(&m);
            }
        }
        for (int i = 0; i < 3; ++i) {
            if (hier) *target[i] = posed[i];
            else {
                RwMatrix inv;
                RwMatrixInvert(&inv, RwFrameGetLTM(RwFrameGetParent(frame[i])));
                rw::Matrix::mult(target[i], &posed[i], &inv);
                RwFrameUpdateObjects(frame[i]);
            }
        }
        active = true;
    }
    ~BetaArmPose()
    {
        if (!active) return;
        for (int i = 0; i < 3; ++i) {
            *target[i] = saved[i];
            if (frame[i]) RwFrameUpdateObjects(frame[i]);
        }
    }
};
