// Called after the engine has assembled the regular pedestrian dictionary.
void AddCollectionPoseClips(gta2k_animation::Bytes& base, const gta2k_animation::Dictionary& stock,
                            uint32_t& count, bool weaponLayer)
{
    using namespace gta2k_animation;
    auto append = [&](const std::string& name,const Bytes& input,const Clip& clip) {
        const Bytes motion(input.begin()+clip.motion.start,input.begin()+clip.motion.end);
        const auto start=base.size();
        const auto length=name.size()+1;
        base.resize(start+8+((length+3)&~size_t(3)));
        std::memcpy(base.data()+start,"NAME",4);
        Put32(base,start+4,static_cast<uint32_t>(length));
        std::memcpy(base.data()+start+8,name.c_str(),length);
        base.insert(base.end(),motion.begin(),motion.end());
        ++count;
    };
    if (weaponLayer) for (const auto& alias : WeaponBindings::Get().clips) {
        const auto* original=FindClip(stock,alias.original);
        if(original) append(std::string("sw_")+alias.target,base,*original);
    }
    const auto* file=WeaponBindings::Asset("vehicleBank");
    if (!file) return;
    std::ifstream input(file,std::ios::binary|std::ios::ate);
    if (!input) return;
    const auto length=input.tellg();
    if (length<=0 || length>std::streamoff(MaxBytes)) return;
    Bytes layer(static_cast<size_t>(length));
    input.seekg(0);
    if (!input.read(reinterpret_cast<char*>(layer.data()),layer.size())) return;
    const auto donor=Parse(layer,true);
    if (donor.block!=stock.block || donor.clips.size()!=VehicleClips().size()) return;
    for (const auto& clip:donor.clips)
        if (!VehicleClips().count(clip.name) || !FindClip(stock,clip.name.c_str())) return;
    for (const auto& clip:donor.clips) append("sw_"+clip.name,layer,clip);
}
