// A progression redirect is safe only when both surrounding instructions match.
static void AdvanceProgress(uint32& ip)
{
    struct Rule {
        unsigned entry, next, guard, award, from, to;
        Bytes before, after;
    };
    static const auto rules=[]() {
        std::vector<Rule> out;
        auto signature=[](const std::string& hex,Bytes& bytes) {
            if (hex.size()<16 || hex.size()>128 || hex.size()%2) return false;
            for (size_t i=0;i<hex.size();i+=2) {
                unsigned v;
                auto first=hex.data()+i;
                auto r=std::from_chars(first,first+2,v,16);
                if (r.ec!=std::errc{} || r.ptr!=first+2) return false;
                bytes.push_back(uint8(v));
            }
            return true;
        };
        for (const auto& row:ModData::Rows("missions")) {
            Rule r{};
            if (row.size()!=9 || row[0]!="progress" || !ModData::Parse(row[1],r.entry) ||
                !ModData::Parse(row[2],r.next) || !ModData::Parse(row[3],r.guard) ||
                !ModData::Parse(row[4],r.award) || !ModData::Parse(row[5],r.from) ||
                !signature(row[6],r.before) || !ModData::Parse(row[7],r.to) ||
                !signature(row[8],r.after) || r.guard<8 || r.guard%4 || r.award<8 || r.award%4 ||
                r.entry>=r.next || r.next>=SIZE_MAIN_SCRIPT || r.from>r.entry || r.to>r.next ||
                r.entry-r.from>=r.before.size() || r.next-r.to>=r.after.size()) continue;
            out.push_back(r);
        }
        return out;
    }();
    for (const auto& r:rules) {
        if (ip!=r.entry || !CollectionFeatures::StoryDarkel()) continue;
        const auto limit=CTheScripts::MainScriptSize;
        const int vars=CTheScripts::GetSizeOfVariableSpace();
        const auto* code=CTheScripts::ScriptSpace;
        if (limit>SIZE_MAIN_SCRIPT || vars<8 || unsigned(vars)>r.from ||
            r.guard>=unsigned(vars)-3 || r.award>=unsigned(vars)-4 ||
            r.from+r.before.size()>limit || r.to+r.after.size()>limit ||
            memcmp(code+r.from,r.before.data(),r.before.size()) ||
            memcmp(code+r.to,r.after.data(),r.after.size())) continue;
        auto* award=CTheScripts::GetPointerToScriptVariable(r.award);
        if (!*award && *CTheScripts::GetPointerToScriptVariable(r.guard)==1) {
            *award=1;
            ++CStats::ProgressMade;
            ip=r.next;
            return;
        }
    }
}

