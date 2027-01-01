#include "World.h"
#include <iostream>

int main(int argc, char** argv)
{
    using namespace rnc::stories;
    if (argc != 2) return 2;
    World world;
    std::string error;
    if (!world.open(argv[1], error)) {
        std::cerr << error << '\n';
        return 1;
    }
    std::vector<Instance> items;
    if (world.instances(world.sectors().size(), items, error)) return 3;
    uint64_t count = 0;
    for (size_t i = 0; i < world.sectors().size(); ++i) {
        if (!world.instances(i, items, error)) {
            std::cerr << i << ' ' << error << '\n';
            return 1;
        }
        if (!count && !items.empty()) {
            const auto& it = items.front();
            std::cout << it.id << ' ' << it.resource << ' ' << +it.pass << ' ' << it.hidden;
            for (float v : it.translation) std::cout << ' ' << v;
            std::cout << '\n';
        }
        count += items.size();
    }
    std::cout << world.sectors().size() << ' ' << count << '\n';
}
