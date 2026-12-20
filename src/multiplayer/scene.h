#pragma once
#include "../game/entity_limits.h"
#include "material.h"
#include "deferred.h"

namespace mp {
// Both player-specific and global objects arrive in the same client ID space.
struct Downloads;
struct Scene {
    struct Object {
        int id=-1,model{},custom{};
        uint32_t generation{};
        float pos[3]{},rot[3]{},distance{};
        enum Target { None,Vehicle,Parent,Player } target{};
        int parent{};
        float offset[3]{},rotation[3]{};
        bool sync=true, noCamera=false;
        int bone{};
        float scale[3]{1,1,1},matrix[12]{};
        bool sampled{};
        float from[3]{},to[3]{},angles[3]{},delta[3]{};
        uint32_t start{};
        float duration{};
        void sample(uint32_t now);
    };
    struct Zone {
        int id=-1;
        float x1{},y1{},x2{},y2{};
        uint32_t colour{},flash{};
        bool flashing{};
    };
    struct Removal {
        int model;
        float x,y,z,r2;
        unsigned next;
    };
    static constexpr int Capacity=entity_limits::Objects;
    Object objects[Capacity]{};
    Deferred<Object,1000-Capacity> waiting;
    void refill(Object& slot);
    struct Material { int owner=-1,index{}; mp_material value{}; };
    Material materials[Capacity]{};
    static constexpr int MaxZones=1024;
    SlotPages<Zone,MaxZones,64> zones;
    Removal removals[1024]{};
    unsigned heads[257]{},count{};
    uint32_t generation{};
    uint16_t slots[2000]{};
    int findSlot(unsigned id) const {
        // Bone accessories use synthetic IDs outside the wire object pool.
        if (!id || id>=2000) {
            for (int i=0;i<Capacity;i++) if (objects[i].id>=0 && unsigned(objects[i].id)==id) return i;
            return -1;
        }
        const int i=int(slots[id])-1;
        return i>=0 && objects[i].id==int(id) ? i : -1;
    }
    bool dirty{};
    void reset();
    void removeAccessories(int player);
    bool rpc(unsigned code,const uint8_t* data,unsigned size,uint32_t now,const Downloads* dl=nullptr);
    void advance(uint32_t now);
    bool removed(int model,float x,float y,float z) const;
};
}
