#include <cassert>
#include "ModGroups.h"
#include "TeamCredits.h"

int main(int argc, char**) {
    const auto menu = ModGroups::Parse(ModText::Read("GTA_COLLECTION_MOD_GROUPS", 65536));
    if (argc > 1) {
        assert(menu.title == "Second profile" && menu.Count(2, 4) == "2/4");
        assert(menu.members.at("example").label == "New label");
        assert(TeamCredits::Rows().size() == 2 && TeamCredits::Rows().back() == "Changed name");
        return 0;
    }
    assert(menu.groups.size() == 11 && menu.members.size() == 54 && menu.custom == 10);
    assert(menu.title == "Mod packs" && menu.Count(3, 10) == "3 of 10 on");
    assert(menu.groups.at(menu.members.at("fusionfix-re3").group).single);
    assert(menu.members.at("e3-hud").label == "Beta HUD");
    assert(!menu.groups.at(menu.members.at("e3-hud").group).single);
    const std::string header = "title\tMenu\nstatus\t{enabled}/{total}\ncustom\tOther\n";
    const std::string example = header + "pack\tOne\nmod\tid\tLabel\n";
    assert(ModGroups::Parse(example).custom == 0);
    for (auto bad : {"mod\tid\tDuplicate", "custom\tOther", "pack\tEmpty", "edit\tid\tX",
                     "mod\tbad/id\tLabel", "mod\ttwo\t~r~Colour", "single\ttwo\tName\nmod\tthree\tThree"})
        assert(ModGroups::Parse(example+bad).custom == -1);
    assert(ModGroups::Parse("").custom == -1);
    assert(ModGroups::Parse(header+"mod\tid\tWrong").custom == -1);
    auto overflow = example;
    for (int i = 0; i < 10; ++i) overflow += "single\tid" + std::to_string(i) + "\tTitle\n";
    assert(ModGroups::Parse(overflow).custom == -1);
}
