// Called only by the game thread. Visit static placement lists in a bounded
// window. Never change the native scan code, load synchronously during motion,
// or promote speculative requests ahead of the visible world.
#include "SceneryPolicy.h"
#include <algorithm>
#include <vector>

namespace SceneryStream {
static CVector last(0.f,0.f,0.f);
static uint32 tick;
static bool ready;

static void prefetch(const CVector& eye, bool jump) {
    if (CStreaming::ms_disableStreaming || (!jump && CRenderer::m_loadingPriority)) return;
    const int budget = SceneryPolicy::budget(jump, CStreaming::ms_numModelsRequested);
    if (!budget || !(eye.x>=WORLD_MIN_X && eye.x<WORLD_MAX_X &&
                      eye.y>=WORLD_MIN_Y && eye.y<WORLD_MAX_Y)) return;
    const uint32 now=CTimer::GetFrameCounter();
    CVector lead(0.f,0.f,0.f);
    if (!jump && ready) {
        const auto elapsed=now-tick;
        if (!elapsed) return;
        auto move=eye-last;
        float d2=move.MagnitudeSqr();
        // Recheck lamps and timed models at rest, including clock changes.
        if (d2<9.f && elapsed<16) return;
        if (d2<14400.f && elapsed<=16) {
            lead=move*(12.f/float(elapsed));
            float length=lead.Magnitude();
            if (length>72.f) lead*=72.f/length;
        }
    }
    ready=true;
    last=eye;
    tick=now;
    const CVector ahead=eye+lead;
    static float scores[MODELINFOSIZE];
    static std::vector<int> models;
    for (int id:models) scores[id]=0;
    models.clear();
    auto visit=[&](CPtrList& list) {
        for (auto* ptr=list.first;ptr;ptr=ptr->next) {
            auto* e=static_cast<CEntity*>(ptr->item);
            if (!e || !e->bIsVisible || e->bIsBIGBuilding || e->bIsSubway ||
                e->bStreamingDontDelete) continue;
            const int id=e->GetModelIndex();
            if (id<0 || id>=MODELINFOSIZE) continue;
            const auto& item=CStreaming::ms_aInfoForModel[id];
            if (item.m_loadState!=STREAMSTATE_NOTLOADED || !item.m_size) continue;
            auto* raw=CModelInfo::GetModelInfo(id);
            if (!raw || !raw->IsSimple()) continue;
            // RequestModel queues the dictionary first. Do not speculatively
            // stream an unbound model or a dictionary with no source on disk.
            const int txd=raw->GetTxdSlot();
            if (txd<0 || txd>=TXDSTORESIZE) continue;
            const auto& texture=CStreaming::ms_aInfoForModel[STREAM_OFFSET_TXD+txd];
            if (!texture.m_size && texture.m_loadState==STREAMSTATE_NOTLOADED) continue;
            auto* model=static_cast<CSimpleModelInfo*>(raw);
            if (!model->m_numAtomics || model->m_isSubway) continue;
            const bool light=model->GetNum2dEffects()!=0;
            const bool timed=model->GetModelType()==MITYPE_TIME;
            if (timed) {
                auto* t=static_cast<CTimeModelInfo*>(model);
                if (!CClock::GetIsTimeInRange(t->GetTimeOn(),t->GetTimeOff()) &&
                    !SceneryPolicy::activeSoon(CClock::GetHours(),CClock::GetMinutes(),t->GetTimeOn())) continue;
            }
            if (!light && !timed && (e->IsDummy() || model->m_lodDistances[0]<50.f)) continue;
            const auto& at=e->GetPosition();
            const float distance=Min((at-eye).MagnitudeSqr(),(at-ahead).MagnitudeSqr());
            const float radius=model->GetColModel() ? e->GetBoundRadius() : 0.f;
            const float reach=SceneryPolicy::reach(model->GetLargestLodDistance(),light || timed,radius);
            if (!(distance<reach*reach)) continue;
            // Keep the closest placement of each shared lamp or building.
            const float score=1.f+distance*(light || timed ? .7f : 1.f);
            if (!scores[id]) models.push_back(id);
            else if (scores[id]<=score) continue;
            scores[id]=score;
        }
    };
    const float radius=520.f+72.f;
    const int x0=Max(0,CWorld::GetSectorIndexX(eye.x-radius));
    const int x1=Min(NUMSECTORS_X-1,CWorld::GetSectorIndexX(eye.x+radius));
    const int y0=Max(0,CWorld::GetSectorIndexY(eye.y-radius));
    const int y1=Min(NUMSECTORS_Y-1,CWorld::GetSectorIndexY(eye.y+radius));
    for (int y=y0;y<=y1;++y) for (int x=x0;x<=x1;++x) {
        auto* sector=CWorld::GetSector(x,y);
        visit(sector->m_lists[ENTITYLIST_BUILDINGS]);
        visit(sector->m_lists[ENTITYLIST_DUMMIES]);
    }
    const int count=Min(budget,int(models.size()));
    std::partial_sort(models.begin(),models.begin()+count,models.end(),[](int a,int b) {
        return scores[a]!=scores[b] ? scores[a]<scores[b] : a<b;
    });
    for (int n=0;n<count;++n) {
        if (!jump && CStreaming::ms_numModelsRequested>=9) break;
        CStreaming::RequestModel(models[n],jump ? STREAMFLAGS_NOFADE : 0);
    }
}
} // namespace SceneryStream
