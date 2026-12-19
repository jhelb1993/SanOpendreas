#pragma once
#include "material.h"

namespace mp {
// Both player-specific and global objects arrive in the same client ID space.
struct Scene {
    struct Object {
        int id=-1,model{};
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
    static constexpr int Capacity=256;
    Object objects[Capacity]{};
    struct Material { int owner=-1,index{}; mp_material value{}; };
    Material materials[256]{};
    Zone zones[256]{};
    Removal removals[1024]{};
    unsigned heads[257]{},count{};
    bool dirty{};
    void reset();
    void removeAccessories(int player);
    bool rpc(unsigned code,const uint8_t* data,unsigned size,uint32_t now);
    void advance(uint32_t now);
    bool removed(int model,float x,float y,float z) const;
};
}
