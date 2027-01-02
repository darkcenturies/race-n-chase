#pragma once

// A parent change invalidates every descendant, but never a sibling. Track
// the outermost modified frame while walking existing links in draw order.
// No stack allocation proportional to bone count, no retained frame pointers.
namespace rnc_tree {
template<class Frame, class Visitor>
void children(Frame* root, bool all, Visitor visit) {
    Frame* outer=all ? root : 0;
    for (Frame* node=root->child; node;) {
        if (!outer && visit.changed(node)) outer=node;
        visit.apply(node,outer!=0);
        if (node->child) {
            node=node->child;
            continue;
        }
        while (node!=root) {
            if (node==outer) outer=0;
            if (node->next) break;
            node=node->getParent();
            if (!node) return;
        }
        if (node==root) return;
        node=node->next;
    }
}
}
