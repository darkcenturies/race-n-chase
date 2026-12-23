"""Researched gameplay/audio equivalents and native lifecycle corrections."""

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError('Gameplay correction source pin differs: '+old[:90])
    return text.replace(old,new,1)

def patch_gameplay_fixes(name,text):
    if name=='CarGen.cpp':
        # Vehicle allocation uses the finite native pool and can return null.
        # Retry on a later generator tick without consuming its use count.
        allocation='\t\tCBoat* pBoat = new CBoat(m_nModelIndex, PARKED_VEHICLE);'
        text=replace_once(text,allocation,allocation+'\n\t\tif (!pBoat) return;')
        old='''\t\t\tCAutomobile* pCar;

\t\t\t// So game crashes if it's bike :D
\t\t\tif (((CVehicleModelInfo*)CModelInfo::GetModelInfo(m_nModelIndex))->m_vehicleType != VEHICLE_TYPE_BIKE)
\t\t\t\tpCar = new CAutomobile(m_nModelIndex, PARKED_VEHICLE);'''
        new='''\t\t\tif (((CVehicleModelInfo*)CModelInfo::GetModelInfo(m_nModelIndex))->m_vehicleType == VEHICLE_TYPE_BIKE)
\t\t\t\treturn;
\t\t\tCAutomobile* pCar = new CAutomobile(m_nModelIndex, PARKED_VEHICLE);
\t\t\tif (!pCar) return;'''
        text=replace_once(text,old,new)
    elif name=='CarCtrl.cpp':
        marker='bool CCarCtrl::GenerateOneEmergencyServicesCar(uint32 mi, CVector vecPos)\n{'
        text=replace_once(text,marker,marker+'''
    auto* vehiclePool = CPools::GetVehiclePool();
    if (!vehiclePool || vehiclePool->GetNoOfUsedSpaces() >= vehiclePool->GetSize())
        return false;
''')
        allocation='\tCAutomobile* pVehicle = new CAutomobile(mi, RANDOM_VEHICLE);'
        text=replace_once(text,allocation,allocation+'\n\tif (!pVehicle) return false;')
        allocation='\tCAutomobile* pVehicle = new CAutomobile(carModel, RANDOM_VEHICLE);'
        text=replace_once(text,allocation,allocation+'\n\tif (!pVehicle) return;')
    elif name=='Game.cpp':
        # World::ClearForRestart also has this guarded cleanup, but it runs
        # after Players::Clear. A loaded cutscene restores the camera through
        # PLAYER, which must still exist. Delete once before player ownership ends.
        marker='void CGame::ShutDownForRestart(void)\n{'
        text=replace_once(text,marker,marker+'\n    if(CCutsceneMgr::HasLoaded())CCutsceneMgr::DeleteCutsceneData();')
    elif name=='Vehicle.cpp':
        text=replace_once(text,
            '\t\tif(GetModelIndex() == MI_AMBULAN)\n\t\t\tFindPlayerPed()->m_fHealth = Min(FindPlayerPed()->m_fHealth + 20.0f, 100.0f);',
            '\t\tif(GetModelIndex() == MI_AMBULAN){\n\t\t\tif(driver->m_fHealth <= 100.0f)\n\t\t\t\tdriver->m_fHealth = Min(driver->m_fHealth + 20.0f, 100.0f);\n\t\t}')
        text=replace_once(text,'\tm_fHealth = Max(m_fHealth, 300.0f);',
            '\tif(GetStatus() != STATUS_WRECKED)\n\t\tm_fHealth = Max(m_fHealth, 300.0f);')
        text=replace_once(text,'\t\tif(car->Damage.GetEngineStatus() >= ENGINE_STATUS_ON_FIRE)',
            '\t\tif(GetStatus() != STATUS_WRECKED && car->Damage.GetEngineStatus() >= ENGINE_STATUS_ON_FIRE)')
    elif name=='AudioManager.cpp':
        marker='cAudioManager::AddReflectionsToRequestedQueue()\n{'
        text=replace_once(text,marker,marker+'\n\tconst CVector originalPosition = m_sQueueSample.m_vecPos;\n\tconst float originalDistance = m_sQueueSample.m_fDistance;')
        text=replace_once(text,'\n}\n\nvoid\ncAudioManager::UpdateReflections()',
            '\n\tm_sQueueSample.m_vecPos = originalPosition;\n\tm_sQueueSample.m_fDistance = originalDistance;\n}\n\nvoid\ncAudioManager::UpdateReflections()')
    elif name=='RoadBlocks.cpp':
        allocation='\t\t\t\t\t\t\tCAutomobile *pVehicle = new CAutomobile(vehicleId, RANDOM_VEHICLE);'
        text=replace_once(text,allocation,allocation+'\n\t\t\t\t\t\t\tif (!pVehicle) continue;')
        flag='ThePaths.m_objectFlags[RoadBlockObjects[nRoadblockNode]] & ObjectEastWest'
        for sign in ('+','-'):
            old='offsetMatrix.SetRotateZ(((CGeneral::GetRandomNumber() & 0xFF) - 128.0f) * 0.003f '+sign+' HALFPI);'
            new=old[:-2]+' - (('+flag+') ? HALFPI : 0.0f));'
            text=replace_once(text,old,new)
    return text
