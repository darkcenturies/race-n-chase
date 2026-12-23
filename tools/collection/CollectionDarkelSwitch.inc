namespace {
// The contact model registration and sidecar persistence also run when gameplay is suspended.
struct DarkelInventory { int jars=0,rockets=0;uint32_t selection=0; };
DarkelInventory suspendedDarkelInventory;
struct CollectionDarkelAccess {
    bool previous;
    CollectionDarkelAccess() : previous(CollectionFeatures::DarkelActive()) { CollectionFeatures::DarkelRequested(); CollectionFeatures::DarkelActive()=true; }
    ~CollectionDarkelAccess(){ CollectionFeatures::DarkelActive()=previous; }
};
void UpdateCollectionDarkel()
{
    bool& active=CollectionFeatures::DarkelActive();
    if(active==CollectionFeatures::DarkelRequested())return;
    if(active){
        if(const auto* api=Service()){
            Re3DarkelMissionStatus state{};
            state.size=sizeof(state);
            api->status(api->user,&host,&state);
            if(state.active)return;
            if(Re3DarkelWeapons())suspendedDarkelInventory={Re3DarkelWeaponAmmo(RE3_DW_JAR),Re3DarkelWeaponAmmo(RE3_DW_LAUNCHER),uint32_t(Re3DarkelSelectedWeapon())};
            Re3DarkelPrepareSave();
            Re3DarkelWeaponsReset();
            Re3DarkelRewardsReset();
        }
        active=false;
    }else{
        active=true;
        auto& inv=suspendedDarkelInventory;
        if(Re3DarkelWeapons()){
            Re3DarkelLoadWeaponAmmo(inv.jars,inv.rockets,inv.selection);
            inv={};
        }
    }
}
}
