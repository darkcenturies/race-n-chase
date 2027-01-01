#pragma once
#include "CampaignCore.h"

namespace rnc_campaign {
// Stories argument encoding. Keep this independent of model IDs, script names,
// mission order, world coordinates, global assignments and overlay addresses.
struct StoriesRecovery {
    enum { globals = 26*256, globalType = 204 };
    struct Controller {
        unsigned moves, model;
        bool conflict;
        float created[3], low[3], high[3];

        void extend(const float* v) {
            for (unsigned i=0; i<3; ++i) {
                if (!moves || v[i]<low[i]) low[i] = v[i];
                if (!moves || v[i]>high[i]) high[i] = v[i];
            }
        }
        bool ready() const { return moves >= 2 && model && !conflict; }
        bool contains(float x, float y, float z) const {
            return x>=low[0] && x<=high[0] && y>=low[1] && y<=high[1] && z>=low[2] && z<=high[2];
        }
    };
    Controller objects[globals];
    unsigned limit, player, character, mission, world;
    bool ambiguous;
    // A temporary GET_PLAYER_CHAR output must not become the persistent handle.
    struct Pair { unsigned source, count; } players[globals];

    unsigned slot(const Byte* p) const {
        if (p[0] < globalType) return 0;
        const unsigned n = (p[0]-globalType)*256u+p[1];
        return n>=2 && n<limit ? n : 0;
    }
    static bool vector(const Byte*& p, const Byte* end, float* out) {
        for (int i=0; i<3; ++i) {
            if (p==end) return false;
            const unsigned type = *p++;
            unsigned count = 0;
            if (type==9) count = 4;
            else if (type>=2 && type<=5) count = type-2;
            else if (type!=1) return false;
            if (end-p < count) return false;
            uint32_t bits = 0;
            for (unsigned j=0; j<count; ++j) bits |= uint32_t(*p++) << (8*(4-count+j));
            if ((bits & 0x7f800000u)==0x7f800000u) return false;
            memcpy(out+i, &bits, 4);
        }
        return true;
    }
    void begin(Script main) {
        memset(this, 0, sizeof(*this));
        const unsigned vars = main.next(0, 6, 'm');
        const unsigned table = main.next(vars, 6, 0);
        const unsigned code = main.next(table, 6, 0);
        if (!vars || !table || !code) return;
        limit = vars/4 < globals ? vars/4 : unsigned(globals);
        const Byte* end = main.data+main.size;
        for (unsigned i=code; i+4<=main.size; ++i) {
            const Byte* p = main.data+i;
            const unsigned op = u16(p) & 0x7fff;
            if (op!=0x025b && op!=0x0353) continue;
            const unsigned key = slot(p+2);
            if (!key) continue;
            // IS_PLAYER_PLAYING, GOTO_IF_FALSE, GET_PLAYER_CHAR with the
            // same input. Require repeated guarded use and a unique output.
            if (op==0x025b && end-p>=17 && u16(p+4)==0x004d && p[6]==6 &&
                u32(p+7)>=code && u32(p+7)<main.size &&
                u16(p+11)==0x01fa && slot(p+13)==key) {
                unsigned dest = slot(p+15);
                if (!dest || dest==key) continue;
                Pair& pair = players[dest];
                pair.source = !pair.count || pair.source==key ? key : 0;
                ++pair.count;
            } else if (op==0x0353) {
                // Both positive and negated SLIDE_OBJECT carry target coordinates.
                p += 4;
                float xyz[3];
                if (!vector(p, end, xyz)) continue;
                objects[key].extend(xyz);
                ++objects[key].moves;
            }
        }
        for (unsigned n=2; n<limit; ++n) {
            if (!players[n].source || players[n].count<2) continue;
            if (character) { player = character = 0; break; }
            player = players[n].source;
            character = n;
        }
    }
    void overlay(Script bytes, unsigned models) {
        const Byte* end = bytes.data+bytes.size;
        for (unsigned i=0; i+8<=bytes.size; ++i) {
            const Byte* p = bytes.data+i;
            // Require adjacent declarations and later verify the mission flag
            // against the saved VM. A raw two-byte opcode hit is insufficient.
            if (u16(p)==0x0185 && u16(p+4)==0x0619) {
                unsigned a = slot(p+2), b = slot(p+6);
                if (!a || !b || a==b) continue;
                if (mission && (mission!=a || world!=b)) ambiguous = true;
                mission = a;
                world = b;
            }
            if (u16(p)!=0x02a0 || (p[2]!=7 && p[2]!=8)) continue;
            int id = p[2]==7 ? int(int8_t(p[3])) : int(int16_t(u16(p+3)));
            if (id>=0 || unsigned(-id)>=models) continue;
            p += p[2]==7 ? 4 : 5;
            float xyz[3];
            if (!vector(p, end, xyz) || end-p<6 || u16(p+2)!=0x01cc) continue;
            // CREATE_OBJECT_NO_OFFSET followed by DONT_REMOVE_OBJECT on the
            // same global. Only recover objects moved by resident controllers.
            unsigned key = slot(p);
            if (!key || key!=slot(p+4) || objects[key].moves<2) continue;
            Controller& row = objects[key];
            if (row.model && (row.model!=unsigned(-id) || memcmp(row.created, xyz, sizeof(xyz))))
                row.conflict = true;
            row.model = unsigned(-id);
            memcpy(row.created, xyz, sizeof(xyz));
            row.extend(xyz);
        }
    }
    unsigned worldOffset(unsigned savedMissionOffset) const {
        return !ambiguous && mission && mission*4==savedMissionOffset ? world*4 : 0;
    }
};
}
