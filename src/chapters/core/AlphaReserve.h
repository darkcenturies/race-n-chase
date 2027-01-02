#pragma once
#include <new>

// Keep the address of every existing item stable. All borrowed links are
// returned to their owner's free chain by the native Clear operation.
// Detach both free and occupied links before any list is destroyed.
template<class Link, unsigned BlockSize=256, unsigned MaxBlocks=128>
struct RncAlphaReserve {
    struct Block { Link nodes[BlockSize]; Block* next; };
    Block* blocks;
    unsigned count;

    template<class Queue, class Item>
    Link* insert(Queue& queue, Link* head, const Item& item) {
        Link* link=queue.Insert(item);
        if (link || count>=MaxBlocks) return link;
        Block* block=new (std::nothrow) Block;
        if (!block) return 0;
        block->next=blocks;
        blocks=block;
        ++count;
        for (unsigned i=0;i<BlockSize;++i) {
            head->Insert(&block->nodes[i]);
            queue.Remove(&block->nodes[i]);
        }
        return queue.Insert(item);
    }

    void release() {
        while (blocks) {
            Block* old=blocks;
            blocks=old->next;
            for (unsigned i=0;i<BlockSize;++i) old->nodes[i].Remove();
            delete old;
        }
        count=0;
    }
};
