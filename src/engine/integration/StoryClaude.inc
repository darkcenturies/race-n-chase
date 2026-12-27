// Included only in the collection's copy of the appearance service.
struct StoryClaude {
    std::string key, label, stem, texture;
    bool stock = false;
};

bool StoryActive()
{
    const char* value = std::getenv("GTA_COLLECTION_BETA_STORY");
    return value && !std::strcmp(value, "1");
}

const std::vector<StoryClaude>& StoryChoices()
{
    static const auto choices = [] {
        std::vector<StoryClaude> rows = {
            {"$$storybeta", "Claude (Beta 1)", "claude-beta", ""},
            {"$$storye3", "Claude (Beta 2)", "e3-alt", "playa5"},
            {"$$storyfulger", "Claude (Beta 3)", "fulger", "Blucombats"},
            {"$$storyround", "Claude (Beta 4)", "rounded", "playa5"},
            {"$$storymafia", "Claude (Beta 5)", "mafia", "playprison"},
            {"$$storylate", "Claude (Late Beta)", "late-beta", "playafat_128"},
        };
        const char* demo = std::getenv("GTA_COLLECTION_III_BETA");
        if (!StoryActive()) rows.clear();
        if (StoryActive() || (demo && !std::strcmp(demo, "1"))) {
            // The former default is a separate choice even with e3-player off.
            const auto directory = root / "collection-live/e3-player";
            if (std::filesystem::is_regular_file(directory / "player.dff") &&
                std::filesystem::is_regular_file(directory / "player.txd") &&
                std::filesystem::is_regular_file(directory / "real/player.dff") &&
                std::filesystem::is_regular_file(directory / "real/player.txd"))
                rows.push_back({"$$storyalex", "Claude (Alex)", "alex", "playa5"});
        }
        if (!StoryActive()) return rows;
        std::ifstream input(root / "collection-live/story-claude/skins.txt");
        std::string line;
        while (std::getline(input, line)) {
            std::istringstream row(line);
            std::string stem, label, type, texture;
            if (!std::getline(row, stem, '\t') || !std::getline(row, label, '\t') ||
                !std::getline(row, type, '\t')) continue;
            std::getline(row, texture);
            rows.push_back({"$$" + stem, label, stem, texture, type == "stock"});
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
    const std::string base = choice.key == "$$storyalex" ? "collection-live/e3-player/player" :
        std::string("collection-live/story-claude/") + choice.stem;
    plan.model = choice.stock ? Archive("player.dff", true) :
        File(base + ".dff", choice.stem.compare(0, 5, "user-") == 0);
    plan.bitmap = choice.texture.empty();
    plan.skin_texture = File(base + (plan.bitmap ? ".bmp" : ".txd"));
    if (plan.bitmap) plan.flags = RE3_APPEARANCE_UNIFORM_TEXTURE;
    else {
        plan.model_textures = plan.skin_texture;
        Copy(plan.texture, choice.texture);
    }
}
