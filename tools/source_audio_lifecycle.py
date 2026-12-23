"""Manage native audio startup and ownership of rejected script sounds."""
from tools.source_gameplay_fixes import replace_once


def patch_openal_startup(text):
    text = replace_once(text, '''\tfor(int i = 0; i < MAX_STREAMS; i++)
\t\taStream[i] = new CStream(ALStreamSources[i], ALStreamBuffers[i]);

\tCStream::Initialise();

''', '')
    text = replace_once(text, '\t\tALDevice  = alcOpenDevice(providers[index].id);',
                        '''\t\tALDevice  = alcOpenDevice(providers[index].id);
\t\tif (!ALDevice && providers[index].id)
\t\t\tALDevice = alcOpenDevice(nullptr);''')
    text = replace_once(text, '\t\tASSERT(ALDevice != NULL);',
                        '''\t\tif (!ALDevice)
\t\t{
\t\t\tdebug("OpenAL could not open a playback device. Starting without audio.\\n");
\t\t\tSetNum3DProvidersAvailable(0);
\t\t\treturn FALSE;
\t\t}''')
    text = replace_once(text, '\t\tASSERT(ALContext != NULL);\n\t\t\n\t\talcMakeContextCurrent(ALContext);',
                        '''\t\tif (!ALContext || !alcMakeContextCurrent(ALContext))
\t\t{
\t\t\tdebug("OpenAL could not activate a playback context. Starting without audio.\\n");
\t\t\tif (ALContext)
\t\t\t\talcDestroyContext(ALContext);
\t\t\talcCloseDevice(ALDevice);
\t\t\tALContext = nullptr;
\t\t\tALDevice = nullptr;
\t\t\tSetNum3DProvidersAvailable(0);
\t\t\treturn FALSE;
\t\t}

\t\tfor (int32 i = 0; i < MAX_STREAMS; i++)
\t\t\taStream[i] = new CStream(ALStreamSources[i], ALStreamBuffers[i]);
\t\tCStream::Initialise();''')
    # The settings, cutscenes and menu audio can call these before a stream exists.
    for method, result in (
        ('PreloadStreamedFile', ''), ('PauseStream', ''), ('StartPreloadedStreamedFile', ''),
        ('StartStreamedFile', ' FALSE'), ('StopStreamedFile', ''),
        ('GetStreamedFilePosition', ' 0'), ('SetStreamedVolumeAndPan', ''),
        ('IsStreamPlaying', ' FALSE'),
    ):
        start = text.index('\n{\n', text.index('cSampleManager::'+method+'(')) + 3
        text = text[:start] + f'\tif (nStream >= MAX_STREAMS || !aStream[nStream])\n\t\treturn{result};\n\n' + text[start:]
    return replace_once(text, '\tfor(int32 i = 0; i < MAX_STREAMS; i++)\n\t\tdelete aStream[i];',
                        '''\tfor (int32 i = 0; i < MAX_STREAMS; i++)
\t{
\t\tdelete aStream[i];
\t\taStream[i] = nullptr;
\t}''')


def patch_audio_lifecycle(name, text):
    if name == 'sampman_oal.cpp':
        return patch_openal_startup(text)
    if name == 'AudioScriptObject.cpp':
        text = replace_once(text, '\tcAudioScriptObject *audioScriptObject = new cAudioScriptObject();',
                            '\tcAudioScriptObject *audioScriptObject = new cAudioScriptObject();\n\tif (!audioScriptObject) return;')
    elif name == 'DMAudio.cpp':
        marker = 'cDMAudio::CreateOneShotScriptObject(cAudioScriptObject *scriptObject)\n{'
        text = replace_once(text, marker, marker+'\n\tif (!scriptObject) return;')
        start = text.index(marker)
        end = text.index('\n}\n', start)+3
        text = text[:start]+replace_once(text[start:end],
            '\t\tAudioManager.SetEntityStatus(audioEntity, TRUE);\n\t\tAudioManager.PlayOneShot(audioEntity, scriptObject->AudioId, 0.0f);\n\t}',
            '''\t\tconst int32 queuedBefore = AudioManager.m_sAudioScriptObjectManager.m_nScriptObjectEntityTotal;
\t\tAudioManager.SetEntityStatus(audioEntity, TRUE);
\t\tAudioManager.PlayOneShot(audioEntity, scriptObject->AudioId, 0.0f);
\t\t// Only queued one-shots are owned and reclaimed by ServiceSoundEffects.
\t\tif (AudioManager.m_sAudioScriptObjectManager.m_nScriptObjectEntityTotal != queuedBefore)
\t\t\treturn;
\t\tAudioManager.m_asAudioEntities[audioEntity].m_pEntity = nil;
\t\tAudioManager.DestroyEntity(audioEntity);
\t}
\t// Entity creation or enqueue failed: ownership never reached the service.
\tdelete scriptObject;''')+text[end:]
    elif name == 'Train.cpp':
        text = replace_once(text, '\tcAudioScriptObject *obj = new cAudioScriptObject;',
                            '\tcAudioScriptObject *obj = new cAudioScriptObject;\n\tif (!obj) return;')
    elif name == 'BulletInfo.cpp':
        old = '\t\t\t\t\tpAudio = new cAudioScriptObject();'
        if text.count(old) != 3: raise ValueError('Bullet sound allocation pin differs')
        text = text.replace(old, old+'\n\t\t\t\t\tif (!pAudio) break;')
    elif name == 'Script2.cpp':
        old = '\t\tcAudioScriptObject* obj = new cAudioScriptObject();'
        if text.count(old) != 2: raise ValueError('Script sound allocation pin differs')
        text = text.replace(old, old+'\n\t\tif (!obj) return 0;', 1)
        index = text.index('case COMMAND_ADD_CONTINUOUS_SOUND:')
        text = text[:index]+replace_once(text[index:], old, old+'''
\t\tif (!obj) {
\t\t\tScriptParams[0] = -1;
\t\t\tStoreParameters(&m_nIp, 1);
\t\t\treturn 0;
\t\t}''')
    return text
