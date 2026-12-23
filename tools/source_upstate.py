"""Native GTA 2000 campaign integration, expanded capacities and save layout."""
import re

def replace(source,old,new):
    if old not in source:raise ValueError('Pinned Upstate integration site changed: '+old[:90])
    return source.replace(old,new)

def patch_upstate(name,s, *, model_traits=True):
    if name=='PlayerPed.cpp':
        # New Alpha players start equipped; native save loading subsequently
        # restores the saved armour, and the usual death/arrest reset remains.
        marker='CPlayerPed::CPlayerPed(void) : CPed(PEDTYPE_PLAYER1)\n{'
        return '#include "Upstate.h"\n'+replace(s,marker,marker+'\n    if(Gta2kGta3dEnabled())m_fArmour=100.f;')
    if name=='PedAI.cpp':
        s=replace(s,'CPed::GetNearestPassengerDoor(CVehicle *veh, CVector &posToOpen)\n{','''CPed::GetNearestPassengerDoor(CVehicle *veh, CVector &posToOpen)
{
    if(Gta2kCampaignShotgun(this,veh)){
        m_vehDoor=CAR_DOOR_RF;
        posToOpen=GetPositionToOpenCarDoor(veh,CAR_DOOR_RF);
        return !veh->pPassengers[0] && !(veh->m_nGettingInFlags & CAR_DOOR_FLAG_RF) &&
            veh->IsRoomForPedToLeaveCar(CAR_DOOR_RF,nil);
    }''')
        return '#include "CampaignSeats.h"\n'+s
    if name=='config.h':
        values={'EXTRADIRSIZE':8192,'TIMEMODELSIZE':10000,'CLUMPMODELSIZE':10000,'TWODFXSIZE':10000,
            'NUMOBJECTINFO':250,'NUMBUILDINGS':60000,'NUMTREADABLES':2214,'NUMDUMMIES':30000,
            'NUM_PATHNODES':30000,'NUM_CARPATHLINKS':16000,'NUM_MAPOBJECTS':5000,'NUM_PATHCONNECTIONS':100000,
            'NUMALPHAENTITYLIST':2000,'NUMAUDIOZONES':50,'NUMZONES':100,'NUMMAPZONES':50,
            'NUMCULLZONES':1024,'NUMATTRIBZONES':1500,'NUMZONEINDICES':110000,
            'NUMGENERALPICKUPS':684,'NUM_CARGENS':500,'NUM_GARAGES':48,'NUMPHONES':500,'NUMVISIBLEENTITIES':20000}
        for key,value in values.items():
            s,n=re.subn(r'(\b'+key+r'\s*=\s*)\d+',lambda m:m[1]+str(value),s)
            if n!=1:raise ValueError('Pinned world capacity changed: '+key)
        s=s.replace('TXDSTORESIZE = 1024','TXDSTORESIZE = 2048')
        return replace(s,'PATHNODESIZE = 4500','PATHNODESIZE = MODELINFOSIZE')
    if name=='PathFind.h':
        s=replace(s,'int16 firstLink;','int32 firstLink;')
        return replace(s,'int16 m_numConnections;','int32 m_numConnections;')
    if name=='PathFind.cpp':s=replace(s,'#define NUMTEMPNODES 4000','#define NUMTEMPNODES 20000')
    if name=='Script.cpp':s=replace(s,'\tDbgFlag = false;','\tif(!Gta2kWorldEnabled())DbgFlag = false;')
    if name=='PCSave.cpp':s=replace(s,'if (!FixSave(i, GetSaveType(savename)))','if (!Gta2kWorldEnabled() && !FixSave(i, GetSaveType(savename)))')
    if name=='CarCtrl.cpp':s=s.replace(' + NumParkedCars +',' + (Gta2kWorldEnabled()?0:NumParkedCars) +')
    if name=='Population.cpp':s=s.replace(' + CCarCtrl::NumParkedCars',' + (Gta2kWorldEnabled()?0:CCarCtrl::NumParkedCars)')
    if name in ('Game.cpp','AnimViewer.cpp','FileLoader.cpp'):
        s=s.replace('AllocatePathFindInfoMem(4500)','AllocatePathFindInfoMem(PATHNODESIZE)')
    if name=='Game.cpp':s=replace(s,'\tstrcpy(aDatFile, datFile);','\tif(Gta2kWorldEnabled())datFile=Gta2kWorldDat();\n\tstrcpy(aDatFile, datFile);')
    if name=='FileLoader.cpp':s=replace(s,'if (strstr(filename, "GTA3.DAT"))','if (strstr(filename, "GTA3.DAT") && !Gta2kWorldEnabled())')
    if name=='FileMgr.cpp':
        s=replace(s,'\tmyfiles[fd].isText = strchr(mode, \'b\') == nil;',"\tconst bool worldReadMode=!strchr(mode,'w') && !strchr(mode,'a') && !strchr(mode,'+');\n\tmyfiles[fd].isText = strchr(mode, 'b') == nil;")
        s=replace(s,'\tmyfiles[fd].file = fcaseopen(filename, realmode);',
            '\tconst auto worldFile=worldReadMode ? Gta2kUpstateFile(filename) : std::string(filename);\n\tmyfiles[fd].file = fcaseopen(worldFile.c_str(), realmode);')
    if name=='win.cpp':s=replace(s,'const char *_psGetUserFilesFolder()\n{','const char *_psGetUserFilesFolder()\n{\n\tif(Gta2kWorldEnabled())return Gta2kUpstateSaveDirectory();')
    if name=='Pools.cpp':
        for pool,stock,large in [('CCPtrNodePool',30000,90000),('CEntryInfoNodePool',5400,30000),
                ('CBuildingPool',5500,60000),('CTreadablePool',1214,2214),('CObjectPool',450,10000),('CDummyPool',2802,30000)]:
            s=re.sub(r'new '+pool+r'\(\w+\)',f'new {pool}(Gta2kUpstateLimit({stock},{large}))',s)
    if name=='ModelIndices.cpp':
        s=replace(s,'InitModelIndices(void)\n{','InitModelIndices(void)\n{\n\tGta2kUpstateResetTraits();')
        s=replace(s,'MatchModelString(const char *modelname, int16 id)\n{','MatchModelString(const char *modelname, int16 id)\n{\n\tGta2kUpstateMatchModel(modelname,id);')
        # Optional IDEs include lowercase "money" and mixed-case garages.
        # Unresolved special IDs otherwise reach native pickup/object creation
        # as -1. Match the model-name lookup's case-insensitive world identity.
        s=replace(s,'!CGeneral::faststrcmp(name, modelname)',
            '!(Gta2kWorldEnabled() ? CGeneral::faststricmp(name, modelname) : CGeneral::faststrcmp(name, modelname))')
    if name=='ModelIndices.h':
        for function,category in [('IsGlass',3),('IsTreeModel',1),('IsBannerModel',2)]:
            s=replace(s,function+'(int16 id)\n{',function+'(int16 id)\n{\n\tif(Gta2kUpstateModelTrait('+str(category)+',id))return true;')
    if name=='Garages.cpp':
        if model_traits:
            s=replace(s,'CGarages::IsModelIndexADoor(uint32 id)\n{','CGarages::IsModelIndexADoor(uint32 id)\n{\n\tif(Gta2kUpstateModelTrait(0,id))return true;')
        # Arrays keep the maximum; runtime/save loops retain 32 stock garages.
        lines=s.splitlines(True)
        s=''.join(line if re.search(r'\[NUM_GARAGES\]',line) else line.replace('NUM_GARAGES','Gta2kUpstateLimit(32,48)') for line in lines)
        s=replace(s,'* size = 5484;','* size = Gta2kUpstateLimit(5484,7724);')
        s=replace(s,'assert(size == 5484);','assert(size == uint32(Gta2kUpstateLimit(5484,7724)));')
        s=s.replace('memset(buf + 5240, 0, *size - 5240);','const int savedBytes=760+140*Gta2kUpstateLimit(32,48);\n\tmemset(buf+savedBytes,0,*size-savedBytes);')
        s=replace(s,'aGarages[garage].m_fDoorHeight -= 0.1f;','aGarages[garage].m_fDoorHeight -= 0.1f;\n\tif(Gta2kWorldEnabled()){aGarages[garage].m_fDoorPos=Min(aGarages[garage].m_fDoorHeight,aGarages[garage].m_fDoorPos);aGarages[garage].UpdateDoorsHeight();}')
    if name=='Pickups.cpp':
        s=''.join(line if re.search(r'\[NUMPICKUPS\]',line) else line.replace('NUMPICKUPS','Gta2kUpstateLimit(336,700)').replace('NUMGENERALPICKUPS','Gta2kUpstateLimit(320,684)') for line in s.splitlines(True))
        s=replace(s,'#define PICKUPS_SAVE_SIZE 0x24C0','#define PICKUPS_SAVE_SIZE (28*Gta2kUpstateLimit(336,700))')
    if name=='CarGen.cpp':
        s=''.join(line if re.search(r'\[NUM_CARGENS\]',line) else line.replace('NUM_CARGENS','Gta2kUpstateLimit(160,500)') for line in s.splitlines(True))
        s=s.replace('sizeof(CarGeneratorArray)','(sizeof(CarGeneratorArray[0])*Gta2kUpstateLimit(160,500))')
        s=s.replace('NumParkedCars >= 10','NumParkedCars >= Gta2kUpstateLimit(10,35)')
    if name=='Phones.cpp':
        s=replace(s,'#define PHONEINFO_SAVE_SIZE 0xA30','#define PHONEINFO_SAVE_SIZE (8+52*Gta2kUpstateLimit(50,500))')
        s=s.replace('i < 50;','i < Gta2kUpstateLimit(50,500);').replace('phoneId < 50;','phoneId < Gta2kUpstateLimit(50,500);')
        s=s.replace('i < NUMPHONES;','i < Gta2kUpstateLimit(50,500);').replace('phoneId < NUMPHONES;','phoneId < Gta2kUpstateLimit(50,500);')
    if name=='Zones.cpp':
        s=s.replace('#define ZONEARRAY_SAVE_SIZE 0xAF0','#define ZONEARRAY_SAVE_SIZE (56*Gta2kUpstateLimit(50,100))')
        s=s.replace('#define MAPZONEARRAY_SAVE_SIZE 0x578','#define MAPZONEARRAY_SAVE_SIZE (56*Gta2kUpstateLimit(25,50))')
        start=s.index('CTheZones::SaveAllZones(')
        before,body=s[:start],s[start:]
        for array,count in [('ZoneArray','Gta2kUpstateLimit(50,100)'),('ZoneInfoArray','Gta2kUpstateLimit(100,200)'),
                ('MapZoneArray','Gta2kUpstateLimit(25,50)'),('AudioZoneArray','Gta2kUpstateLimit(36,50)')]:
            body=body.replace('ARRAY_SIZE('+array+')',count)
            body=body.replace('sizeof('+array+')','(sizeof('+array+'[0])*'+count+')')
        s=before+body
    if name=='ZoneCull.cpp':
        # CULLZONE.DAT is a fixed-capacity cache. Read/write its stock shape
        # when Upstate is off, even though the in-memory arrays are larger.
        for array,stock,large in [('aZones',512,1024),('aAttributeZones',288,1500),('aIndices',55000,110000),
                ('aPointersToBigBuildingsForBuildings',5500,60000),('aPointersToBigBuildingsForTreadables',1214,2214)]:
            s=s.replace('sizeof('+array+')','(sizeof('+array+'[0])*Gta2kUpstateLimit('+str(stock)+','+str(large)+'))')
        s=s.replace('CFileMgr::OpenFileForWriting("data\\\\cullzone.dat")','CFileMgr::OpenFileForWriting(Gta2kWorldCullCache())')
    if name=='ParticleObject.h':return replace(s,'#define MAX_PARTICLEOBJECTS 100','#define MAX_PARTICLEOBJECTS 500')
    if name=='main.cpp':s=replace(s,'uint8 work_buff[55000]','uint8 work_buff[220000]')
    if name=='main.h':return replace(s,'extern uint8 work_buff[55000]','extern uint8 work_buff[220000]')
    if name=='GenericGameStorage.cpp':
        s=replace(s,'const uint32 SIZE_OF_ONE_GAME_IN_BYTES = 201729;','#define SIZE_OF_ONE_GAME_IN_BYTES Gta2kUpstateSaveBytes()')
        for constant,stock,large in [('NUM_GARAGES',32,48),('NUMPICKUPS',336,700),('NUMPHONES',50,500),('NUMZONES',50,100),('NUMMAPZONES',25,50),('NUMAUDIOZONES',36,50)]:
            s=re.sub(r'\b'+constant+r'\b',f'Gta2kUpstateLimit({stock},{large})',s)
        s=s.replace('uint8 work_buff2[55000]','uint8 work_buff2[220000]')
        # Cross-world blocks are rejected before native loaders, not converted.
        s=re.sub(r'gta2k_save::ValidBlock\(([^;\n]*?)\)',r'gta2k_save::ValidBlock(\1,Gta2kWorldEnabled())',s)
    if name=='Text.cpp':s=replace(s,'if(wchar* fallback=ExtendedFallbackText(key))','if(auto* text=Gta2kUpstateText(key))return (wchar*)text;\n\tif(wchar* fallback=ExtendedFallbackText(key))')
    if name=='ExtendedMenu.cpp':
        s=replace(s,'    for (int i=0;i<count;++i) {','''    const bool upstate=Gta2kWorldEnabled();
    if(upstate)path=Gta2kWorldMap();
    for (int i=0;i<count;++i) {
        if(upstate){sprites[i].Delete();sprites[i].m_pTexture=ReadOriginal(path,names[i][0]);}''')
    if name=='modloader.cpp':
        for function in ('MainScm','WaterproDat','CullzoneDat','ObjectDat'):
            marker=f'int32_t ModLoader_{function}(const char* file, const char* mode)\n{{'
            if marker in s:s=replace(s,marker,marker+'\n    if(Gta2kWorldEnabled())return CFileMgr::OpenFile(file,mode);')
        marker='int ModLoader_ObjectDat(const char* file, uint8_t* buf, int maxlen, const char* mode)\n{'
        s=replace(s,marker,marker+'\n    if(Gta2kWorldEnabled())return CFileMgr::LoadFile(file,buf,maxlen,mode);')
    if name=='modloader.cpp':
        s=re.sub(r'if\s*\(!modloader_re3_share.callback_table->(\w+)\)',r'if(Gta2kGta3dEnabled() || !modloader_re3_share.callback_table->\1)',s)
        s=re.sub(r'if\s*\(modloader_re3_share.callback_table->(\w+)\)',r'if(!Gta2kGta3dEnabled() && modloader_re3_share.callback_table->\1)',s)
    if name=='TxdStore.cpp':
        s=replace(s,'const std::string requested=filename;','const std::string world=Gta2kUpstateFile(filename);filename=world.c_str();const std::string requested=filename;')
    if name=='sampman_oal.cpp':
        for key in ('SampleBankDescFilename','SampleBankDataFilename'):
            s=replace(s,'fcaseopen('+key+', "rb")','fcaseopen(Gta2kUpstateFile('+key+').c_str(), "rb")')
        s=s.replace('fcaseopen("audio\\\\sound.cache",', 'fcaseopen(Gta2kGta3dCampaignEnabled()?"gta3d-campaign/audio/sound.cache":Gta2kGta3dEnabled()?"gta3d/audio/sound.cache":"audio\\\\sound.cache",')
    if name=='stream.cpp':
        s=replace(s,'bool CStream::Open(const char* filename, uint32 overrideSampleRate)\n{','bool CStream::Open(const char* filename, uint32 overrideSampleRate)\n{\n\tconst std::string world=Gta2kUpstateFile(filename);filename=world.c_str();')
    touched={'CarCtrl.cpp','Population.cpp','Script.cpp','PCSave.cpp','PathFind.cpp','Game.cpp','FileLoader.cpp','FileMgr.cpp','win.cpp','Pools.cpp','ModelIndices.cpp','ModelIndices.h',
        'Garages.cpp','Pickups.cpp','CarGen.cpp','Phones.cpp','Zones.cpp','ZoneCull.cpp','GenericGameStorage.cpp','Text.cpp','modloader.cpp','ExtendedMenu.cpp','TxdStore.cpp','sampman_oal.cpp','stream.cpp'}
    return '#include "Upstate.h"\n'+s if name in touched else s
