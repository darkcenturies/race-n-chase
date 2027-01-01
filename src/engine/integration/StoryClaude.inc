// Included only in the collection's copy of the appearance service.
struct StoryClaude {
    std::string key, label, stem, texture;
    bool stock = false;
};

bool StoryActive()
{
    const char* value = std::getenv("GTA_COLLECTION_STORY_SESSION");
    return value && !std::strcmp(value, "1");
}

bool OutfitStem(const std::string& value)
{
    return !value.empty() && value.size()<=48 &&
        value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==std::string::npos;
}

const std::vector<StoryClaude>& StoryChoices()
{
    static const auto choices = [] {
        std::vector<StoryClaude> rows;
        const char* demo = std::getenv("GTA_COLLECTION_DEMO_SESSION");
        if (!StoryActive() && !(demo && !std::strcmp(demo, "1"))) return rows;
        const auto& catalog = ModData::Rows("outfits");
        std::string directory, source, replacement;
        for (const auto& r : catalog) {
            if (r.size()==5 && r[0]=="folders" && OutfitStem(r[4]))
                directory = "collection-live/" + r[4] + "/";
            if (r.size()==6 && r[0]=="player" && OutfitStem(r[3]) && OutfitStem(r[4]) && OutfitStem(r[5])) {
                source = "collection-live/" + r[3] + "/" + r[4];
                replacement = "collection-live/" + r[3] + "/" + r[5] + "/";
            }
        }
        auto paired = [](const std::string& base) {
            return std::filesystem::is_regular_file(root / (base + ".dff")) &&
                   std::filesystem::is_regular_file(root / (base + ".txd"));
        };
        for (const auto& r : catalog) {
            if (r.size()<4 || r[1].size()>31 || r[1].compare(0,2,"$$") || !OutfitStem(r[1].substr(2)) ||
                r[2].empty() || r[2].size()>95) continue;
            if (StoryActive() && !directory.empty() && r[0]=="outfit" && r.size()==6 && OutfitStem(r[3]) && r[4].size()<64)
                rows.push_back({r[1], r[2], directory+r[3], r[4]=="-" ? "" : r[4]});
            if (r[0]=="alternate" && r.size()==4 && r[3].size()<64 && !source.empty() && paired(source))
                for (const auto& body : catalog)
                    if (body.size()==5 && body[0]=="body" && body[4]=="primary" && OutfitStem(body[2]) && paired(replacement+body[2])) {
                        rows.push_back({r[1], r[2], source, r[3]});
                        break;
                    }
        }
        if (!StoryActive() || directory.empty()) return rows;
        std::ifstream input(root / directory / "skins.txt");
        std::string line;
        while (std::getline(input, line)) {
            std::istringstream row(line);
            std::string stem, label, type, texture;
            if (!std::getline(row, stem, '\t') || !std::getline(row, label, '\t') ||
                !std::getline(row, type, '\t') || !OutfitStem(stem) || stem.size()>29 || label.size()>95 ||
                (type!="stock" && type!="pair")) continue;
            std::getline(row, texture);
            if (texture.size()<64) rows.push_back({"$$" + stem, label, directory+stem, texture, type == "stock"});
        }
        return rows;
    }();
    return choices;
}

const StoryClaude* StoryChoice(const char* key)
{
    if (key)
        for (const auto& choice : StoryChoices())
            if (Eq(choice.key.c_str(), key)) return &choice;
    return nullptr;
}

void StoryPlan(const StoryClaude& choice, Re3AppearancePlan& plan)
{
    const auto& base = choice.stem;
    plan.model = choice.stock ? Archive("player.dff", true) :
        File(base + ".dff", choice.key.compare(0, 7, "$$user-") == 0);
    plan.bitmap = choice.texture.empty();
    plan.skin_texture = File(base + (plan.bitmap ? ".bmp" : ".txd"));
    if (plan.bitmap) plan.flags = RE3_APPEARANCE_UNIFORM_TEXTURE;
    else {
        plan.model_textures = plan.skin_texture;
        Copy(plan.texture, choice.texture);
    }
}
