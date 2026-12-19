#pragma once
#include <stdint.h>

namespace mp {
// Keep decoded state outside the live handle space. Only the small index
// array moves when an entity leaves the queue before reaching the front.
template<class T, unsigned N>
struct Deferred {
    static_assert(N<=256);
    T entries[N]{};
    uint8_t order[N]{};
    unsigned count{},used{};
    void reset() { count=used=0; }
    T* find(unsigned id) {
        for (unsigned i=0;i<count;i++)
            if (unsigned(entries[order[i]].id)==id) return &entries[order[i]];
        return nullptr;
    }
    bool full() const { return count==N; }
    T* append() {
        if (count==N) return nullptr;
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
