"""Extended sample indices stay native; authored bank data belongs to campaign."""
def once(source,old,new):
    if source.count(old)!=1:raise ValueError('Extra audio bank integration point differs: '+old[:80])
    return source.replace(old,new)

def patch(files):
    path='src/audio/sampman_oal.cpp';s=files[path].decode('latin1')
    s='#include "SampleBankHost.h"\n'+s
    s=once(s,'\tfread(m_aSamples, sizeof(tSample), TOTAL_AUDIO_SAMPLES, fpSampleDescHandle);','\tfread(m_aSamples,sizeof(tSample),NEW_SAMPLEBANK_START,fpSampleDescHandle);\n\tRe3SampleBankLoad(m_aSamples);')
    s=once(s,'\tif ( nSfx < SAMPLEBANK_MAX )\n\t{','\tif(nSfx>=NEW_SAMPLEBANK_START && nSfx<TOTAL_AUDIO_SAMPLES){addr=Re3SampleBankAddress(nSfx);if(!addr)return FALSE;}\n\telse if ( nSfx < SAMPLEBANK_MAX )\n\t{')
    # Channel buffers have stopped using the copied PCM before its owner frees it.
    s=once(s,'\t\taChannel[i].Term();','\t\taChannel[i].Term();\n\tRe3SampleBankRelease();')
    files[path]=s.encode('latin1')
