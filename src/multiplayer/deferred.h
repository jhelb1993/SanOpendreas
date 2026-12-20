#pragma once
#include <stdint.h>
#include <new>
#include "../mem/mem.h"

namespace mp {
// Stable addresses for streamed data. Keep the first page inline, then pay
// for additional pages only on populated servers. Reset releases overflow.
template<class T, unsigned N, unsigned Block, mem::Tag Tag>
class Pages {
    static_assert(Block>0 && Block<N);
    struct Page { T items[Block]{}; };
    Page first;
    Page* pages[(N+Block-1)/Block]{&first};
    unsigned used=1;
public:
    Pages()=default;
    Pages(const Pages&)=delete;
    Pages& operator=(const Pages&)=delete;
    ~Pages() { release(); }
    int size() const { return int(used*Block<N ? used*Block : N); }
    bool grow() {
        if (used*Block>=N) return false;
        void* storage=mem::alloc(sizeof(Page),Tag,alignof(Page));
        if (!storage) return false;
        pages[used++]=new(storage) Page{};
        return true;
    }
    void release() {
        while (used>1) {
            auto* p=pages[--used];
            p->~Page();
            mem::free(p);
            pages[used]=nullptr;
        }
    }
    T& operator[](unsigned i) { return pages[i/Block]->items[i%Block]; }
    const T& operator[](unsigned i) const { return pages[i/Block]->items[i%Block]; }
};

// Sparse wire IDs share stable slots. Deletions leave holes for reuse;
// pages are added only when no slot is free, never on a lookup or delete.
template<class T,unsigned N,unsigned Block>
struct SlotPages : Pages<T,N,Block,mem::TAG_WORLD> {
    T* slot(int id,bool create) {
        T* empty=nullptr;
        const int n=this->size();
        for (int i=0;i<n;i++) {
            auto& item=(*this)[i];
            if (item.id==id) return &item;
            if (!empty && item.id<0) empty=&item;
        }
        if (!create) return nullptr;
        if (empty) return empty;
        return this->grow() ? &(*this)[n] : nullptr;
    }
    void reset() {
        this->release();
        for (unsigned i=0;i<Block;i++) (*this)[i]={};
    }
};

// Keep decoded state outside the live handle space. Only the small index
// array moves when an entity leaves the queue before reaching the front.
template<class T, unsigned N>
struct Deferred {
    static_assert(N<=65535);
    Pages<T,N,32,mem::TAG_WORLD> entries;
    uint16_t order[N]{};
    unsigned count{},used{};
    void reset() { entries.release(); count=used=0; }
    T* find(unsigned id) {
        for (unsigned i=0;i<count;i++)
            if (unsigned(entries[order[i]].id)==id) return &entries[order[i]];
        return nullptr;
    }
    bool full() const { return count==N; }
    T* append() {
        if (count==N) return nullptr;
        if (count==unsigned(entries.size()) && !entries.grow()) return nullptr;
        if (count==used) { order[count]=count; ++used; }
        T& entry=entries[order[count++]];
        entry={};
        return &entry;
    }
    bool erase(T* entry) {
        for (unsigned i=0;i<count;i++) if (&entries[order[i]]==entry) {
            auto free=order[i];
            --count;
            for (;i<count;i++) order[i]=order[i+1];
            order[count]=free;
            // Leaving a busy area should not retain its high-water memory
            // until disconnect. Only release pages once no queued ID uses them.
            if (!count && used>32) reset();
            return true;
        }
        return false;
    }
    bool take(T& dest) {
        if (!count) return false;
        auto* first=&entries[order[0]];
        dest=*first;
        return erase(first);
    }
};
}
