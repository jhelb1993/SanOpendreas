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
    // Only Deferred can leave holes. Other users keep a dense prefix.
    bool resident(unsigned slot) const { return pages[slot/Block]!=nullptr; }
    bool ensure(unsigned slot) {
        if (slot>=N) return false;
        unsigned block=slot/Block;
        if (pages[block]) return true;
        void* storage=mem::alloc(sizeof(Page),Tag,alignof(Page));
        if (!storage) return false;
        pages[block]=new(storage) Page{};
        if (block>=used) used=block+1;
        return true;
    }
    bool grow() { return ensure(used*Block); }
    void discard(unsigned block) {
        if (!block || !pages[block]) return;
        pages[block]->~Page();
        mem::free(pages[block]);
        pages[block]=nullptr;
    }
    void release() {
        while (used>1) discard(--used);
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
    static constexpr unsigned Block=32;
    Pages<T,N,Block,mem::TAG_WORLD> entries;
    uint16_t order[N]{};
    unsigned count{},used{};
private:
    uint8_t occupancy[(N+Block-1)/Block]{};
    // One-based links into stable slots. Keep FIFO order independent of ID
    // lookup, including synthetic accessory IDs outside the wire ID range.
    struct Index { uint16_t head[N]{},next[N]{}; };
    Index* index=nullptr;
    void link(unsigned slot,unsigned id) {
        auto& head=index->head[id%N];
        index->next[slot]=head;
        head=uint16_t(slot+1);
    }
    unsigned unlink(T& item) {
        auto* p=&index->head[unsigned(item.id)%N];
        while (*p && &entries[*p-1]!=&item) p=&index->next[*p-1];
        if (!*p) return N;
        unsigned slot=*p-1;
        *p=index->next[slot];
        return slot;
    }
    void freeIndex() {
        if (index) { mem::free(index); index=nullptr; }
    }
public:
    ~Deferred() { freeIndex(); }
    void reset() {
        freeIndex();
        entries.release();
        for (auto& n:occupancy) n=0;
        count=used=0;
    }
    void exchange(T& active,T& pending) {
        if (index) {
            unsigned slot=unlink(pending);
            if (slot<N) link(slot,active.id);
        }
        T old=active;
        active=pending;
        pending=old;
    }
    T* find(unsigned id) {
        if (index) {
            for (unsigned i=index->head[id%N];i;i=index->next[i-1])
                if (unsigned(entries[i-1].id)==id) return &entries[i-1];
            return nullptr;
        }
        for (unsigned i=0;i<count;i++)
            if (unsigned(entries[order[i]].id)==id) return &entries[order[i]];
        return nullptr;
    }
    bool full() const { return count==N; }
    T* append(unsigned id) {
        if (count==N) return nullptr;
        if (count==used) order[count]=count;
        // Reuse resident holes before allocating a previously freed page.
        if (!entries.resident(order[count])) {
            for (unsigned i=count+1;i<used;++i) if (entries.resident(order[i])) {
                const auto slot=order[i];
                order[i]=order[count];
                order[count]=slot;
                break;
            }
            if (!entries.ensure(order[count])) return nullptr;
        }
        if (count==used) ++used;
        ++occupancy[order[count]/Block];
        // The first overflow page justifies an index. Under memory
        // pressure the original linear scan remains valid.
        if (count==32 && !index) {
            if (auto* storage=mem::alloc(sizeof(Index),mem::TAG_WORLD,alignof(Index))) {
                index=new(storage) Index{};
                for (unsigned i=0;i<count;i++) link(order[i],entries[order[i]].id);
            }
        }
        if (index) link(order[count],id);
        T& entry=entries[order[count++]];
        entry={};
        entry.id=id;
        return &entry;
    }
    bool erase(T* entry) {
        if (index && unlink(*entry)==N) return false;
        for (unsigned i=0;i<count;i++) if (&entries[order[i]]==entry) {
            auto free=order[i];
            --count;
            for (;i<count;i++) order[i]=order[i+1];
            order[count]=free;
            // Release empty overflow pages without relocating live entries.
            // Keep the index through small oscillations around the page boundary.
            const unsigned block=free/Block;
            if (!--occupancy[block]) entries.discard(block);
            if (count<=Block/2) freeIndex();
            if (!count && used>Block) reset();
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
