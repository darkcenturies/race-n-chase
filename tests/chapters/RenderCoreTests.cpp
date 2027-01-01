#include "RenderCore.h"
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <random>
#include <vector>

namespace {
struct Link {
    float depth;
    Link* next;
    Link* prev;
};

unsigned moves, reads;
void check(bool valid) { if (!valid) std::abort(); }
void* next(void* node) { return static_cast<Link*>(node)->next; }
float depth(void* node) {
    Link* link = static_cast<Link*>(node);
    check(link->next && link->prev);
    ++reads;
    return link->depth;
}
void insert(Link* link, Link* prev) {
    link->next = prev->next;
    link->prev = prev;
    link->next->prev = link;
    prev->next = link;
}
void move(void* node, void* predecessor) {
    Link* link = static_cast<Link*>(node);
    link->prev->next = link->next;
    link->next->prev = link->prev;
    insert(link, static_cast<Link*>(predecessor));
    ++moves;
}

void compare(const std::vector<float>& depths) {
    const RncRenderOps ops = {next, depth, move};
    Link head{}, tail{};
    head.next = &tail;
    tail.prev = &head;
    std::vector<Link> nodes(depths.size());
    std::vector<Link*> reference;
    auto verify = [&] {
        reads = 0;
        RncRenderOrder(&head, &tail, &ops);
        check(reads <= 64 * reference.size());
        Link* prev = &head;
        for (auto link : reference) {
            check(prev->next == link && link->prev == prev);
            prev = link;
        }
        check(prev->next == &tail && tail.prev == prev);
        moves = reads = 0;
        RncRenderOrder(&head, &tail, &ops);
        check(!moves && reads == reference.size());
    };
    verify();
    for (size_t i = 0; i < depths.size(); ++i) {
        Link* link = &nodes[i];
        link->depth = depths[i];
        insert(link, &head);
        // Old insertion stopped at the first key greater than or equal.
        auto where = std::find_if(reference.begin(), reference.end(),
            [link](Link* other) { return other->depth >= link->depth; });
        reference.insert(where, link);
        if (i == depths.size() / 2) verify(); // More draws after pre-render.
    }
    verify();
}
}

int main() {
    const float inf = std::numeric_limits<float>::infinity();
    compare({});
    compare({0});
    compare({1, -0.0f, 0, inf, -inf, 1, 1, -1, 0, inf});
    std::mt19937 rng(123);
    for (unsigned size = 0; size < 257; ++size) {
        std::vector<float> depths(size);
        for (float& d : depths) d = static_cast<float>(rng() % 17);
        compare(depths);
    }
    std::vector<float> large(4096);
    for (size_t i = 0; i < large.size(); ++i) large[i] = static_cast<float>(i);
    compare(large);
    std::reverse(large.begin(), large.end());
    compare(large);
    std::shuffle(large.begin(), large.end(), rng);
    compare(large);
}
