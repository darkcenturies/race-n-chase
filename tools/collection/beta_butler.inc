// D2_KK contains only Love and player tracks. Add the silent attendant after
// spline setup so the stock idle is never interpreted as a cinematic root track.
    if (CollectionFeatures::BetaStory() && !CGeneral::faststricmp(ms_cutsceneName, "D2_KK") &&
        CollectionFeatures::Component("beta-love-butler", false) && ms_numCutsceneObjs < NUMCUTSCENEOBJECTS) {
        uint32 pos, size;
        auto* slot = CModelInfo::GetModelInfo(MI_SPECIAL02);
        if (slot && !slot->GetNumRefs() && CStreaming::CanRemoveModel(MI_SPECIAL02) &&
            CStreaming::ms_pExtraObjectsDir && CStreaming::ms_pExtraObjectsDir->FindItem("butler", pos, size)) {
            CStreaming::RequestSpecialChar(1, "butler", STREAMFLAGS_SCRIPTOWNED);
            CStreaming::LoadAllRequestedModels(false);
            if (CStreaming::HasSpecialCharLoaded(1)) {
                auto* actor = CreateCutsceneObject(MI_SPECIAL02);
                // Terrace at z=243.564. The idle shoe sole is 1.012 below the actor origin.
                actor->SetPosition(ms_cutsceneOffset + CVector(44.6075f, -18.775f, 0.075f));
                actor->SetHeading(-0.20f);
                CAnimManager::AddAnimation(actor->GetClump(), ASSOCGRP_STD, ANIM_STD_IDLE);
                CWorld::Add(actor);
            }
            // The cutscene object holds its own model reference until normal teardown.
            CStreaming::SetMissionDoesntRequireSpecialChar(1);
        }
    }
