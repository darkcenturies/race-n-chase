// Included inside the script adapter. The file readers share its bounded byte and VM helpers.
// A message, pager or mission can keep a wchar pointer through a menu visit.
// Keep each distinct language table once for those readers, and select the
// current table at lookup time. Language changes still use the frontend locale.
struct Language {
    Bytes raw;
    std::vector<wchar> chars;
    std::map<std::string, unsigned> offsets;
    bool Load(Bytes& bytes)
    {
        if (bytes.size() < 18 || std::memcmp(bytes.data(), "TKEY", 4)) return false;
        const auto keys = Dword(bytes.data()+4);
        if (keys % 12 || keys > bytes.size()-18 || std::memcmp(bytes.data()+8+keys, "TDAT", 4)) return false;
        const auto size = Dword(bytes.data()+12+keys);
        if (size < 2 || size % 2 || size > bytes.size()-16-keys) return false;
        chars.resize(size/sizeof(wchar));
        std::memcpy(chars.data(), bytes.data()+16+keys, size);
        if (chars.back()) return false;
        for (unsigned i=8; i<keys+8; i+=12) {
            unsigned off = Dword(bytes.data()+i);
            if (off >= size || off%2) return false;
            char key[9] = {};
            std::memcpy(key, bytes.data()+i+4, 8);
            offsets.emplace(key, unsigned(off/sizeof(wchar)));
        }
        raw.swap(bytes);
        return true;
    }
};
static std::vector<std::unique_ptr<Language>> retained;
using Languages = std::vector<Language*>;
static Languages activeText, nextText;
static bool Text(const fs::path& root, Languages& out)
{
    bool required = false;
    for (const auto& row:ModData::Rows("scripts")) {
        if (row[0]!="locale") continue;
        unsigned index;
        if (row.size()!=4 || !ModData::Parse(row[1],index) || index!=out.size() ||
            index>=256 || row[2].empty() || row[2].size()>64 ||
            row[2].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos ||
            (row[3]!="required" && row[3]!="optional")) return false;
        const auto path = root/"TEXT"/(row[2]+".gxt");
        if (row[3]=="required") required=true;
        if (!fs::exists(path)) {
            if (row[3]=="required") return false;
            out.push_back(nullptr);
            continue;
        }
        auto data = Read(path, 0x40000);
        Language* table = nullptr;
        for (auto& old : retained) if (old->raw == data) { table=old.get(); break; }
        if (!table) {
            auto language = std::make_unique<Language>();
            if (!language->Load(data)) return false;
            table = language.get();
            retained.push_back(std::move(language));
        }
        out.push_back(table);
    }
    return required;
}

static Bytes current, pending;
struct Layout {
    unsigned size, vars, objects, mainSize, count;
    bool demo;
    unsigned Code() const { return objects+20+count*4; }
    bool Running() const {
        return CTheScripts::MainScriptSize==mainSize && CTheScripts::NumberOfMissionScripts==count;
    }
};
static const std::vector<Layout>& Layouts()
{
    static const auto list=[]() -> std::vector<Layout> {
        std::vector<Layout> result;
        for (const auto& row:ModData::Rows("scripts")) {
            if (row.empty() || row[0]!="layout") continue;
            Layout d{};
            if (row.size()!=7 || (row[1]!="main" && row[1]!="demo") ||
                !ModData::Parse(row[2],d.size) || !ModData::Parse(row[3],d.vars) ||
                !ModData::Parse(row[4],d.objects) || !ModData::Parse(row[5],d.mainSize) ||
                !ModData::Parse(row[6],d.count) || d.size>1024*1024 || d.mainSize>=d.size ||
                d.mainSize>SIZE_MAIN_SCRIPT || d.vars<8 || d.vars>=d.objects ||
                d.objects>=d.mainSize || d.objects-d.vars<8 || !d.count ||
                d.count>MAX_NUM_MISSION_SCRIPTS || d.Code()>d.mainSize) return {};
            d.demo=row[1]=="demo";
            for (const auto& old:result)
                if (old.size==d.size || (old.mainSize==d.mainSize && old.count==d.count)) return {};
            result.push_back(d);
        }
        return result;
    }();
    return list;
}
static const Layout* Format(const Bytes& data)
{
    for (const auto& d:Layouts()) if (d.size==data.size()) return &d;
    return nullptr;
}
static bool Demo(const Bytes& data) { const auto* d=Format(data); return d && d->demo; }
static bool Valid(const Bytes& data)
{
    const auto* d=Format(data);
    if (!d) return false;
    const auto* p=data.data();
    const unsigned vars=d->vars, objects=d->objects, mainSize=d->mainSize, count=d->count;
    if (Dword(p+3) != vars || Dword(p+vars+3) != objects ||
        Dword(p+objects+3) != objects+20+count*4 ||
        Dword(p+objects+8) != mainSize || Dword(p+objects+12) > SIZE_MISSION_SCRIPT ||
        Dword(p+objects+16) != count) return false;
    unsigned prev = mainSize;
    for (unsigned i=0; i<count; ++i) {
        const unsigned start = Dword(p+objects+20+4*i);
        if (start < prev || start >= data.size() || start-prev > SIZE_MISSION_SCRIPT) return false;
        prev = start;
    }
    return data.size()-prev <= SIZE_MISSION_SCRIPT;
}

static bool Compatible(const Bytes& data)
{
    const auto* d=Format(data);
    if (!d || !d->Running()) return false;
    const unsigned start=d->vars, code=d->Code();
    return
        !std::memcmp(data.data(), CTheScripts::ScriptSpace, 8) &&
        !std::memcmp(data.data()+start, CTheScripts::ScriptSpace+start, code-start);
}
static const Layout* RunningLayout()
{
    for (const auto& layout:Layouts()) if (layout.Running()) return &layout;
    return nullptr;
}
