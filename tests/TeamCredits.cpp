#include <cassert>
#include "TeamCredits.h"

int main() {
    using namespace TeamCredits;
    assert(Parse("").empty());
    assert(Parse("Heading\n").empty());
    assert(Parse("Heading\n~r~Name").empty());
    assert(Parse("Heading\nName\n \n").empty());
    assert(Parse("Heading\n" + std::string(32,'x')).empty());
    assert(Parse("Heading\r\n" + std::string(31,'x')).size() == 2);
    std::string many = "Heading\n";
    for (int i = 0; i < 65; ++i) many += "Name\n";
    assert(Parse(many).empty());
    const std::vector<std::string> expected = {
        "GTA III BETA", "TECVALKYRIE", "NORBI", "ALEX MOREAU", "REBELDAVID2010", "FULGER"
    };
    assert(Rows() == expected);
}
