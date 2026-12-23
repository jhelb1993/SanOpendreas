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
        uint16_t material[16]{}; // one-based handles, stable across promotion
        uint32_t generation{};
        float pos[3]{},rot[3]{},distance{};
        enum Target { None,Vehicle,Parent,Player } target{};
        int parent{};
        float offset[3]{},rotation[3]{};
        bool sync=true, noCamera=false;
        int bone{};
        float scale[3]{1,1,1},matrix[12]{};
        bool sampled{}, rotating{};
        float from[3]{},to[3]{},startQuat[4]{},targetQuat[4]{};
        uint32_t start{};
        float duration{},speed{};
        void restart(uint32_t now);
        void sample(uint32_t now);
    };
    struct ObjectEditor {
        unsigned mode{}; // RPC 27 (select), 117 (object), 116 (accessory)
        int slot=-1,axis{};
        bool local{},fine{};
        Object original{};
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
    // Ten accessories per streamed player share the renderer, but must
    // not consume the server's budget of 1000 classic or 2000 DL object IDs.
    static constexpr int MaxObjects=2000, MaxAccessories=200*10;
    Deferred<Object,MaxObjects+MaxAccessories-Capacity> waiting;
    unsigned ordinary{},accessories{};
    // The renderer and streaming priority must accept the same chains.
    static constexpr int MaxChain=32;
    Object* activeRoot(Object& child,bool* pinned=nullptr);
    void refill(Object& slot);
    struct Material { int owner,index; mp_material value; uint16_t next; };
    Pages<Material,MaxObjects*16+MaxAccessories*2,32,mem::TAG_WORLD> materials;
    uint16_t freeMaterial{},highWater{};
    unsigned materialCount{},materialFailures{};
    void clearMaterials(Object& o);
    bool reserveMaterials(const Object& old,unsigned needed);
    void store(Object& o,Material& m);
    void exchange(Object& active,Object& pending);
    static constexpr int MaxZones=1024;
    SlotPages<Zone,MaxZones,64> zones;
    Pages<Removal,8192,64,mem::TAG_WORLD> removals;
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
    bool rpc(unsigned code,const uint8_t* data,unsigned size,uint32_t now,const Downloads* dl=nullptr,
             ObjectEditor* editor=nullptr);
    void advance(uint32_t now);
    bool removed(int model,float x,float y,float z) const;
};
}
