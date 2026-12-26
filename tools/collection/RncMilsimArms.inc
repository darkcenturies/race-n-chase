// Draw-only two-link IK. Use the player's existing rig and hand attachment
// on both classic frame hierarchies and skinned player replacements.
#include "RncMilsimCamera.h"
#include "RncMilsimAnimations.h"

class RncMilsimArms {
    RwMatrix saved[6], *target[6]{};
    RwFrame *frames[6]{};
    int changed = 0;

    static void turn(RwMatrix &pose, CVector from, CVector to)
    {
        from.Normalise();
        to.Normalise();
        CVector axis = CrossProduct(from, to);
        const float cosine = Clamp(DotProduct(from, to), -1.0f, 1.0f);
        if (cosine < -.9999f) {
            axis = CrossProduct(from, Abs(from.z) > .9f ? CVector(1,0,0) : CVector(0,0,1));
            axis.Normalise();
        }
        auto rotate = [&](CVector v) {
            if (cosine < -.9999f) return 2.0f * DotProduct(axis, v) * axis - v;
            return cosine * v + CrossProduct(axis, v) + axis * (DotProduct(axis, v) / (1.0f + cosine));
        };
        pose.right = rotate(pose.right);
        pose.up = rotate(pose.up);
        pose.at = rotate(pose.at);
        RwMatrixUpdate(&pose);
    }

