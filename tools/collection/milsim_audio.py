"""Opt-in positional gunfire, keeping the installed effects and mixer settings."""

from tools.collection.prepare_re3 import replace_once


# One state per native audio entity. Values above 255 are reserved by re3 for
# delayed reflections. Keep reports separate from the stock ped/vehicle IDs.
MIX = """
namespace RncGunAudio {
struct Voice {
    const CEntity *owner;
    uint32 previous;
    uint32 reflection;
    uint8 sequence;
    bool started;
};
static Voice voices[NUM_AUDIOENTITIES];

static bool Mix(tSound &sample, const CEntity *owner, float distance, uint8 &volume, bool tail)
{
    float reach;
    switch (sample.m_nSampleIndex) {
    case SFX_COLT45_LEFT:  reach =  78.f; break;
    case SFX_UZI_LEFT:     reach =  92.f; break;
    case SFX_AK47_LEFT:    reach = 145.f; break;
    case SFX_M16_LEFT:     reach = 150.f; break;
    case SFX_SHOTGUN_LEFT: reach = 115.f; break;
    case SFX_SNIPER_LEFT:  reach = 180.f; break;
    case SFX_UZI_END_LEFT: reach =  78.f; break;
    default: return false;
    }
    if (distance >= reach) return false;
    Voice &voice = voices[sample.m_nEntityIndex];
    const uint32 now = CTimer::GetTimeInMilliseconds();
    const bool same = voice.started && voice.owner == owner;
    const uint32 elapsed = now - voice.previous;
    if (same && !elapsed) return false;
    const bool burst = same && elapsed < 155u;
    const bool reflect = !tail && (!same || now - voice.reflection >= 210u);
    if (!tail) {
        voice.owner = owner;
        voice.previous = now;
        voice.started = true;
        if (reflect) voice.reflection = now;
    }

    // Leave room for short overlapping attacks and for the engine's quieter
    // release sample. Reduce pitch scatter within a burst, retain weapon tone.
    sample.m_nCounter = 128u + (voice.sequence++ & 31u);
    const int base = SampleManager.GetSampleBaseFrequency(sample.m_nSampleIndex);
    sample.m_nFrequency = base + (int(sample.m_nFrequency) - base) / (burst ? 4 : 2);
    sample.m_nPriority = tail ? 6 : (burst ? 3 : 2);
    sample.m_MaxDistance = reach;
    sample.m_fDistance = distance;
    sample.m_bIs2D = FALSE;
    sample.m_bReverb = TRUE;
    sample.m_bStatic = TRUE;
    sample.m_nLoopCount = 1;
    volume = uint8(volume * (tail ? 0.62f : (burst ? 0.80f : 1.0f)));
#ifdef AUDIO_REFLECTIONS
    sample.m_bReflections = reflect;
    sample.m_nReflectionDelay = 0;
#endif
    return true;
}
} // namespace RncGunAudio

"""


def _queue(owner, position, tail):
    # Reflection processing mutates the shared sample (including its position
    # and distance). Restore it before the next event on the same actor.
    return f"""
            const tSound saved = m_sQueueSample;
            m_sQueueSample.m_vecPos = {position};
            const float distance = Sqrt(GetDistanceSquared(m_sQueueSample.m_vecPos));
            if (RncGunAudio::Mix(m_sQueueSample, {owner}, distance, Vol, {tail})) {{
                SET_EMITTING_VOLUME(Vol);
                m_sQueueSample.m_nVolume = ComputeVolume(Vol, m_sQueueSample.m_MaxDistance, distance);
                if (m_sQueueSample.m_nVolume) AddSampleToRequestedQueue();
            }}
            m_sQueueSample = saved;
            SET_SOUND_REFLECTION(FALSE);
            continue;
        }}
"""


def apply(engine):
    path = engine / "src/audio/AudioLogic.cpp"
    text = path.read_text(encoding="latin-1")
    text = replace_once(text, '#include "AudioManager.h"', '#include "AudioManager.h"\n#include "RncMilsim.h"')
    vehicle = "void\ncAudioManager::ProcessVehicleOneShots(cVehicleParams& params)"
    text = replace_once(text, vehicle, MIX + vehicle)
    a = text.index(vehicle)
    b = text.index("cAudioManager::ProcessTrainNoise", a)
    c = text.index("cAudioManager::ProcessPedOneShots(", b)
    d = text.index("cAudioManager::SetupPedComments(", c)
    marker = "\t\tif (params.m_fDistance < maxDist) {"
    mounted = """        if (event == SOUND_WEAPON_SHOT_FIRED && RncMilsimEnabled()) {
            RESET_LOOP_OFFSETS
""" + _queue("params.m_pVehicle", "params.m_pVehicle->GetPosition()", "false")
    # Leave existing suppressed variants, loops and non-firearm effects alone.
    ped = """        if ((sound == SOUND_WEAPON_SHOT_FIRED || sound == SOUND_WEAPON_AK47_BULLET_ECHO ||
             sound == SOUND_WEAPON_M16_BULLET_ECHO || sound == SOUND_WEAPON_UZI_BULLET_ECHO) &&
            RncMilsimEnabled() && weapon->m_eWeaponType != WEAPONTYPE_SILENCEDPISTOL &&
            weapon->m_eWeaponType != WEAPONTYPE_SILENCEDUZI && weapon->m_eWeaponType != WEAPONTYPE_MINIGUN &&
            weapon->m_eWeaponType != WEAPONTYPE_ROCKETLAUNCHER && weapon->m_eWeaponType != WEAPONTYPE_FLAMETHROWER) {
""" + _queue("ped", "ped->GetPosition() + ped->GetForward() * 0.36f + CVector(0,0,0.55f)",
             "sound != SOUND_WEAPON_SHOT_FIRED")
    text = (text[:a] + replace_once(text[a:b], marker, mounted + marker) + text[b:c]
            + replace_once(text[c:d], marker, ped + marker) + text[d:])
    path.write_bytes(text.encode("latin-1"))
