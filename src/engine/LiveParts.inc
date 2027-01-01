// Included inside the streaming adapter after the atomic replacement service.
static bool partName(const std::string& value) {
    return !value.empty() && value.size()<32 &&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos;
}
static bool replaceWheelParts(const fs::path& root) {
    std::vector<Part> wheels;
    std::set<std::string> seen;
    const bool sport=CollectionFeatures::FeatureEnabled("SportRims");
    const auto* alternate=ModData::AssetName("sportRim");
    if((sport && !*alternate) || !*ModData::AssetName("wheelTread"))return false;
    for(const auto& row:ModData::Rows("features")) {
        if(row[0]!="wheel-part")continue;
        int count;
        if(row.size()!=4 || !partName(row[1]) || !partName(row[2]) ||
           !ModData::Integer(row[3],count) || count<=0 || !seen.insert(row[1]).second)return false;
        auto* info=CModelInfo::GetModelInfo(row[1].c_str(),nullptr);
        if(!info || !info->IsSimple())return false;
        auto* model=static_cast<CSimpleModelInfo*>(info);
        if(model->m_numAtomics!=count || count>int(ARRAY_SIZE(model->m_atomics)))return false;
        for(int lod=0;lod<count;++lod) {
            if(!model->m_atomics[lod])return false;
            wheels.push_back({row[1]+"_l"+std::to_string(lod),
                sport?alternate:row[2].c_str(),model->m_atomics[lod]});
        }
    }
    return !wheels.empty() && refreshParts(root,"wheels.dff",wheels,true);
}
static fs::path pendingWeapons;
static bool refreshWeapons(const fs::path& root) {
    std::vector<Part> parts;
    std::set<int> selected;
    for(const auto& row:ModData::Rows("features")) {
        if(row[0]!="held-part")continue;
        int id;
        if(row.size()!=4 || !ModData::Integer(row[1],id) || id<0 || id>=MODELINFOSIZE ||
           !partName(row[2]) || !partName(row[3]) || !selected.insert(id).second)return false;
        auto* info=CModelInfo::GetModelInfo(id);
        if(!info || !info->IsSimple())return false;
        auto* model=static_cast<CSimpleModelInfo*>(info);
        if(!model->m_atomics[0])return false;
        parts.push_back({row[2],row[3],model->m_atomics[0]});
    }
    if(parts.empty())return false;
    if(!refreshParts(root,"weapons.dff",parts,false))return false;
    // Held weapons are clones. Rebind the model without reloading any
    // weapon data or changing the slot, ammunition or attack state.
    auto* pool=CPools::GetPedPool();
    for(int i=pool->GetSize()-1;i>=0;--i) {
        auto* ped=pool->GetSlot(i);
        if(!ped || !ped->GetClump())continue;
        int id=ped->m_wepModelID;
        if(!selected.count(id))continue;
        ped->RemoveWeaponModel(id);
        ped->AddWeaponModel(id);
    }
    edits=int(parts.size());
    return true;
}
