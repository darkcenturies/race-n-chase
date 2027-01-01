#include "RenderCore.h"
#include "CoreTrace.h"

namespace {
// Treat invalid depths as farthest. A strict comparison preserves submission
// order for coincident surfaces, including +0 and -0.
bool before(float a, float b)
{
    return a < b || (b != b && a == a);
}

void* endOfRun(void* node, void* tail, const RncRenderOps& ops)
{
    float depth = ops.depth(node);
    for (;;) {
        void* next = ops.next(node);
        if (next == tail) return node;
        const float candidate = ops.depth(next);
        if (before(candidate, depth)) return node;
        node = next;
        depth = candidate;
    }
}
}

// Each draw is pushed at the front in O(1). Merge adjacent ascending runs
// before traversal, keeping newer nodes first on ties so reverse traversal
// draws the oldest first. Re-reading a sorted queue costs one linear scan.
// No allocations, payload copies or recursion, including on overflow lists.
extern "C" void RncRenderOrder(void* head, void* tail, const RncRenderOps* ops)
{
    if (ops->next(head) == tail) return;
    RncCoreHit(7);
    for (;;) {
        bool merged = false;
        void* prev = head;
        while (ops->next(prev) != tail) {
            void* left = ops->next(prev);
            void* leftEnd = endOfRun(left, tail, *ops);
            void* right = ops->next(leftEnd);
            if (right == tail) break;
            void* rightEnd = endOfRun(right, tail, *ops);
            void* stop = ops->next(rightEnd);
            while (left != right && right != stop) {
                if (before(ops->depth(right), ops->depth(left))) {
                    void* next = ops->next(right);
                    ops->moveAfter(right, prev);
                    prev = right;
                    right = next;
                } else {
                    prev = left;
                    left = ops->next(left);
                }
            }
            prev = right == stop ? leftEnd : rightEnd;
            merged = true;
        }
        if (!merged) return;
    }
}