    // Constrain the wrist to arm reach. Preserve bone lengths and flex the
    // elbow out and down, including when a lean moves the eye sideways.
    static bool reach(RwMatrix *chain, CVector wrist, CVector pole)
    {
        const CVector shoulder = chain[0].pos, elbow = chain[1].pos, hand = chain[2].pos;
        const float upper = Distance(shoulder, elbow), lower = Distance(elbow, hand);
        CVector dir = wrist - shoulder;
        RncMotion::Elbow joint;
        if (!RncMotion::Solve(upper, lower, dir.Magnitude(), joint)) return false;
        dir.Normalise();
        pole -= dir * DotProduct(pole, dir);
        if (pole.MagnitudeSqr() < .0001f) return false;
        pole.Normalise();
        const CVector bend = shoulder + joint.axial * dir + Sqrt(joint.radiusSquared) * pole;
        wrist = shoulder + joint.distance * dir;
        turn(chain[0], elbow - shoulder, bend - shoulder);
        turn(chain[1], hand - elbow, wrist - bend);
        turn(chain[2], hand - elbow, wrist - bend);
        chain[1].pos = bend;
        chain[2].pos = wrist;
        return true;
    }

public:
    explicit RncMilsimArms(CPed *ped, CVector *muzzle = nullptr)
    {
        if (!ped || !ped->m_rwObject || !ped->IsPlayer() || !RncMilsimEnabled() || ped->InVehicle() ||
            ped->m_wepModelID < 0 || !ped->IsPedInControl() ||
            (!muzzle && RwCameraGetCurrentCamera() != Scene.camera)) return;
        const auto &cam = TheCamera.Cams[TheCamera.ActiveCam];
        if (cam.Mode != CCam::MODE_REAL_1ST_PERSON || cam.LookingBehind ||
            ped->m_nMoveState == PEDMOVE_SPRINT || CPad::GetPad(0)->ArePlayerControlsDisabled()) return;
#ifdef EX_PHOTO_MODE
        if (CPhotoMode::IsPhotoModeEnabled()) return;
#endif
        const int gun = Re3AlphaWeaponIconBase(ped->GetWeapon()->m_eWeaponType);
        if (gun < WEAPONTYPE_COLT45 || gun > WEAPONTYPE_SNIPERRIFLE) return;
        const bool two = gun >= WEAPONTYPE_SHOTGUN;
        auto *clump = ped->GetClump();
        auto *hier = IsClumpSkinned(clump) ? GetAnimHierarchyFromSkinClump(clump) : nullptr;
        const int tags[] = {BONE_upperarmr,BONE_lowerarmr,BONE_Rhand,BONE_upperarml,BONE_lowerarml,BONE_Lhand};
        RwMatrix posed[6];
        for (int i = 0; i < (muzzle ? 3 : 6); ++i) {
            if (hier) {
                int j = RpHAnimIDGetIndex(hier, tags[i]);
                if (j < 0 || j >= hier->numNodes) return;
                target[i] = &hier->matrices[j];
                saved[i] = posed[i] = *target[i];
            } else {
                auto *node = RpAnimBlendClumpFindFrame(clump, ConvertBoneTag2BoneName(tags[i]));
                if (!node || !node->frame || !RwFrameGetParent(node->frame)) return;
                frames[i] = node->frame;
                target[i] = RwFrameGetMatrix(node->frame);
                saved[i] = *target[i];
                posed[i] = *RwFrameGetLTM(node->frame);
            }
        }

        // Match hand travel to the actual clip phase. The pump follows
        // shell ejection, the support hand drops and returns on a reload.
        float reload = 0.0f, pump = 0.0f;
        if (ped->GetWeapon()->m_eWeaponState == WEAPONSTATE_RELOADING) {
            auto *clip = RpAnimBlendClumpGetAssociation(clump, two ? ANIM_STD_AK_RELOAD : ANIM_STD_HGUN_RELOAD);
            if (clip && clip->hierarchy->totalLength > 0.0f)
                reload = Sin(PI * Clamp(clip->currentTime / clip->hierarchy->totalLength, 0.0f, 1.0f));
        }
        if (gun == WEAPONTYPE_SHOTGUN) {
            auto *clip = RpAnimBlendClumpGetAssociation(clump, ANIM_STD_WEAPON_PUMP);
            if (clip) pump = Max(0.0f, 1.0f - Abs(clip->currentTime - 1.0f) * 5.0f) * clip->blendAmount;
        }
        const float aim = RncMilsimAimBlend();
        const float lift = RncMilsimLift();
        const CVector front = TheCamera.GetForward(), up = TheCamera.GetUp();
        const CVector right = CrossProduct(front, up);
        const float sight = gun == WEAPONTYPE_M16 ? .198f : (two ? .164f : .141f);
        const CVector wrist = TheCamera.GetPosition() +
            front * ((two ? .34f : .43f) - .60f * lift - .055f * reload) +
            right * (.17f - .15f * aim - .045f * reload) -
            up * (.22f + (sight - .22f) * aim + .07f * reload);
        if (!reach(posed, wrist, .55f * right - up)) return;
        // The native weapon model is authored with its bore along hand +X.
        CVector barrel = front - right * (.09f * (1.0f - aim) + .18f * reload) +
                         up * (.62f * lift + .24f * reload);
        barrel.Normalise();
        CVector side = CrossProduct(up, barrel);
        side.Normalise();
        CVector normal = CrossProduct(barrel, side);
        posed[2].right = barrel;
        posed[2].up = side * Cos(.58f * reload) + normal * Sin(.58f * reload);
        posed[2].at = CrossProduct(barrel, posed[2].up);
        RwMatrixUpdate(&posed[2]);
        if (muzzle) {
            CVector offset = ped->GetWeapon()->GetInfo()->m_vecFireOffset;
            // Vanilla sniper offsets are in the scope's +Y convention.
            if (gun == WEAPONTYPE_SNIPERRIFLE && offset.y > Abs(offset.x))
                offset = CVector(offset.y, -offset.x, offset.z);
            Re3CharacterWeaponPoint(clump, ped->m_wepModelID, offset);
            RwV3dTransformPoints(muzzle, &offset, 1, &posed[2]);
            changed = -1; // Query only. No bones were touched.
            return;
        }
        const float hold = two ? .24f - .085f * pump : .03f;
        CVector support = CVector(posed[2].pos) + barrel * (hold * (1.0f - reload)) +
                          side * (.072f + .10f * reload) - normal * ((two ? -.02f : .052f) + .22f * reload);
        if (!reach(posed + 3, support, -.60f * right - up)) return;
        for (int i = 0; i < 6; ++i) {
            if (hier) *target[i] = posed[i];
            else {
                RwMatrix inv;
                RwMatrixInvert(&inv, RwFrameGetLTM(RwFrameGetParent(frames[i])));
                rw::Matrix::mult(target[i], &posed[i], &inv);
                RwFrameUpdateObjects(frames[i]);
            }
        }
        changed = 6;
    }
    bool hasMuzzle() const { return changed < 0; }
    ~RncMilsimArms()
    {
        for (int i = 0; i < changed; ++i) {
            *target[i] = saved[i];
            if (frames[i]) RwFrameUpdateObjects(frames[i]);
        }
    }
};

// Fire and draw use the same camera-space pose. The firing path cannot
// borrow a cached render matrix because shots also occur between draws.
bool RncMilsimMuzzle(CPed *ped, CVector &point)
{
    return RncMilsimArms(ped, &point).hasMuzzle();
}
