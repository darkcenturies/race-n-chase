#include "FrameTree.h"
#include <cstdlib>
#include <vector>
#include <random>

namespace {
struct Node {
    Node *parent{}, *child{}, *next{};
    unsigned index{};
    bool changed{};
    Node* getParent() const { return parent; }
};

struct Log {
    std::vector<unsigned> order;
    void append(Node* node, bool dirty) { order.push_back(2*node->index + unsigned(dirty)); }
    void expected(Node* first, bool inherited) {
        for (auto node=first;node;node=node->next) {
            const bool dirty=node->changed || inherited;
            append(node,dirty);
            expected(node->child,dirty);
        }
    }
};

struct Visit {
    Log* log;
    bool changed(Node* node) const { return node->changed; }
    void apply(Node* node, bool dirty) const {
        log->append(node,dirty);
        node->changed=false;
    }
};

void check(bool value) { if (!value) std::abort(); }
}

int main() {
    std::mt19937 rng(541);
    for (unsigned count=1;count<512;++count) {
        std::vector<Node> tree(count);
        Node unrelated;
        tree[0].next=&unrelated;
        tree[0].changed=count%7==0;
        for (unsigned i=1;i<count;++i) {
            auto& parent=tree[rng()%i];
            tree[i]={&parent,nullptr,parent.child,i,rng()%5==0};
            parent.child=&tree[i];
        }
        Log expected, observed;
        expected.expected(tree[0].child,tree[0].changed);
        rnc_tree::children(&tree[0],tree[0].changed,Visit{&observed});
        check(observed.order==expected.order);
        for (unsigned i=1;i<count;++i) check(!tree[i].changed);
    }
    std::vector<Node> deep(100000);
    for (unsigned i=1;i<deep.size();++i) {
        deep[i-1].child=&deep[i];
        deep[i].parent=&deep[i-1];
    }
    deep[1].changed=true;
    Log observed;
    rnc_tree::children(&deep[0],false,Visit{&observed});
    check(observed.order.size()==deep.size()-1);
    for (auto entry : observed.order) check(entry==1);
}
