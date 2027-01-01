#pragma once

#include <array>
#include "ModData.h"

namespace gta2k {

// Original radio stream IDs and the saved vehicle off byte are format constants.
inline constexpr int CampaignRadioOff = 11;
struct RadioStation {
    std::string component, file, stem;
    std::u16string name;
    int stage = 0;
};
struct RadioPlan {
    std::array<RadioStation,8> stations;
    std::array<int,8> order{};
    int count = 0, vehicleDefault = CampaignRadioOff;
    std::map<int,int> presets;
    std::u16string off;
    std::string folder, cutComponent;
    std::vector<std::string> cuts, probes;
    std::vector<int> art;
    struct Layout {
        int columns, left, width, height, textWidth, scaleX, scaleY;
        std::array<int,3> normal, selected;
    } layout{};

    int Preset(int model) const {
        auto it=presets.find(model);
        return it==presets.end() ? vehicleDefault : it->second;
    }
};

inline const RadioPlan& Dial() {
    static const auto plan=[]() -> RadioPlan {
        RadioPlan p;
        auto token=[](const std::string& value) {
            return !value.empty() && value.size()<=64 &&
                   value.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;
        };
        auto label=[](const std::string& value) {
            if (value.empty() || value.size()>48) return false;
            for (unsigned char c : value) if (c<32 || c>126) return false;
            return true;
        };
        auto slot=[](const std::string& value, int& id) {
            return ModData::Integer(value,id) && id>=0 && id<8;
        };
        for (const auto& row : ModData::Rows("radio")) {
            if (row.empty()) continue;
            if (row[0]=="config") {
                if (!p.folder.empty() || row.size()!=5 || !token(row[1]) || !slot(row[2],p.vehicleDefault) ||
                    !label(row[3]) || !token(row[4])) return {};
                p.folder=row[1];
                p.off.assign(row[3].begin(),row[3].end());
                p.cutComponent=row[4];
            } else if (row[0]=="fallback") {
                if (row.size()!=4 || !p.probes.empty() || !token(row[1]) || !token(row[2])) return {};
                const auto dot=row[3].find('.');
                if (dot==std::string::npos || !dot || dot>64 ||
                    row[3].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=dot ||
                    (row[3].substr(dot)!=".mp3" && row[3].substr(dot)!=".wav")) return {};
                for (const char* dir : {"/audio/", "/fallback/"})
                    p.probes.push_back("modloader/"+row[1]+dir+row[3]);
            } else if (row[0]=="art") {
                if (row.size()!=11 || !p.art.empty()) return {};
                for (size_t i=1;i<row.size();++i) {
                    int logo;
                    if (!ModData::Integer(row[i],logo) || logo<0 || logo>9) return {};
                    p.art.push_back(logo);
                }
            } else if (row[0]=="layout") {
                if (row.size()!=14 || p.layout.columns) return {};
                int v[13];
                for (size_t i=0;i<13;++i)
                    if (!ModData::Integer(row[i+1],v[i]) || v[i]<0 || v[i]>255) return {};
                if (!v[0] || v[0]>9 || !v[2] || v[1]+v[2]>100 || !v[3] ||
                    !v[4] || v[4]>100 || !v[5] || !v[6]) return {};
                p.layout={v[0],v[1],v[2],v[3],v[4],v[5],v[6],{v[7],v[8],v[9]},{v[10],v[11],v[12]}};
            } else if (row[0]=="station") {
                int id, stage;
                if (row.size()!=7 || !token(row[6]) || !slot(row[1],id) || !p.stations[id].file.empty() ||
                    !ModData::Integer(row[2],stage) || stage<0 || stage>2 ||
                    !token(row[3]) || !label(row[5])) return {};
                const auto& file=row[4];
                auto dot=file.find('.');
                if (dot==std::string::npos || !token(file.substr(0,dot)) ||
                    (file.substr(dot)!=".wav" && file.substr(dot)!=".mp3")) return {};
                for (const auto& station : p.stations)
                    if (station.component==row[3] || station.file==file || station.stem==row[6]) return {};
                p.stations[id]={row[3],file,row[6],std::u16string(row[5].begin(),row[5].end()),stage};
                p.order[p.count++]=id;
            } else if (row[0]=="cut") {
                if (row.size()!=2 || !token(row[1]) || p.cuts.size()>=8) return {};
                p.cuts.push_back(row[1]);
            } else if (row[0]=="preset") {
                int id;
                if (row.size()<3 || !slot(row[1],id)) return {};
                for (size_t i=2;i<row.size();++i) {
                    int model;
                    if (!ModData::Integer(row[i],model) || model<0 || model>65535 ||
                        !p.presets.emplace(model,id).second) return {};
                }
            }
        }
        if (p.folder.empty()) return {};
        return p;
    }();
    return plan;
}

struct AvailableRadioStations {
    std::array<int, 9> order{};
    int count = 0;

    AvailableRadioStations(int stage, unsigned installed) {
        const auto& p=Dial();
        for (int i=0;i<p.count;++i) {
            const int station=p.order[i];
            if (p.stations[station].stage<=stage && (installed & (1u<<station))) order[count++]=station;
        }
        order[count++]=CampaignRadioOff;
    }

    int Index(int station) const {
        for (int i = 0; i < count; ++i)
            if (order[i] == station) return i;
        return -1;
    }

    int Cycle(int current, int delta) const {
        int index = Index(current);
        if (index < 0) {
            if (!delta) return order[0];
            index = count - 1;
        }
        return order[(index + delta % count + count) % count];
    }
};

}
