"""Validate pooled pedestrians before dereference and own phone reservations."""


def once(source, old, new):
    if source.count(old) != 1:
        raise ValueError('Pinned phone reporter boundary differs: ' + old[:90])
    return source.replace(old, new, 1)


def patch_phone_reporters(name, source):
    if name == 'templates.h':
        source = '#include <cstdint>\n' + source
        marker = '\tint32 GetSize(void) const { return m_size; }'
        source = once(source, marker, marker + '''
    bool IsValidPointer(const T* entry) const {
        if(!entry || !m_entries || m_size<=0)return false;
        const auto address=reinterpret_cast<std::uintptr_t>(entry);
        const auto first=reinterpret_cast<std::uintptr_t>(m_entries);
        if(address<first)return false;
        const auto offset=address-first;
        if(offset%sizeof(U) || offset/sizeof(U)>=static_cast<std::uintptr_t>(m_size))return false;
        return !GetIsFree(static_cast<int32>(offset/sizeof(U)));
    }
''')
    elif name == 'Ped.cpp':
        source = once(source, '''\tint pedIndex = CPools::GetPedPool()->GetIndex(this) >> 8;
\tif (pedIndex < 0 || pedIndex >= NUMPEDS)
\t\treturn false;''', '''    const auto pool=CPools::GetPedPool();
    if(!pool || !pool->IsValidPointer(this))return false;''')
        source = once(source, 'ped->m_phoneId != -1 && crimeReporters[ped->m_phoneId] == ped',
                      'Gta2kPhoneReporter(ped->m_phoneId) == ped')
        source = once(source, 'crimeReporters[ped->m_phoneId] = nil;',
                      'Gta2kReleasePhoneReporter(ped->m_phoneId,ped);')
        # Invalidated/reordered reservations must not reach the phone array.
        marker = 'CPed::FacePhone(void)\n{'
        source = once(source, marker, marker + '''
#ifdef PEDS_REPORT_CRIMES_ON_PHONE
    if(Gta2kPhoneReporter(m_phoneId)!=this){m_phoneId=-1;bRunningToPhone=false;SetIdle();return false;}
#endif
''')
    elif name == 'Phones.h':
        source = once(source, 'extern CPed *crimeReporters[NUMPHONES];', '''CPed* Gta2kPhoneReporter(int);
bool Gta2kClaimPhoneReporter(int,CPed*);
void Gta2kReleasePhoneReporter(int,CPed*);
void Gta2kResetPhoneReporters();''')
    elif name == 'Phones.cpp':
        start = source.index('CPed* crimeReporters[NUMPHONES] = {};')
        end = source.index('\n#endif', start)
        source = source[:start] + '''// Reservation pointers never establish identity alone: a reused slot must
// also match its native generation handle. Reset on world/save lifecycle.
static CPed* crimeReporters[NUMPHONES] = {};
static int crimeReporterHandles[NUMPHONES] = {};
static bool Gta2kPhoneIndex(int id){return id>=0 && id<NUMPHONES && id<gPhoneInfo.m_nMax;}
void Gta2kResetPhoneReporters(){
    for(int i=0;i<NUMPHONES;++i){crimeReporters[i]=nil;crimeReporterHandles[i]=-1;}
}
CPed* Gta2kPhoneReporter(int id){
    if(!Gta2kPhoneIndex(id))return nil;
    auto* ped=crimeReporters[id];if(!ped)return nil;
    const auto pool=CPools::GetPedPool();
    if(!pool || !pool->IsValidPointer(ped) || pool->GetIndex(ped)!=crimeReporterHandles[id] || !ped->IsPointerValid()){
        crimeReporters[id]=nil;crimeReporterHandles[id]=-1;return nil;
    }
    return ped;
}
bool Gta2kClaimPhoneReporter(int id,CPed* ped){
    const auto pool=CPools::GetPedPool();
    if(!Gta2kPhoneIndex(id) || !pool || !pool->IsValidPointer(ped))return false;
    auto* owner=Gta2kPhoneReporter(id);if(owner && owner!=ped)return false;
    crimeReporters[id]=ped;crimeReporterHandles[id]=pool->GetIndex(ped);return true;
}
void Gta2kReleasePhoneReporter(int id,CPed* ped){
    if(Gta2kPhoneIndex(id) && Gta2kPhoneReporter(id)==ped){crimeReporters[id]=nil;crimeReporterHandles[id]=-1;}
}
bool isPhoneAvailable(int id){
    if(!Gta2kPhoneIndex(id))return false;
    auto* ped=Gta2kPhoneReporter(id);
    if(!ped)return true;
    if(ped->m_objective>OBJECTIVE_WAIT_ON_FOOT ||
        (ped->m_nPedState!=PED_MAKE_CALL && ped->m_nPedState!=PED_FACE_PHONE && ped->m_nPedState!=PED_SEEK_POS)){
        Gta2kReleasePhoneReporter(id,ped);return true;
    }
    return false;
}
''' + source[end:]
        for signature in ('CPhoneInfo::Initialise(void)', 'CPhoneInfo::Load(uint8 *buf, uint32 size)', 'CPhoneInfo::Shutdown(void)'):
            marker = signature+'\n{'
            source = once(source, marker, marker + '\n#ifdef PEDS_REPORT_CRIMES_ON_PHONE\n    Gta2kResetPhoneReporters();\n#endif\n')
        # Script allocation can reorder phone slots; cancel outstanding civilian
        # reservations instead of silently moving a different phone under them.
        for marker in ('\tCPhone oldPhone = m_aPhones[into];', '\tCPhone oldFirstPhone = m_aPhones[m_nScriptPhonesMax];'):
            source = once(source, marker, '#ifdef PEDS_REPORT_CRIMES_ON_PHONE\n    Gta2kResetPhoneReporters();\n#endif\n'+marker)
    elif name == 'CivilianPed.cpp':
        source = once(source, '''!isPhoneAvailable(m_phoneId) && crimeReporters[m_phoneId] != this''',
                      'Gta2kPhoneReporter(m_phoneId) != this')
        source = once(source, 'crimeReporters[m_phoneId] != this', 'Gta2kPhoneReporter(m_phoneId) != this')
        source = once(source, 'crimeReporters[m_phoneId] = nil;', 'Gta2kReleasePhoneReporter(m_phoneId,this);')
        source = once(source, 'crimeReporters[phoneId] = this;', 'if(!Gta2kClaimPhoneReporter(phoneId,this))return false;')
    return source
