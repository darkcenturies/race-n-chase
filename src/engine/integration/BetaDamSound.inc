// Scene-local one-shots. The ordinary ped mixer resolves the mounted Colt
// and bullet impact samples and applies the player's effects volume.
#include "AudioScriptObject.h"
#include "DMAudio.h"
#include "Timer.h"

namespace BetaDamSound {
struct Cues {
    CVector contact = CVector(0.f, 0.f, 0.f);
    uint32 firedAt = 0;
    bool pending = false;

    void Fire(CPed* shooter, const CVector& hit)
    {
        // The mixer looks up the shooter's weapon when it services this
        // event. The scene double holds its Colt through the whole shot.
        DMAudio.PlayOneShot(shooter->m_audioEntityId, SOUND_WEAPON_SHOT_FIRED, 0.f);
        contact = hit;
        firedAt = CTimer::GetTimeInMilliseconds();
        pending = true;
    }

    void Update(CPed* victim, unsigned delayMs)
    {
        // Separate the two attacks in the mix. The Colt's loudest transient
        // lasts about 80 ms. Use game time so a pause also holds this cue.
        if (!pending || CTimer::GetTimeInMilliseconds() - firedAt < delayMs) return;
        pending = false;
        // The actor remains in the scene even if the optional head prop
        // could not spawn. Never attach a ped event to a detached object.
        if (victim && DMAudio.GetEntityStatus(victim->m_audioEntityId))
            DMAudio.PlayOneShot(victim->m_audioEntityId, SOUND_WEAPON_HIT_PED, 1.f);
        else
            PlayOneShotScriptObject(SCRIPT_SOUND_BETA_HEAD_HIT, contact);
    }
};
} // namespace BetaDamSound
