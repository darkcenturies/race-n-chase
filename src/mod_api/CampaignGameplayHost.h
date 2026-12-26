#pragma once
class CRunningScript;
class CPlayerPed;
class CEntity;
#if defined(RW_D3D11) || defined(INTEGRATED_BETA)
struct Re3CampaignService;

class Re3WorldVisibilityScope {
public:
    Re3WorldVisibilityScope();
    ~Re3WorldVisibilityScope();
    Re3WorldVisibilityScope(const Re3WorldVisibilityScope&) = delete;
    Re3WorldVisibilityScope& operator=(const Re3WorldVisibilityScope&) = delete;

private:
    const Re3CampaignService* previous;
    bool wasBound;
};
#endif
bool Re3CampaignOpening(CRunningScript*,int& hour,int& minute);
void Re3CampaignNewPlayer(CPlayerPed*);
void Re3CampaignParamedic(int level);
const char* Re3CampaignApplicationName();
bool Re3CampaignWorldEntityVisible(CEntity*);
#ifdef RW_D3D11
bool Re3CampaignOpeningBankActive();
#endif
