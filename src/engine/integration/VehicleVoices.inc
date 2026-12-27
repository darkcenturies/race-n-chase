// Inside ProcessVehicle, before the road-noise distance test. A parked
// vehicle must still be able to crank. Loops live only while requested.
if(params.m_fDistance < SQR(45.f)) {
    const auto mix = VehicleDynamics::Audio(veh);
    auto play = [&](int voice, float gain, float pitch, bool loop) {
        if(voice<0 || gain<3.f) return;
        CalculateDistance(params.m_bDistanceCalculated,params.m_fDistance);
        const uint8 volume = uint8(gain);
        auto& q = m_sQueueSample;
        q.m_nVolume = ComputeVolume(volume,45.f,q.m_fDistance);
        if(!q.m_nVolume) return;
        q.m_nCounter = 100+voice;
        q.m_nBankIndex = SFX_BANK_0;
        q.m_bIs2D = FALSE;
        q.m_nPriority = loop ? 3 : 1;
        q.m_nSampleIndex = SFX_DYNAMICS+voice;
        q.m_nFrequency = uint32(VehicleAudio::Rate*pitch);
        q.m_nLoopCount = loop ? 0 : 1;
        SET_EMITTING_VOLUME(volume);
        RESET_LOOP_OFFSETS
        q.m_fSpeedMultiplier = 2.f;
        q.m_MaxDistance = 45.f;
        q.m_bStatic = FALSE;
        q.m_nFramesToPlay = 1;
        SET_SOUND_REFLECTION(FALSE);
        AddSampleToRequestedQueue();
    };
    play(mix.cue,85.f,mix.pitch,false);
    play(VehicleAudio::Motor,66.f*mix.starter,mix.pitch,true);
    play(VehicleAudio::Compression,(65.f+18.f*mix.load)*mix.starter,mix.pitch,true);
    play(VehicleAudio::Flap,71.f*mix.roll,mix.rate,true);
    play(VehicleAudio::Grind,48.f*mix.metal,.87f+.18f*mix.metal,true);
    if(mix.impact>0.f)
        play(VehicleAudio::Crunch,110.f*mix.impact,1.f+RandomDisplacement(1600)/16000.f,false);
}
