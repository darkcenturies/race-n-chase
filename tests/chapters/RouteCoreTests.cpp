#include "RouteCore.h"
#include <cstdlib>
#include <vector>

namespace {
void check(bool ok) { if (!ok) std::abort(); }
constexpr int unseen = 10000;
struct Node;
struct Edge { Node* to; int cost; };
struct Node {
    std::vector<Edge> edges;
    Node* next = nullptr;
    int distance = unseen;
    bool goal = false;
    bool settled = false;
};
struct Graph {
    Node* heads[8]{};
    int visits = 0;
    int limit = unseen;
    int updates = 0;
};
void* first(void* s, int i) { return static_cast<Graph*>(s)->heads[i]; }
void* next(void* node) { return static_cast<Node*>(node)->next; }
int goal(void*, void* p) {
    Node* n = static_cast<Node*>(p);
    check(!n->settled);
    n->settled = true;
    return n->goal;
}
int degree(void* p) { return int(static_cast<Node*>(p)->edges.size()); }
int distance(void* p) { return static_cast<Node*>(p)->distance; }
void* edge(void*, void* p, int i, int* cost) {
    const Edge& e = static_cast<Node*>(p)->edges[i];
    *cost = e.cost;
    return e.to;
}
void unlinkNode(void* s, void* p) {
    Node* n = static_cast<Node*>(p);
    Node** head = &static_cast<Graph*>(s)->heads[n->distance % 8];
    while (*head && *head != n) head = &(*head)->next;
    check(*head == n);
    *head = n->next;
    n->next = nullptr;
}
int enqueue(void* s, void* p, int d, int fresh) {
    auto& g = *static_cast<Graph*>(s);
    Node* n = static_cast<Node*>(p);
    check(bool(fresh) == (n->distance == unseen));
    if (fresh) ++g.visits;
    else ++g.updates;
    n->distance = d;
    n->next = g.heads[d % 8];
    g.heads[d % 8] = n;
    return 1;
}
int stop(void* s, int rough) { return rough > static_cast<Graph*>(s)->limit; }
const RncRouteOps ops = {first, next, goal, degree, distance, edge, unlinkNode, enqueue, stop};

void run(int goals, int limit, bool success) {
    Graph g;
    g.limit = limit;
    Node a, b, c, d, e, f;
    a.edges = {{&b, 7}, {&c, 1}, {nullptr, 1}};
    c.edges = {{&b, 2}, {&d, 2}};
    b.edges = {{&a, 3}, {&e, 6}};
    d.edges = {{&e, 6}};
    e.edges = {{&f, 4}};
    d.goal = e.goal = true;
    enqueue(&g, &a, 0, 1);
    check(bool(RncRouteSearch(&ops, &g, 8, unseen, goals)) == success);
    check(g.updates == 1 && b.distance == 3 && e.distance == 9);
    check(b.settled && d.settled);
    if (goals == 1 || limit < 9) check(!e.settled && f.distance == unseen);
    else check(e.settled && f.distance == 13 && g.visits == 6);
}
}

int main() {
    run(1, unseen, true);  // entire goal bucket processed
    run(2, unseen, true);  // wraparound and equal alternatives
    run(3, unseen, false); // disconnected
    run(2, 5, false);      // search distance cutoff
    float x, y;
    RncRouteVelocity(4, 2, -4, 6, 0.25f, 3, 0.5f, &x, &y);
    check(x == 12 && y == 18);
}
