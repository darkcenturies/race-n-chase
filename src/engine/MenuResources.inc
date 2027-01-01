struct MenuResources {
    std::string provider, row, on, off;
    struct Sprite { int sprite; const char* texture; };
    Sprite art[4]{};
    bool valid = false;
};

const MenuResources& MenuData()
{
    static const auto data = [] {
        MenuResources out;
        const int slots[] = {MENUSPRITE_FINDGAME, MENUSPRITE_MAINMENU, MENUSPRITE_PLAYERSET, MENUSPRITE_SINGLEPLAYER};
        const auto token = [](const std::string& value) {
            return !value.empty() && value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
        };
        for (const auto& r : ModData::Rows("resources")) {
            if (r.size() == 3 && r[0] == "menu-provider" && token(r[1]) && token(r[2]) && out.provider.empty()) {
                out.provider = r[1];
#ifdef INTEGRATED_BETA
                out.row = r[2];
#else
                out.row = out.provider;
#endif
                const auto folder = "collection-live/" + out.provider;
                out.on = folder + "/on";
                out.off = folder + "/off";
            }
            if (r.size() == 5 && r[0] == "menu-art") {
                for (int i = 0; i < 4; ++i) {
                    if (!token(r[i+1]) || r[i+1].size() >= 32) return MenuResources{};
                    out.art[i] = {slots[i], r[i+1].c_str()};
                }
            }
        }
        out.valid = !out.provider.empty() && out.art[0].texture;
        return out;
    }();
    return data;
}

const char* BetaMenuVariant(bool on)
{
    return (on ? MenuData().on : MenuData().off).c_str();
}

