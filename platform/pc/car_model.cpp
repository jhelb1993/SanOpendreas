#include "game/vehicle_types.h"
#include "vehicle_light.h"
#include "game/world.h"
#include "platform/pc/script_stream.h"
#include "platform/pc/entity_view.h"
#include "platform/pc/preview_assets.h"
#include "platform/pc/audio.h"
#include "multiplayer/hit.h"
#include "platform/pc/vehicle_pose.h"
#include "platform/pc/police.h"
#include "platform/pc/scm.h"
#include "platform/pc/car.h"
#include "platform/pc/bike_steering.h"
#include "platform/pc/ground_light.h"
#include "game/vehicle_environment.h"
#include "game/weather.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/tyre_effects.h"
#include "platform/pc/pedestrians.h"
#include "game/player.h"
#include "game/tuning.h"
#include "game/scm_vm.h"
#include "game/timecycle.h"
#include "game/zones.h"
#include "game/collision.h"
#include "mem/mem.h"
extern "C" {
#include "tools/portable/txd.h"
}
#include <GL/gl.h>
#include "mesh_draw.h"
#ifdef __3DS__
#include "platform/3ds/visibility.h"
#include "platform/3ds/indexed.h"
#endif
#include <math.h>
#include <time.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

void pc_entity_view(float x,float y,float z,float yaw,float pitch,float halfHeight,
                    float aspect,float farDistance,int lowEnd,float roll) {
    pc_visibility::camera.begin(x,y,z,yaw,pitch,halfHeight,aspect,farDistance,lowEnd!=0,roll);
}

int pc_map_visible(float east,float north,float up,float radius) {
    return pc_visibility::camera.distanceSquared(east,north,up,radius)>=0;
}

namespace pc_car {
namespace {
struct Part {
    unsigned bit;
    int hinge;
    bool intact,damaged,lod;
    bool bikeWheel{},bikeSteer{};
    uint8_t extra{};
};
struct Fragment {
    Car source;
    unsigned bit,ticks;
};
Fragment pieces[12]{};
unsigned nextPiece;

uint8_t palette[256][3];
int colorCount;

// A component is shared by all cars. Only fitted or recently requested parts
// retain their DFFs. Zero is the empty SCM slot.
struct UpgradeMesh {
    dff_model mesh{};
    float radius{};
    unsigned keep{};
    bool attempted{};
    void release() { dff_free_model(&mesh); *this={}; }
    void load(original_world& world,int part) {
        attempted=true;
        ide_object obj{};
        snprintf(obj.name,sizeof obj.name,"%s",scm::partName(part));
        if (!original_world_load_mesh(&world,&obj,&mesh)) return;
        for (unsigned i=0;i<mesh.atomic_count;i++) {
            const auto& a=mesh.atomics[i];
            if (a.geometry>=mesh.geometry_count || a.frame>=mesh.frame_count) {
                dff_free_model(&mesh); mesh={}; return;
            }
            const auto& g=mesh.geometries[a.geometry];
            for (unsigned j=0;g.vertices && j<g.vertex_count;j++) {
                const auto* v=g.vertices+3*j;
                radius=fmaxf(radius,hypotf(v[1],v[2]));
            }
        }
    }
} partsByID[195];

struct Remap {
    int model{},job{};
    GLuint texture{};
    bool wanted{};
    void release() { if (texture) glDeleteTextures(1,&texture); *this={}; }
    void load(original_world& world,const Model& m,int index) {
        model=m.ide.id; job=index; wanted=true;
        char name[64];
        snprintf(name,sizeof name,"%.40s%d.txd",m.ide.model,job+1);
        // CVehicleModelInfo uses the first texture in the numbered dictionary.
        for (size_t i=0;i<world.archive_count[0];i++) {
            const auto& entry=world.archives[0][i];
            if (strcasecmp(name,entry.name)) continue;
            auto* data=(uint8_t*)mem::alloc(entry.size,mem::TAG_WORLD);
            if (!data) return;
            txd_texture tex{};
            uint8_t* rgba=nullptr;
            uint16_t width=0,height=0;
            if (gamefiles_read_range(&world.files,0,uint32_t(entry.offset),uint32_t(entry.offset>>32),entry.size,data) &&
                txd_get(data,entry.size,0,&tex) && txd_decode(&tex,0,&rgba,&width,&height)) {
                glGenTextures(1,&texture);
                glBindTexture(GL_TEXTURE_2D,texture);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
            }
            free(rgba);
            mem::free(data);
            return;
        }
    }
} remaps[Capacity];
Remap* remapFor(int model,int job) {
    if (job>=0 && model) for (auto& r:remaps) if (r.model==model && r.job==job) return &r;
    return nullptr;
}
// CCustomCarPlateMgr. The charset is shared, only the 64x16 text layer
// varies per vehicle. Do not replace textures on the shared DFF model.
struct PlateTextures {
    uint8_t* letters{};
    GLuint backs[3]{};
    struct Slot { char text[9]; GLuint id; } slots[Capacity]{};
    void load(const uint8_t* data,size_t size) {
        if (!data || letters) return;
        txd_texture t{};
        for (size_t i=0;txd_get(data,size,i,&t);i++) {
            bool chars=!strcasecmp(t.name,"platecharset");
            int back=-1;
            for (int j=0;j<3;j++) if (!strcasecmp(t.name,j==0 ? "plateback1" : j==1 ? "plateback2" : "plateback3")) back=j;
            if (!chars && back<0) continue;
            uint8_t* rgba=nullptr;
            uint16_t w=0,h=0;
            if (!txd_decode(&t,0,&rgba,&w,&h)) continue;
            if (chars && w==32 && h>=160 && !letters) { letters=rgba; continue; }
            if (back>=0 && !backs[back]) {
                glGenTextures(1,&backs[back]);
                upload(backs[back],w,h,rgba);
            }
            free(rgba);
        }
    }
    static void upload(GLuint id,int w,int h,const uint8_t* rgba) {
        glBindTexture(GL_TEXTURE_2D,id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    }
    GLuint get(const Car& c) {
        if (!letters || !*c.plate.text) return 0;
        for (int i=0;i<Capacity;++i) if (&cars[i]==&c) {
            auto& s=slots[i];
            if (s.id && !strcmp(s.text,c.plate.text)) return s.id;
            memcpy(s.text,c.plate.text,sizeof s.text);
            // The 3DS backend allocates on every glTexImage2D.
            if (s.id) glDeleteTextures(1,&s.id);
            glGenTextures(1,&s.id);
            if (!s.id) return 0;
            uint8_t pixels[16*64*4];
            for (int j=0;j<8;++j) {
                unsigned ch=uint8_t(s.text[j]);
                if (ch>='a' && ch<='z') ch-=32;
                int glyph=ch>='A' && ch<='Z' ? ch-'A' : ch>='0' && ch<='9' ? 26+ch-'0' : 36;
                for (int y=0;y<16;y++)
                    memcpy(pixels+(64*y+j*8)*4,letters+((16*(glyph/4)+y)*32+8*(glyph%4))*4,32);
            }
            upload(s.id,64,16,pixels);
            return s.id;
        }
        return 0;
    }
    void clear() {
        for (auto& s:slots) if (s.id) glDeleteTextures(1,&s.id);
        for (auto& id:backs) if (id) glDeleteTextures(1,&id);
        free(letters);
        *this={};
    }
} plates;
// CAutomobile::CAutomobile configures CDoor::Init from handling.cfg.
// Order matches SCM 095E and RPC 24 (bonnet, boot, LF, RF, LR, RR).
constexpr int doorDegrees(unsigned flags,int hinge) {
    if (!hinge) return flags&0x10 ? -54 : 54;
    if (hinge==1) return flags&0x20 ? -72 : flags&0x40 ? 90 : -54;
    const bool wide=flags&(hinge<4 ? 2u : 1u); // Bus front or van rear
    return (hinge&1 ? 1 : -1)*(wide ? 90 : 72);
}
static_assert(doorDegrees(0x10,0)==-54 && doorDegrees(0x20,1)==-72 && doorDegrees(0x40,1)==90);
static_assert(doorDegrees(2,2)==-90 && doorDegrees(1,5)==90 && doorDegrees(0,3)==72);

// Model-specific dictionaries, loose files and parents take precedence.
// Only the final vehicle.txd fallback has a common identity across cars.
struct GenericTextures {
    struct Entry {
        GLuint id{};
        unsigned references{};
        char name[33]{};
    } entries[32]{};
    uint8_t* data{};
    size_t size{};
    unsigned readers{};

    // Loading can switch between models before all textures are uploaded.
    // Keep at most one source dictionary and drop it after the last reader.
    void open(original_world& world,bool& reader) {
        if (reader) return;
        if (!readers && !gamefiles_read_file(&world.files,"models/generic/vehicle.txd",&data,&size)) return;
        ++readers;
        reader=true;
    }
    void close(bool& reader) {
        if (!reader) return;
        reader=false;
        if (!--readers) {
            free(data);
            data=nullptr;
            size=0;
        }
    }
    GLuint acquire(original_world& world,bool& reader,const char* name,unsigned& shared) {
        unsigned freeSlot=0;
        for (unsigned i=0;i<sizeof entries/sizeof entries[0];i++) {
            auto& e=entries[i];
            if (!e.id) { freeSlot=i+1; continue; }
            if (strcasecmp(name,e.name)) continue;
            ++e.references;
            shared=i+1;
            return e.id;
        }
        open(world,reader);
        txd_texture t{};
        for (size_t i=0;reader && txd_get(data,size,i,&t);i++) {
            if (strcasecmp(name,t.name)) continue;
            uint8_t* pixels=nullptr;
            uint16_t w=0,h=0;
            if (!txd_decode(&t,0,&pixels,&w,&h)) break;
            GLuint id=0;
            glGenTextures(1,&id);
            if (id) PlateTextures::upload(id,w,h,pixels);
            free(pixels);
            // An oversized modded dictionary can still use private handles.
            if (id && freeSlot) {
                auto& e=entries[freeSlot-1];
                e.id=id;
                e.references=1;
                memcpy(e.name,t.name,sizeof e.name);
                shared=freeSlot;
            }
            return id;
        }
        return 0;
    }
    void release(GLuint id,unsigned shared) {
        if (!id) return;
        if (shared) {
            auto& e=entries[shared-1];
            if (--e.references) return;
            e={};
        }
        glDeleteTextures(1,&id);
    }
} genericTextures;

// Only one online vehicle loader advances per tick. Retain its primary
// TXD across uploads, falling back to the normal parent/loose file lookup.
struct VehicleDictionary {
    int owner{};
    uint8_t* data{};
    size_t size{};
    void clear() {
        mem::free(data);
        *this={};
    }
    void select(original_world& world,int id,const char* name) {
        if (owner==id) return;
        clear();
        owner=id;
        char file[128];
        if (snprintf(file,sizeof file,"%s.txd",name)>=int(sizeof file)) return;
        for (unsigned pack=0;pack<2;pack++) for (size_t i=0;i<world.archive_count[pack];i++) {
            const auto& e=world.archives[pack][i];
            if (strcasecmp(e.name,file)) continue;
            if (!e.size || e.size>512*1024) return;
            data=static_cast<uint8_t*>(mem::alloc(e.size,mem::TAG_TEXTURE));
            if (data && gamefiles_read_range(&world.files,pack,uint32_t(e.offset),
                                           uint32_t(e.offset>>32),e.size,data)) size=e.size;
            return;
        }
    }
    bool decode(const char* name,uint8_t** pixels,uint16_t* w,uint16_t* h) const {
        txd_texture t{};
        for (unsigned i=0;size && txd_get(data,size,i,&t);i++)
            if (!strcasecmp(name,t.name)) return txd_decode(&t,0,pixels,w,h);
        return false;
    }
} onlineDictionary;

struct RenderModel {
GLuint plateText{},plateBack{};
GLuint remap=0;
int mounts[13];
float exhaust[3]{};
bool road=false;
int primaryIndex=-1,secondaryIndex=-1;
Model model{};
float drawRadius=4.f;
int lodAtomic=-1;
#ifdef __3DS__
ctr::IndexedMesh* indexed=nullptr;
unsigned compiled=0;
#endif
int paint;
dff_model mesh;
int stage,wheel=-1;
float wheelScale[2];
int dummies[4];
Part* parts=nullptr;
// DFF material storage lives until unload(), including streamed models.
struct Texture { const char* name; GLuint id; unsigned shared; };
Texture textures[48];
unsigned textureCount,loaded;
bool genericReader=false;

bool readDefinitions(original_world& world,int id) {
    uint8_t* data=nullptr;
    size_t length=0,count=0;
    vehparse_ide_entry* vehicles=nullptr;
    if (!gamefiles_read_file(&world.files,"data/vehicles.ide",&data,&length)) return false;
    if (vehparse_ide((char*)data,length,&vehicles,&count))
        for (size_t i=0;i<count;i++) if (vehicles[i].id==id) model.ide=vehicles[i];
    free(data);
    free(vehicles);
    if (!model.ide.id || !gamefiles_read_file(&world.files,"data/handling.cfg",&data,&length)) return false;
    vehparse_handling_entry* entries=nullptr;
    if (vehparse_handling((char*)data,length,&entries,&count))
        for (size_t i=0;i<count;i++)
            if (!strcasecmp(entries[i].name,model.ide.handling)) model.handling=entries[i];
    // cHandlingDataMgr::LoadHandlingData, class rows share the IDE handling key.
    if (model.specialized()) {
        char tag=model.bike() ? '!' : model.boat() ? '%' : '$';
        const char* end=(char*)data+length;
        for (const char* row=(char*)data;row<end;) {
            const char* next=(const char*)memchr(row,'\n',end-row);
            if (!next) next=end;
            if (*row==tag && next-row<512) {
                char line[512],name[128];
                memcpy(line,row,next-row);
                line[next-row]=0;
                int start=0;
                if (sscanf(line+1,"%127s%n",name,&start)==1 && !strcasecmp(name,model.ide.handling)) {
                    char* cursor=line+1+start;
                    for (auto& field:model.special) {
                        char* after;
                        float value=strtof(cursor,&after);
                        if (after==cursor || !isfinite(value)) break;
                        field=value;
                        cursor=after;
                    }
                    break;
                }
            }
            if (next==end) break;
            row=next+1;
        }
    }
    free(entries);
    free(data);
    auto& h=model.handling;
    // cTransmission::InitGearRatios. The parser stores speed per 50 Hz tick
    // and acceleration per driven wheel. Convert once to metres and seconds.
    int n=h.gears=h.gears<1 ? 1 : h.gears>6 ? 6 : h.gears;
    const float top=handling::speed(h.max_vel);
    handling::transmission(model.gears,n,top,handling::speed(h.max_reverse),
                           handling::acceleration(h.engine_accel),h.handling_flags);
    road=h.mass>0 && h.turn_mass>0 && top>0 && h.max_flat>0 && h.engine_accel>0 && h.brake_decel>0 &&
           h.steering_lock>0 && model.ide.wheel_front>.1;
    return true;
}

bool readModel(original_world& world) {
    ide_object object{};
    memcpy(object.name,model.ide.model,sizeof object.name);
    if (!original_world_load_vehicle_mesh(&world,&object,&mesh,&model.body)) return false;
    // Modded meshes may omit the collision plugin.
    if (!model.body.count) {
        for (int row=-1;row<=1;row++) for (float x:{-.51f,.51f})
            model.body.spheres[model.body.count++]={x,row*2.14f,.17f,.55f};
        for (float y:{-.8f,.6f}) model.body.spheres[model.body.count++]={0,y,.25f,.65f};
    }
    if (model.body.upper[2]<=model.body.lower[2]) {
        for (unsigned i=0;i<model.body.count;i++) {
            const auto& sphere=model.body.spheres[i];
            const float xyz[]={sphere.x,sphere.y,sphere.z};
            for (int j=0;j<3;j++) {
                float lo=xyz[j]-sphere.r,hi=xyz[j]+sphere.r;
                if (!i || lo<model.body.lower[j]) model.body.lower[j]=lo;
                if (!i || hi>model.body.upper[j]) model.body.upper[j]=hi;
            }
        }
    }
    // Bound the collision spheres about the rotation origin, including
    // fallback bodies and long vehicles whose COL centre is offset.
    for (float& axis:model.body.bound_center) axis=0;
    model.body.bound_radius=0;
    for (unsigned i=0;i<model.body.count;i++) {
        const auto& sphere=model.body.spheres[i];
        const float reach=sqrtf(sphere.x*sphere.x+sphere.y*sphere.y+sphere.z*sphere.z)+sphere.r;
        model.body.bound_radius=fmaxf(model.body.bound_radius,reach);
        // Allow extra space for open doors and the projected footprint.
        drawRadius=fmaxf(drawRadius,reach+1.f);
        model.roofZ=fmaxf(model.roofZ,sphere.z+sphere.r);
    }
    const char* names[]={"wheel_lf_dummy","wheel_rf_dummy","wheel_lb_dummy","wheel_rb_dummy"};
    parts=(Part*)mem::alloc(sizeof(Part)*mesh.frame_count,mem::TAG_WORLD);
    if (!parts) return false;
    for (int& id:dummies) id=-1;
    for (int& mount:mounts) mount=-1;
    for (unsigned i=0;i<mesh.frame_count;i++) {
        const auto& f=mesh.frames[i];
        if (f.parent>=int(i)) return false;
        if (!strcmp(f.name,"exhaust")) for (int k=0;k<3;k++) exhaust[k]=f.pos[k];
        static constexpr const char* sockets[]={"ug_bonnet","ug_bonnet_left","ug_spoiler","ug_wing_left",
            "ug_frontbullbar","ug_backbullbar","ug_lights","ug_roof","ug_nitro","ug_bonnet_right",
            "ug_wing_right","bump_front_dummy","bump_rear_dummy"};
        for (int k=0;k<13;k++) if (!strcasecmp(f.name,sockets[k])) mounts[k]=i;
        // CVehicleModelInfo component names. Classify once, not per draw pass.
        static constexpr const char* namesByPart[]={
            "bonnet_","boot_","door_lf_","door_rf_","door_lr_","door_rr_",
            "wing_lf_","wing_rf_","wing_lr_","wing_rr_","windscreen_","bump_front_","bump_rear_"
        };
        auto& part=parts[i];
        part={0,-1,strstr(f.name,"_ok")!=nullptr,strstr(f.name,"_dam")!=nullptr,strstr(f.name,"_vlo")!=nullptr};
        if (!strncasecmp(f.name,"extra",5) && f.name[5]>='1' && f.name[5]<='6' && !f.name[6])
            part.extra=1u<<(f.name[5]-'1');
        for (int k=0;k<13;k++) if (!strncmp(f.name,namesByPart[k],strlen(namesByPart[k]))) {
            part.bit=k<6 ? Doors[k] : Panels[k-6];
            if (k<6 && strstr(f.name,"_dummy")) part.hinge=k;
            break;
        }
        for (int end=0;end<2;end++) if (!strcmp(f.name,end ? "taillights" : "headlights"))
            for (int k=0;k<3;k++) model.lamps[end][k]=f.pos[k];
        bool rear=!strcmp(f.name,"ped_backseat");
        if (rear || !strcmp(f.name,"ped_frontseat")) {
            if (rear) model.hasRearSeat=true;
            auto& seat=rear ? model.rearSeat : model.seat;
            seat[0]=-fabs(f.pos[0]); seat[1]=f.pos[1]; seat[2]=f.pos[2];
        }
        for (int j=0;j<4;j++) if (!strcmp(f.name,names[j])) dummies[j]=i;
    }
    for (int id:dummies) if (id<0) road=false;
    for (int i=0;i<4;i++) {
        if (dummies[i]<0) continue;
        const auto& pos=mesh.frames[dummies[i]].pos;
        model.wheel[i][0]=pos[0];
        model.wheel[i][1]=pos[1];
        model.wheel[i][2]=pos[2];
    }
    // CAutomobile::SetupSuspensionLines / CalculateHeightAboveRoad.
    const auto& spring=model.handling.suspension;
    if (!(spring[0]>.25 && spring[3]>spring[4])) road=false;
    if (road) {
        const float rest=spring[4]+(spring[3]-spring[4])*.25/spring[0];
        model.rideHeight=model.ide.wheel_front*.5f-model.wheel[0][2]-rest;
        model.wheelbase=mesh.frames[dummies[0]].pos[1]-mesh.frames[dummies[2]].pos[1];
    }
    for (unsigned i=0;i<mesh.atomic_count;i++) {
        const auto& a=mesh.atomics[i];
        if (a.frame>=mesh.frame_count || a.geometry>=mesh.geometry_count) return false;
        if (!strcmp(mesh.frames[a.frame].name,"wheel")) wheel=a.geometry;
        if (model.rotor() && !strcmp(mesh.frames[a.frame].name,"static_rotor")) {
            const auto& blade=mesh.geometries[a.geometry];
            const auto& hub=mesh.frames[a.frame];
            for (int k=0;k<3;k++) model.rotorHub[k]=hub.pos[k];
            for (int k=hub.parent;k>=0;k=mesh.frames[k].parent) {
                const auto& parent=mesh.frames[k];
                const auto& r=parent.rot;
                const float x=model.rotorHub[0],y=model.rotorHub[1],z=model.rotorHub[2];
                for (int j=0;j<3;j++) model.rotorHub[j]=parent.pos[j]+r[j]*x+r[j+3]*y+r[j+6]*z;
            }
            for (unsigned j=0;blade.vertices && j<blade.vertex_count;j++) {
                const auto* v=blade.vertices+3*j;
                model.rotorRadius=fmaxf(model.rotorRadius,hypotf(v[0],v[1]));
            }
        }
        if (parts[a.frame].lod && mesh.geometries[a.geometry].triangle_count &&
            mesh.geometries[a.geometry].vertices && mesh.geometries[a.geometry].triangles)
            lodAtomic=int(i);
        const auto& g=mesh.geometries[a.geometry];
        for (unsigned j=0;j<g.material_count;j++) {
            const char* name=g.materials[j].texture;
            if (!*name) continue;
            unsigned k=0;
            while (k<textureCount && strcmp(textures[k].name,name)) ++k;
            if (k==textureCount && k<48) textures[textureCount++].name=name;
        }
    }
    if (!plates.letters) {
        genericTextures.open(world,genericReader);
        if (genericReader) plates.load(genericTextures.data,genericTextures.size);
    }
    if (model.bike()) {
        model.wheelbase=1.4f;
        model.rideHeight=.55f;
        // Wheel dummies are relative to the fork, not the chassis.
        for (unsigned i=0;i<mesh.frame_count;i++) {
            const auto& f=mesh.frames[i];
            parts[i].bikeSteer=!strcmp(f.name,"forks_front") || !strcmp(f.name,"handlebars") ||
                               !strcmp(f.name,"wheel_front");
            int axle=!strcmp(f.name,"wheel_front") ? 0 : !strcmp(f.name,"wheel_rear") ? 2 : -1;
            if (axle<0) continue;
            parts[i].bikeWheel=true;
            auto& hub=model.wheel[axle];
            for (int j=0;j<3;j++) hub[j]=f.pos[j];
            for (int k=f.parent;k>=0;k=mesh.frames[k].parent) {
                const auto& parent=mesh.frames[k];
                const auto& r=parent.rot;
                const float x=hub[0],y=hub[1],z=hub[2];
                for (int j=0;j<3;j++) hub[j]=parent.pos[j]+r[j]*x+r[j+3]*y+r[j+6]*z;
            }
            if (!axle) model.rideHeight=fmaxf(.32f,model.ide.wheel_front*.5f-hub[2]);
        }
        float length=model.wheel[0][1]-model.wheel[2][1];
        if (length>.75f && length<3.f) model.wheelbase=length;
        else { model.wheel[0][1]=.7f; model.wheel[2][1]=-.7f; }
    } else if (model.rotor() || model.plane()) model.rideHeight=1.2f;
    if (model.wheelbase<=1 || wheel<0) road=false;
    if (!road) {
        // Non-automobiles keep their own hierarchy, including bike forks,
        // propellers and landing gear. The road solver needs four wheels.
        wheel=-1;
        return mesh.atomic_count!=0;
    }
    // Like vehiclemodel.cpp, normalize the actual DFF tyre to the IDE
    // diameter. A 70 cm tyre may already measure 70 cm in mesh space.
    const auto& tyre=mesh.geometries[wheel];
    double radius=0;
    for (unsigned i=0;i<tyre.vertex_count;i++) {
        const double* v=tyre.vertices+3*i;
        radius=fmax(radius,hypot(v[1],v[2]));
    }
    if (!(radius>.05 && isfinite(radius))) return false;
    wheelScale[0]=model.ide.wheel_front/(2*radius);
    wheelScale[1]=(model.ide.wheel_rear>.1 ? model.ide.wheel_rear : model.ide.wheel_front)/(2*radius);
    return true;
}

bool loadTexture(original_world& world,Texture& t,bool online,bool cachedOnly=false) {
    uint8_t* pixels=nullptr;
    uint16_t w=0,h=0;
    bool cached=online && onlineDictionary.decode(t.name,&pixels,&w,&h);
    if (cachedOnly && !cached) return false;
    if (!cached && !original_world_load_texture(&world,model.ide.txd,t.name,&pixels,&w,&h)) {
        t.id=genericTextures.acquire(world,genericReader,t.name,t.shared);
        return true;
    }
    if (!pixels) return true;
    glGenTextures(1,&t.id);
    if (t.id) PlateTextures::upload(t.id,w,h,pixels);
    free(pixels);
    return true;
}

void geometry(const dff_geometry& g,const unsigned char* light,bool glass,[[maybe_unused]] bool extra=false) {
    if (!g.vertices || !g.triangles) return;
    unsigned batches=g.material_count;
    SurfaceLight surface{};
    bool transformed=false;
#ifdef __3DS__
    const auto* cache=indexed && !extra ? indexed+(&g-mesh.geometries) : nullptr;
    bool bound=false;
    if (cache && cache->fixed) batches=cache->count;
#endif
    for (unsigned batch=0;batch<batches;batch++) {
        unsigned m=batch;
#ifdef __3DS__
        if (cache && cache->fixed) m=cache->batches[batch].material;
#endif
        const auto& mat=g.materials[m];
        const auto* c=mat.rgba;
        // The cracked windscreen stores coverage in its texture, even
        // when the material itself is nearly opaque.
        if ((c[3]<240 || !strcasecmp(mat.texture,"vehicleshatter128"))!=glass) continue;
        const bool mainPaint=c[0]==60 && c[1]==255 && !c[2];
        const bool trimPaint=c[0]==255 && !c[1] && c[2]==175;
        const bool painted=mainPaint || trimPaint;
        const bool pane=glass && c[3]<240 && !strcasecmp(mat.texture,"vehiclegeneric256");
        const bool reflective=g.normals && (painted || pane);
        if (reflective && !transformed) {
            surface.transform();
            transformed=true;
        }
        // vehiclegrunge256 is the dirt layer. The base paint is clean.
        GLuint id=0;
        if (g.uvs && *mat.texture && !(reflective && pane) && !(painted && !strcasecmp(mat.texture,"vehiclegrunge256")))
            for (unsigned k=0;k<textureCount;k++)
                if (!strcmp(textures[k].name,mat.texture)) { id=textures[k].id; break; }
        if (remap && g.uvs && !strncasecmp(mat.texture,"remap",5)) id=remap;
        if (plateText && !strcasecmp(mat.texture,"carplate")) id=plateText;
        if (plateBack && !strcasecmp(mat.texture,"carpback")) id=plateBack;
        if (id) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,id); }
        else glDisable(GL_TEXTURE_2D);
        // CVehicleModelInfo primary and secondary paint placeholders.
        static const unsigned char primary[][3]={{46,109,78},{150,49,38},{195,182,141},{52,83,133},{90,95,102},{15,17,19}},secondary[]={201,208,185};
        const auto* rgb=mainPaint ? (unsigned(primaryIndex)<unsigned(colorCount) ? palette[primaryIndex] : primary[paint]) :
                        trimPaint ? (unsigned(secondaryIndex)<unsigned(colorCount) ? palette[secondaryIndex] : secondary) : c;
        glColor4ub(rgb[0]*light[0]/255,rgb[1]*light[1]/255,rgb[2]*light[2]/255,c[3]);
#ifdef __3DS__
        if (cache && cache->fixed) {
            const auto& b=cache->batches[batch];
            if (reflective) {
                // PICA uses one material colour. Average across the batch
                // so a single triangle cannot flash the entire chassis.
                SurfaceLight::Shading mean{};
                const unsigned count=b.count<8 ? b.count : 8;
                for (unsigned j=0;j<count;j++) {
                    unsigned v=cache->indices[b.first+j*b.count/count];
                    auto value=surface.sample(g.normals+3*v);
                    mean.diffuse+=value.diffuse/count;
                    mean.shine+=value.shine/count;
                }
                surface.color(mean,rgb,light,c[3]/255.f,pane);
            } else if (g.normals)
                glColor4f(rgb[0]*light[0]*b.shade/65025.f,rgb[1]*light[1]*b.shade/65025.f,
                          rgb[2]*light[2]*b.shade/65025.f,c[3]/255.f);
            if (!bound && !ctr::beginIndexed(cache->fixed)) return;
            bound=true;
            ctr::drawIndexed(cache->indices+b.first,b.count);
            continue;
        }
#endif
        pc_mesh::Triangles triangles(id!=0,g.normals!=nullptr);
        for (unsigned t=0;t<g.triangle_count;t++) {
            const auto* idx=g.triangles+4*t;
            if (idx[3]!=m || idx[0]>=g.vertex_count || idx[1]>=g.vertex_count || idx[2]>=g.vertex_count) continue;
            for (int j=0;j<3;j++) {
                if (id) triangles.uv(g.uvs+2*idx[j]);
                const auto* v=g.vertices+3*idx[j];
                if (reflective) {
                    surface.color(surface.sample(g.normals+3*idx[j]),rgb,light,c[3]/255.f,pane,&triangles);
                } else if (g.normals) {
                    const double* n=g.normals+3*idx[j];
                    float shade=.78f+.18f*n[2]-.1f*n[0]+.08f*n[1];
                    triangles.color(rgb[0]*light[0]*shade/65025.f,rgb[1]*light[1]*shade/65025.f,
                              rgb[2]*light[2]*shade/65025.f,c[3]/255.f);
                }
                triangles.vertex(v);
            }
        }
        triangles.end();
    }
}

static bool gearFrame(const char* name) {
    return !strcmp(name,"gear_l") || !strcmp(name,"gear_r") ||
           !strcmp(name,"wheel_l") || !strcmp(name,"wheel_r") ||
           !strcmp(name,"wheel_lm_dummy") || !strcmp(name,"wheel_rm_dummy");
}

// Rendering and bullet tests must agree on the active atomic and its
// body-space offset, including parts bent by earlier collisions.
int frameChain(int index,const Car& car,int (&chain)[32],float (&offset)[3],
               unsigned isolated=0,bool low=false,bool glass=false) {
    int n=0;
    bool matched=!isolated;
    unsigned component=0;
    for (int i=index;i>=0;i=mesh.frames[i].parent) {
        const auto& part=parts[i];
        if (model.rotor() || model.plane()) {
            const char* name=mesh.frames[i].name;
            if (model.plane() && car.gearTravel==90 && gearFrame(name)) return 0;
            if (car.rotorRPM>.6f ? !strncmp(name,"static_rotor",12) || !strncmp(name,"static_prop",11)
                                : !strncmp(name,"moving_rotor",12) || !strncmp(name,"moving_prop",11)) return 0;
        }
        if (part.extra && (car.extras&0x80) && !(car.extras&part.extra)) return 0;
        if (n==32 || (part.lod && !low) || (part.bit&car.missing)) return 0;
        // Door glass can be a child of the hinge or share the door atomic.
        if (part.hinge>=2 && ((model.handling.model_flags&0x100) ||
            (glass && ((car.openWindows|car.scars.windows)&(1u<<(part.hinge-2)))))) return 0;
        if (part.bit==isolated) matched=true;
        if (!component && part.bit) component=part.bit;
        if (part.damaged ? !(part.bit&car.damaged) : part.intact && (part.bit&car.damaged)) return 0;
        chain[n++]=i;
    }
    if (!matched) return 0;
    if (!isolated && component && car.dent(component)) {
        const float d=car.dent(component)*.01f;
        if (component&(Front|Rear)) offset[1]=component==Front ? -d : d;
        else if (component&(Hood|Trunk)) {
            offset[1]=component==Hood ? -d : d;
            offset[2]=d*.5f;
        } else if (component&(LeftFront|LeftRear|RightFront|RightRear))
            offset[0]=component&(LeftFront|LeftRear) ? d : -d;
    }
    return n;
}
bool applyFrame(int index,const Car& car,unsigned isolated=0,bool low=false,bool glass=false) {
    int chain[32];
    float offset[3]{};
    int n=frameChain(index,car,chain,offset,isolated,low,glass);
    if (!n) return false;
    if (offset[0] || offset[1] || offset[2]) glTranslatef(offset[0],offset[1],offset[2]);
    bool steered=false;
    while (n) {
        int frame=chain[--n];
        const auto& f=mesh.frames[frame];
        const auto* r=f.rot;
        const GLdouble m[]={r[0],r[1],r[2],0,r[3],r[4],r[5],0,r[6],r[7],r[8],0,
                            f.pos[0],f.pos[1],f.pos[2],1};
        glMultMatrixd(m);
        // CPlane uses separate struts and wheel dummies on fixed-wing models.
        if (model.plane() && car.gearTravel && gearFrame(f.name))
            glTranslatef(0,0,car.gearTravel/90.f);
        if (model.rotor() && car.spin) {
            if (!strcmp(f.name,"moving_rotor") || !strcmp(f.name,"static_rotor"))
                glRotatef(car.spin*57.29578f,0,0,1);
            if (!strcmp(f.name,"moving_rotor2") || !strcmp(f.name,"static_rotor2"))
                glRotatef(car.spin*114.59156f,1,0,0);
        }
        if (model.plane() && (!strncmp(f.name,"static_prop",11) || !strncmp(f.name,"moving_prop",11)))
            glRotatef(car.spin*57.29578f,0,1,0);
        // BMX_pedal starts with the right foot at the top. Both pedal
        // frames are children of chainset, so undo its pitch at each spindle.
        if (model.ide.type==vehdata::VEH_BMX && car.occupied && !car.doorSeat) {
            if (!strcmp(f.name,"chainset"))
                glRotatef(-360.f*pc_actor_query(0x0613,"BMX_pedal"),1,0,0);
            else if (!strcmp(f.name,"pedal_l") || !strcmp(f.name,"pedal_r"))
                glRotatef(360.f*pc_actor_query(0x0613,"BMX_pedal"),1,0,0);
        }
        // CBike::SetupModelNodes. A wheel under forks_front inherits
        // steering from its parent, while a standalone wheel needs its own.
        if (!steered && parts[frame].bikeSteer) {
            glRotatef(car.steer*57.29578f,0,0,1);
            steered=true;
        }
        if (parts[frame].bikeWheel) glRotatef(-car.spin*57.29578f,1,0,0);
        int hinge=parts[frame].hinge;
        if (hinge>=0 && car.doors[hinge]>0) {
            float angle=doorDegrees(model.handling.model_flags,hinge)*car.doors[hinge];
            glRotatef(angle,hinge<2 ? 1.f : 0.f,0,hinge<2 ? 0.f : 1.f);
        }
    }
    return true;
}

int load(original_world& world,int id,bool online=false) {
    if (stage==0) { if (!readDefinitions(world,id)) return -1; ++stage; return 0; }
    if (stage==1) { if (!readModel(world)) return -1; ++stage; return 0; }
    if (loaded<textureCount) {
        if (online) onlineDictionary.select(world,id,model.ide.txd);
        loadTexture(world,textures[loaded++],online);
        if (!online) return 0;
        // Never perform a second archive read or fallback lookup in this tick.
        if (loaded<textureCount && onlineDictionary.size && onlineDictionary.size<=128*1024 &&
            loadTexture(world,textures[loaded],true,true)) ++loaded;
        if (loaded<textureCount) return 0;
        onlineDictionary.clear();
#ifdef __3DS__
        return 0;
#endif
    }
#ifdef __3DS__
    if (!compiled && mesh.geometry_count) {
        indexed=static_cast<ctr::IndexedMesh*>(mem::alloc(sizeof(*indexed)*mesh.geometry_count,mem::TAG_WORLD));
        if (indexed) memset(indexed,0,sizeof(*indexed)*mesh.geometry_count);
    }
    if (indexed && compiled<mesh.geometry_count) {
        indexed[compiled].build(mesh.geometries[compiled],false);
        ++compiled;
        return 0;
    }
#endif
    genericTextures.close(genericReader);
    return 1;
}

// Low-poly silhouette in seat-local coordinates, behind the glass pass.
void driver() {
    glDisable(GL_TEXTURE_2D);
    auto section=[](float z,float height,float width,float depth) {
        glBegin(GL_QUAD_STRIP);
        for (int j=0;j<=8;j++) {
            float t=j*.78539816f;
            float x=width*cosf(t),y=depth*sinf(t);
            glVertex3f(x,y,z);
            glVertex3f(x*.8f,y*.8f,z+height);
        }
        glEnd();
        glBegin(GL_TRIANGLE_FAN);
        for (int j=0;j<8;j++) {
            float t=j*.78539816f;
            glVertex3f(width*.8f*cosf(t),depth*.8f*sinf(t),z+height);
        }
        glEnd();
    };
    glColor3ub(31,36,44);
    section(0,.48f,.24f,.15f);
    glColor3ub(86,63,51);
    section(.48f,.22f,.11f,.12f);
    glColor3ub(29,23,21);
    section(.66f,.07f,.11f,.12f);
}

// CVehicle::DoHeadLightEffect. Fit a fading strip to nearby collision
// surfaces. Stop at missing ground, abrupt drops and solid obstacles.
void projectLights(const Car& car) const {
    // CVehicle::DoHeadLightReflectionImpl. Each half of the twin mask
    // has its own obstacle ray. Clip UVs, never shrink a beam at a wall.
    static constexpr float samples[]={0,.10f,.22f,.40f,.64f,1};
    static constexpr float opacity[]={0,.33f,.35f,.17f,.055f,0};
    const float intensity=timecycle::loaded() ? fminf(1.25f,.30f+.07f*timecycle::current().lightOnGround) : 1;
    const float* lamp=model.lamps[0];
    if (!lamp[1] || !col::inWindow(car.x,car.y) || fabsf(car.roll)>1.1f) return;
    const float s=sinf(car.heading),c=cosf(car.heading);
    const bool twin=fabsf(lamp[0])>=.05f && !(car.brokenLights&5);
    const float width=model.bike() ? 1.25f : fminf(4.f,fmaxf(1.25f,4*fabsf(lamp[0])));
    const float range=1+4*width;
    unsigned tex=pc_ground::texture(twin ? pc_ground::Headlights : pc_ground::Single);
    if (tex) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,tex);
    } else glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    for (int side:{-1,1}) {
        if ((side>0 && fabsf(lamp[0])<.05f) || (car.brokenLights&(side<0 ? 1 : 4))) continue;
        const float off=side*fabsf(lamp[0]);
        float origin[]={car.x+c*off-s*lamp[1],car.y+s*off+c*lamp[1],car.z+lamp[2]};
        float end[]={origin[0]-s*range,origin[1]+c*range,origin[2]+range*sinf(car.pitch)};
        col::Hit hit;
        const float reach=col::castSegment(origin,end,hit) ? range*hit.t : range;
        if (reach<=1) continue;
        struct Row { float x,y,z,r,dz,alpha,v; } rows[6];
        int n=0;
        float z=car.z-model.rideHeight;
        for (int i=0;i<6;i++) {
            const float d=fminf(1+samples[i]*(range-1),reach);
            float x=origin[0]-s*d,y=origin[1]+c*d;
            if (!col::groundAt(x,y,z+1.f,z-1.3f,hit) || hit.nz<.7f) break;
            z=hit.z;
            float r=tex ? width : .37f+fminf(d,5.5f)*.29f;
            const float t=(d-1)/(range-1);
            float alpha=opacity[i];
            if (t<samples[i] && i)
                alpha=opacity[i-1]+(t-samples[i-1])/(samples[i]-samples[i-1])*(alpha-opacity[i-1]);
            rows[n++]={x,y,z+.04f,r,-r*(c*hit.nx+s*hit.ny)/hit.nz,alpha*intensity,.992f-.984f*t};
            if (d>=reach) break;
        }
        if (n<2) continue;
        if (tex) {
            glColor4f(1,.91f,.81f,.32f*intensity*(1+.22f*weather::g.wetRoads));
            glBegin(GL_QUAD_STRIP);
            for (int i=0;i<n;i++) {
                const auto& row=rows[i];
                for (int edge:{-1,1}) {
                    const float u=.5f+.492f*(twin ? (side+edge)*.5f : float(edge));
                    const float lateral=(u-.5f)/.492f-(twin ? off/width : 0);
                    glTexCoord2f(u,row.v);
                    glVertex3f(row.x+c*width*lateral,row.z+row.dz*lateral,-row.y-s*width*lateral);
                }
            }
            glEnd();
            continue;
        }
        glBegin(GL_TRIANGLES);
        auto vertex=[&](const Row& row,int edge) {
            glColor4f(1,.92f,.68f,edge ? 0 : row.alpha);
            glVertex3f(row.x+c*row.r*edge,row.z+row.dz*edge,-row.y-s*row.r*edge);
        };
        for (int i=1;i<n;i++) for (int j=-1;j<1;j++) {
            vertex(rows[i-1],j); vertex(rows[i-1],j+1); vertex(rows[i],j);
            vertex(rows[i],j); vertex(rows[i-1],j+1); vertex(rows[i],j+1);
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

// CVehicle::DoTailLightEffect. Project each intact rear lamp onto the
// local road plane so the reflection fades on slopes and vanishes in air.
void rearPool(const Car& car,bool brake,bool reverse) const {
    const auto* lamp=model.lamps[1];
    if (!lamp[1] || (car.brokenLights&64) || fabsf(car.roll)>1.1f || !col::inWindow(car.x,car.y)) return;
    float s=sinf(car.heading),c=cosf(car.heading);
    const float strength=(brake ? .42f : reverse ? .25f : .17f)*(1-.85f*finish.day);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    for (int side:{-1,1}) {
        if (side>0 && fabsf(lamp[0])<.05f) continue;
        float x=car.x+c*side*fabsf(lamp[0])-s*(lamp[1]-.48f);
        float y=car.y+s*side*fabsf(lamp[0])+c*(lamp[1]-.48f);
        col::Hit hit;
        float ground=car.z-model.rideHeight;
        if (!col::groundAt(x,y,ground+.66f,ground-.8f,hit) || hit.nz<.7f) continue;
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(1,reverse ? .92f : .055f,reverse ? .8f : .02f,strength);
        glVertex3f(x,hit.z+.04f,-y);
        glColor4f(1,reverse ? .92f : .055f,reverse ? .8f : .02f,0);
        for (int i=0;i<=10;i++) {
            float u=.78f*cosf(i*.628319f),v=1.35f*sinf(i*.628319f);
            float dx=c*u-s*v,dy=s*u+c*v;
            glVertex3f(x+dx,hit.z+.04f-(hit.nx*dx+hit.ny*dy)/hit.nz,-y-dy);
        }
        glEnd();
    }
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

// CShadows::StoreShadowForVehicle. Parked network cars have no local
// suspension contacts. Project onto the road independently of physics.
void drawShadow(const Car& car) const {
    col::Hit hit;
    if (!col::groundAt(car.x,car.y,car.z+.1f,car.z-model.rideHeight-1.8f,hit) || hit.nz<.65f) return;
    float lift=fmaxf(0,car.z-model.rideHeight-hit.z);
    float width=road ? fabsf(model.wheel[0][0])+model.ide.wheel_front*.48f : model.bike() ? .42f : 1.35f;
    float length=road ? model.wheelbase*.5f+.98f : model.bike() ? 1.15f : 2.7f;
    float forward=road ? .5f*(model.wheel[0][1]+model.wheel[2][1]) : 0;
    float s=sinf(car.heading),c=cosf(car.heading);
    const float* sun=timecycle::vectorToSun();
    float offset=(.42f+lift)*finish.day;
    float strength=timecycle::loaded() ? timecycle::current().shadow/255.f : 1;
    float opacity=(.34f+strength*(.34f+.18f*finish.day))*fmaxf(0,1-lift/1.8f);
    auto center=hit;
    float dx=-s*forward-sun[0]*offset,dy=c*forward-sun[1]*offset;
    center.x+=dx; center.y+=dy;
    center.z-=(hit.nx*dx+hit.ny*dy)/hit.nz;
    auto mask=model.bike() ? pc_ground::Bike : model.rotor() ? pc_ground::Heli : pc_ground::Car;
    if (pc_ground::stamp(mask,center,car.heading,width*1.16f,length*1.13f,0,0,0,opacity)) return;
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    auto vertex=[&](float x,float y) {
        float dx=c*x-s*y-sun[0]*offset,dy=s*x+c*y-sun[1]*offset;
        float z=hit.z+.028f-(hit.nx*dx+hit.ny*dy)/hit.nz;
        glVertex3f(car.x+dx,z,-car.y-dy);
    };
    static constexpr float outline[][2]={{1,0},{.96f,.72f},{.78f,.95f},{0,1},{-.78f,.95f},
        {-.96f,.72f},{-1,0},{-.96f,-.72f},{-.78f,-.95f},{0,-1},{.78f,-.95f},{.96f,-.72f},{1,0}};
    glBegin(GL_TRIANGLE_FAN);
    glColor4f(0,0,0,opacity);
    vertex(0,forward);
    for (auto& p:outline) vertex(width*p[0]*.79f,forward+length*p[1]*.83f);
    glEnd();
    glBegin(GL_QUAD_STRIP);
    for (auto& p:outline) {
        glColor4f(0,0,0,opacity);
        vertex(width*p[0]*.79f,forward+length*p[1]*.83f);
#ifdef __3DS__
        // The PICA compatibility path uses one colour per draw.
        glColor4f(0,0,0,opacity*.4f);
#else
        glColor4f(0,0,0,0);
#endif
        vertex(width*p[0]*1.19f,forward+length*p[1]*1.12f);
    }
    glEnd();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void drawPart(int part,const unsigned char* light,bool glass,bool damaged) {
    const auto& upgrade=partsByID[part].mesh;
    for (unsigned i=0;i<upgrade.atomic_count;i++) {
        const auto& a=upgrade.atomics[i];
        const char* name=upgrade.frames[a.frame].name;
        if (strstr(name,damaged ? "_ok" : "_dam")) continue;
        geometry(upgrade.geometries[a.geometry],light,glass,true);
    }
}
unsigned drawUpgrades(const Car& car,const unsigned char* light,bool glass) {
    unsigned replaced=0;
    for (int slot=0;slot<17;slot++) {
        int part=car.mods.fitted[slot];
        if (!part || slot==9 || slot==10 || slot==12 || part>=195) continue;
        const unsigned bit=slot==14 ? Front : slot==15 ? Rear : slot==2 ? Trunk : slot<2 ? Hood : 0u;
        if (bit&car.missing) continue;
        int pair=scm::pairedPart(part);
        if (!partsByID[part].mesh.atomic_count || (pair && !partsByID[pair].mesh.atomic_count)) continue;
        if (slot==14 || slot==15) replaced|=bit;
        for (int id:{part,pair}) if (id) {
            int mount=slot;
            if (slot==1 && scm::partName(id)[3]=='r') mount=9;
            if (slot==3 && scm::partName(id)[3]=='r') mount=10;
            if (slot==14 || slot==15) mount-=3;
            glPushMatrix();
            if (mount>=13 || mounts[mount]<0 || applyFrame(mounts[mount],car))
                drawPart(id,light,glass,(car.damaged&bit)!=0);
            glPopMatrix();
        }
    }
    return replaced;
}
void draw(const Car& car,const unsigned char light[3]) {
    const bool online=mp_playing();
    const auto slot=&car-cars;
    const bool seated=online && pc_visibility::occupants[slot];
    bool low=false;
    bool shadow=car.contacts || (car.traffic && !car.coast && !car.vertical) || online;
    // Keep the local vehicle, door sequences and long-range light effects.
    const float radius=fmaxf(drawRadius,model.rotorRadius+2.f);
#ifdef __3DS__
    const float d2=ctr::frustum.distanceSquared(car.x,car.y,car.z,radius);
    float threshold=48.f*pc_weapon_zoom();
#else
    const float d2=online ? pc_visibility::camera.distanceSquared(car.x,car.y,car.z,radius) : 0.f;
    float threshold=pc_visibility::camera.lod;
#endif
    const bool lit=car.headlights();
    if (d2<0 && !car.occupied && car.stage==Stage::Free && !burning(car)) {
        // The projected headlight beam can cross the screen even with
        // the chassis outside it. Its maximum length is 17 metres.
        if (lit) {
#ifdef __3DS__
            const auto& camera=ctr::frustum;
#else
            const auto& camera=pc_visibility::camera;
#endif
            if (camera.distanceSquared(car.x,car.y,car.z,radius+21.f)>=0) projectLights(car);
        }
        ++pc_visibility::vehicles.culled;
        return;
    }
    shadow=shadow && d2<1.5f*threshold*threshold;
    // The original chassis_vlo includes wheel silhouettes. Use a small
    // return band so parked cars do not flicker at the switch distance.
    static bool distant[Capacity]{};
    if (distant[slot]) threshold*=.88f;
    low=road && lodAtomic>=0 && d2>threshold*threshold && !car.occupied && !seated &&
        car.stage==Stage::Free && !car.openWindows && !car.damaged && !car.missing &&
        !car.burst && !car.wreckTicks && !burning(car) && !car.scars.count && !car.scars.windows;
    if (low) for (float door:car.doors) if (door!=0) low=false;
    if (low) for (auto part:car.mods.fitted) if (part) low=false;
    distant[slot]=low;
    if (low) ++pc_visibility::vehicles.low;
    else ++pc_visibility::vehicles.full;
    auto* job=remapFor(model.ide.id,car.paintjob);
    remap=job ? job->texture : 0;
    plateText=low ? 0 : plates.get(car);
    int design=car.plate.design;
    if (plateText && design<0) {
        int city=zones::cityAt(car.x,car.y,car.z);
        design=city==1 ? 2 : city==3 ? 1 : 0;
    }
    plateBack=unsigned(design)<3 ? plates.backs[design] : 0;
    if (shadow) drawShadow(car);
    const bool powered=road && car.engineOn() && !pc_scm::rules().vehicleBlackout;
    const bool reverse=powered && car.speed<-.4f;
    const bool brake=powered && car.brakeLights && !reverse;
    if (!low && lit) projectLights(car);
    if (!low && (lit || brake || reverse)) rearPool(car,brake,reverse);
    paint=car.paint;
    primaryIndex=car.primaryColor; secondaryIndex=car.secondaryColor;
    glPushMatrix();
    glTranslatef(car.x,car.z,-car.y);
    glRotatef(car.heading*57.29578f,0,1,0);
    glRotatef(-90,1,0,0);
    glRotatef(car.pitch*57.29578f,1,0,0);
    glRotatef(car.roll*57.29578f,0,1,0);
#ifndef __3DS__
    // Cut out the transparent parts of opaque decals such as door handles.
    // PICA already applies this test to non-blended materials.
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER,.35f);
#endif
    for (int i=0;road && !low && i<4;i++) {
        glPushMatrix();
        glTranslatef(0,0,car.travel[i]);
        applyFrame(dummies[i],car);
        const float angle=car.wheelAngle(model.handling.handling_flags,i<2);
        if (angle) glRotatef(angle*57.29578f,0,0,1);
        // DFF order FL,FR,RL,RR differs from eCarWheel FL,RL,FR,RR.
        static constexpr unsigned bits[]={1,4,2,8};
        if (car.burst&bits[i]) {
            float diameter=i<2 ? model.ide.wheel_front : model.ide.wheel_rear;
            glTranslatef(0,0,-.18f*diameter);
            glScalef(1.14f,1,.64f);
        }
        glRotatef(-((car.occupied || car.remoteDriver) ? car.wheelSpin[i] : car.spin)*57.29578f,1,0,0);
        if (!(i&1)) glScalef(-1,1,1);
        int rim=car.mods.fitted[12];
        if (rim && rim<195 && partsByID[rim].radius>.05f) {
            float size=i<2 || model.ide.wheel_rear<=.1 ? model.ide.wheel_front : model.ide.wheel_rear;
            float scale=size/(2*partsByID[rim].radius);
            glScalef(scale,scale,scale);
            drawPart(rim,light,false,false);
        } else {
            float scale=wheelScale[i/2];
            glScalef(scale,scale,scale);
            geometry(mesh.geometries[wheel],light,false);
        }
        glPopMatrix();
    }
    for (int pass=0;pass<2;pass++) {
        if (pass) {
#ifndef __3DS__
            glDisable(GL_ALPHA_TEST);
#endif
            bool local=car.stage!=Stage::Free && car.stage!=Stage::Approach && car.stage!=Stage::JumpOut;
            if (local) {
                float at[3];
                doorPoint(car,at);
                glPushMatrix();
                glTranslatef(at[0],at[1],at[2]);
                pc_actor_draw(light);
                glPopMatrix();
            }
            if (!low && online) {
                if (seated || car.occupied) mp_game::seats(int(slot),model.seat,light);
            }
            else if (!low && !local && car.stage!=Stage::JumpOut && car.occupied && !pc_scm::remoteCar() && model.visibleSeat(car.doorSeat)) {
                float at[3];
                seatPoint(model,car.doorSeat,at);
                if (car.shuffleTicks) at[0]*=car.shuffleTicks/18.f-1;
                glPushMatrix();
                glTranslatef(at[0],at[1],at[2]);
                if (model.vanRear(car.doorSeat)) glRotatef(model.seatYaw(car.doorSeat),0,0,1);
                pc_actor_draw(light);
                glPopMatrix();
            }
            if (!low && !mp_playing() && car.traffic && car.health) {
                const auto& seat=model.seat;
                glPushMatrix();
                glTranslatef(seat[0],seat[1],seat[2]);
                if (hypotf(car.x-player::g.x,car.y-player::g.y)>22 ||
                         !pc_ped::drawDriver(int(&car-cars),light)) driver();
                glPopMatrix();
            }
            if (!low && !mp_playing()) pc_ped::drawPassengers(int(&car-cars)+1,light);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        }
        const unsigned replaced=low ? 0 : drawUpgrades(car,light,pass!=0);
        const unsigned first=low ? unsigned(lodAtomic) : 0;
        const unsigned end=low ? first+1 : mesh.atomic_count;
        for (unsigned i=first;i<end;i++) {
            const auto& a=mesh.atomics[i];
            if (parts[a.frame].bit&replaced) continue;
            if (int(a.geometry)==wheel) continue;
            glPushMatrix();
            if (applyFrame(a.frame,car,0,low,pass!=0)) geometry(mesh.geometries[a.geometry],light,pass!=0);
            glPopMatrix();
        }
    }
    glDisable(GL_TEXTURE_2D);
    if (!low) drawMarks(car);
    const bool emergency=car.signal() && !pc_scm::rules().vehicleBlackout;
    const bool fire=burning(car);
    const bool nitro=car.boosting && (car.occupied || car.remoteDriver) && car.engineOn() && car.mods.fitted[8] && exhaust[1];
    const bool smoke=!low && !fire && road && car.health>0 && car.health<600;
    if (lit || brake || reverse || emergency || fire || nitro || smoke) {
        // Camera-facing, soft-edged puffs. Use eye-space offsets so the
        // flames stay upright as the vehicle pitches and rolls.
        GLfloat m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX,m);
        glPushMatrix();
        glLoadIdentity();
        auto puff=[&](float x,float y,float z,float r,float h,float red,float green,float blue,float alpha) {
            float u=m[0]*x+m[4]*y+m[8]*z+m[12];
            float v=m[1]*x+m[5]*y+m[9]*z+m[13];
            float w=m[2]*x+m[6]*y+m[10]*z+m[14];
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(red,green,blue,alpha);
            glVertex3f(u,v,w);
            glColor4f(red,green,blue,0);
            for (int j=0;j<=10;j++) glVertex3f(u+r*cosf(j*.628319f),v+h*sinf(j*.628319f),w);
            glEnd();
        };
        if (nitro) {
            for (int side:{1,-1}) {
                if (side<0 && (!(model.handling.model_flags&0x2000) || fabsf(exhaust[0])<.05f)) break;
                puff(side*exhaust[0],exhaust[1]-.13f,exhaust[2],.17f,.12f,.12f,.42f,1,.85f);
                puff(side*exhaust[0],exhaust[1]-.05f,exhaust[2],.085f,.07f,.64f,.91f,1,1);
            }
        }
        if (lit || brake || reverse) for (int end=lit ? 0 : 1;end<2;end++) {
            const float* pos=model.lamps[end];
            if (!pos[1]) continue;
            for (int side:{-1,1}) {
                if (side>0 && fabsf(pos[0])<.05f) continue;
                if (car.brokenLights & (end ? 64 : side<0 ? 1 : 4)) continue;
                const float x=side*fabsf(pos[0]),y=pos[1]+(end ? -.05f : .05f);
                if (end && reverse) {
                    puff(x*.82f,y,pos[2],.16f,.09f,1,1,.91f,1);
                    if (!lit) continue;
                }
                if (end && brake) puff(x,y,pos[2],.31f,.18f,1,.04f,.01f,.88f);
                puff(x,y,pos[2],.20f,.115f,1,end ? .08f : .95f,end ? .04f : .72f,.65f);
                puff(x,y,pos[2],.115f,.065f,1,end ? .16f : 1.f,end ? .08f : .9f,1);
            }
        }
        // Server-enabled sirens on civilian models have no roof light bar.
        if (emergency && (!mp_playing() || emergencyVehicle(model.ide.id))) {
            const bool red=flashPhase();
            puff(red ? -.38f : .38f,0,model.roofZ+.04f,.28f,.16f,red ? 1.f : .12f,.2f,red ? .06f : 1.f,1);
        }
        if (smoke) {
            float strength=fminf(1,(600-car.health)/350.f);
            float shade=.78f-.6f*strength;
            for (int i=0;i<7;i++) {
                float f=fmodf(effectTime()*.85f+i/7.f,1.f);
                puff(.16f*sinf(i*8.f+effectTime()),model.wheelbase*.5f-car.speed*f*.09f,.54f+1.8f*f,
                     .25f+.6f*f,.32f+.55f*f,shade,shade,shade,.62f*strength*(1-f));
            }
        }
        if (fire) {
            float t=(car.wreckTicks ? 1500-car.wreckTicks : car.burnTicks)/60.f;
            float engine=model.wheelbase*.5f;
            for (int i=0;i<10;i++) {
                float f=fmodf(t*.76f+i*.1f,1.f);
                puff(.23f*sinf(i*8.f+t*2),engine-car.speed*f*.12f,.74f+2.6f*f,
                     .58f+f,.65f+f,.13f,.12f,.11f,.52f*(1-f));
            }
            glBlendFunc(GL_SRC_ALPHA,GL_ONE);
            for (int i=0;i<28;i++) {
                float f=fmodf(t*1.8f+i*.382f,1.f);
                float x=.53f*sinf(i*5.f+t*2.f)*(1-.55f*f);
                float y=engine+.27f*cosf(i*8.f)-car.speed*f*.035f;
                puff(x,y,.45f+f*(.8f+.25f*sinf(i+t*4)),.38f-.23f*f,.46f-.18f*f,
                     1,.58f-.41f*f,.04f,.83f*(1-f*f));
            }
        }
        glPopMatrix();
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glPopMatrix();
}

void fragment(const Fragment& piece,const unsigned char* light) {
    const auto& car=piece.source;
    paint=car.paint;
    float t=piece.ticks/60.f;
    float side=(piece.bit&(LeftFront|LeftRear|WingLF|WingLR)) ? -1 :
               (piece.bit&(RightFront|RightRear|WingRF|WingRR)) ? 1 : 0;
    float front=side ? 0 : (piece.bit&(Trunk|Rear)) ? -1 : 1;
    float travel=fminf(t,.78f);
    float z=fmaxf(-model.rideHeight+.15f,2.7f*t-4.905f*t*t);
    glPushMatrix();
    glTranslatef(car.x+vx(car)*travel,car.z+z,-car.y-vy(car)*travel);
    glRotatef(car.heading*57.29578f,0,1,0);
    glRotatef(-90,1,0,0);
    float x=side*.92f,y=front*model.wheelbase*.61f;
    glTranslatef(x+side*travel*2,y+front*travel*2,0);
    glRotatef(travel*(side ? 115.f : 230.f),front,side,0);
    glTranslatef(-x,-y,0);
    for (int pass=0;pass<2;pass++) {
        if (pass) { glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA); }
        for (unsigned i=0;i<mesh.atomic_count;i++) {
            const auto& a=mesh.atomics[i];
            glPushMatrix();
            if (applyFrame(a.frame,car,piece.bit,false,pass!=0)) geometry(mesh.geometries[a.geometry],light,pass!=0);
            glPopMatrix();
        }
    }
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glPopMatrix();
}

// Intersect in atomic space only when a bullet arrives. Store the mark
// there too, so it follows the panel and disappears with a detached part.
struct RayVec {
    float x,y,z;
    RayVec operator+(RayVec b) const { return {x+b.x,y+b.y,z+b.z}; }
    RayVec operator-(RayVec b) const { return {x-b.x,y-b.y,z-b.z}; }
    RayVec cross(RayVec b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
    float dot(RayVec b) const { return x*b.x+y*b.y+z*b.z; }
    RayVec scaled(float s) const { return {x*s,y*s,z*s}; }
};
void mark(Car& car,const float* origin,const float* hit) {
    if (!parts || !car.health || (car.rules&scm::EntityRules::HideDamage)) return;
    mp::HitFrame basis({car.x,car.y,car.z,car.heading*57.29578f,0,car.pitch,car.roll});
    float pos[]={origin[0]-car.x,origin[1]-car.y,origin[2]-car.z};
    float ray[]={hit[0]-origin[0],hit[1]-origin[1],hit[2]-origin[2]};
    basis.local(pos); basis.local(ray);
    RayVec direction{ray[0],ray[1],ray[2]};
    float length=sqrtf(direction.dot(direction));
    if (!(length>.001f)) return;
    direction=direction.scaled(1/length);
    float nearest=length+.8f;
    RayVec normal{},point{};
    int frame=-1,window=-1;
    for (unsigned i=0;i<mesh.atomic_count;i++) {
        const auto& a=mesh.atomics[i];
        if (int(a.geometry)==wheel) continue;
        const auto& g=mesh.geometries[a.geometry];
        if (!g.vertices || !g.triangles) continue;
        int chain[32],hinge=-1;
        float offset[3]{};
        int n=frameChain(a.frame,car,chain,offset);
        if (!n) continue;
        bool windscreen=false,bikeWheel=false;
        RayVec o{pos[0]-offset[0],pos[1]-offset[1],pos[2]-offset[2]},d=direction;
        while (n) {
            int k=chain[--n];
            if (parts[k].bikeWheel) { bikeWheel=true; break; }
            if (parts[k].hinge>=0) hinge=parts[k].hinge;
            if (parts[k].bit&Glass) windscreen=true;
            const auto& f=mesh.frames[k];
            auto inverse=[&](RayVec v) {
                const auto* r=f.rot;
                auto dot=[&](int j) { return float(r[j]*v.x+r[j+1]*v.y+r[j+2]*v.z); };
                RayVec q{dot(0),dot(3),dot(6)};
                int h=parts[k].hinge;
                if (h<0 || !car.doors[h]) return q;
                float t=-doorDegrees(model.handling.model_flags,h)*car.doors[h]*.017453293f;
                float c=cosf(t),s=sinf(t);
                return h<2 ? RayVec{q.x,c*q.y-s*q.z,s*q.y+c*q.z} : RayVec{c*q.x-s*q.y,s*q.x+c*q.y,q.z};
            };
            o=inverse(o-RayVec{float(f.pos[0]),float(f.pos[1]),float(f.pos[2])});
            d=inverse(d);
        }
        if (bikeWheel) continue;
        auto vertex=[&](unsigned j) {
            auto* v=g.vertices+3*j;
            return RayVec{float(v[0]),float(v[1]),float(v[2])};
        };
        for (unsigned t=0;t<g.triangle_count;t++) {
            const auto* idx=g.triangles+4*t;
            if (idx[3]>=g.material_count || idx[0]>=g.vertex_count || idx[1]>=g.vertex_count || idx[2]>=g.vertex_count) continue;
            RayVec v=vertex(idx[0]),u=vertex(idx[1])-v,w=vertex(idx[2])-v;
            RayVec p=d.cross(w),s=o-v;
            float det=u.dot(p);
            if (fabsf(det)<1e-7f) continue;
            float b=s.dot(p)/det;
            if (b<0 || b>1) continue;
            RayVec q=s.cross(u);
            float c=d.dot(q)/det,dist=w.dot(q)/det;
            if (c<0 || c+b>1 || dist<0 || dist>=nearest) continue;
            const auto& mat=g.materials[idx[3]];
            bool glass=mat.rgba[3]<240 || !strcasecmp(mat.texture,"vehicleshatter128");
            int pane=windscreen ? 0 : glass && hinge>=2 ? hinge : -1;
            if (pane>=2 && ((car.openWindows|car.scars.windows)&(1u<<(pane-2)))) continue;
            nearest=dist;
            window=pane;
            frame=a.frame;
            point=o+d.scaled(dist);
            normal=u.cross(w);
            normal=normal.scaled((det>0 ? 1.f : -1.f)/sqrtf(normal.dot(normal)));
        }
    }
    if (frame<0) return;
    auto& scars=car.scars;
    if (window>=0) {
        if (window>=2) scars.windows|=1u<<(window-2);
        else if (car.damaged&Glass) car.missing|=Glass;
        else car.damaged|=Glass;
        pc_audio::event(car,aeveh::EV_WINDSCREEN);
        return;
    }
    scars.hits[scars.next]={{point.x,point.y,point.z},{normal.x,normal.y,normal.z},frame};
    scars.next=(scars.next+1)%8;
    if (scars.count<8) ++scars.count;
    scars.sparkUntil=effectTime()+.14f;
}
void drawMarks(const Car& car) {
    const auto& scars=car.scars;
    for (unsigned i=0;i<scars.count;i++) {
        const auto& h=scars.hits[i];
        if (unsigned(h.frame)>=mesh.frame_count) continue;
        glPushMatrix();
        if (applyFrame(h.frame,car)) {
            glTranslatef(h.point[0],h.point[1],h.point[2]);
            RayVec n{h.normal[0],h.normal[1],h.normal[2]};
            RayVec u=n.cross(fabsf(n.z)<.9f ? RayVec{0,0,1} : RayVec{1,0,0});
            u=u.scaled(1/sqrtf(u.dot(u)));
            RayVec v=n.cross(u);
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(.02f,.02f,.02f,1);
            glVertex3f(n.x*.008f,n.y*.008f,n.z*.008f);
            for (int j=0;j<=8;j++) {
                float a=j*.78539816f;
                RayVec edge=u.scaled(.031f*cosf(a))+v.scaled(.031f*sinf(a));
                glColor4f(.38f,.36f,.33f,1);
                glVertex3f(edge.x+n.x*.005f,edge.y+n.y*.005f,edge.z+n.z*.005f);
            }
            glEnd();
            float t=1-(scars.sparkUntil-effectTime())/.14f;
            if (i==(scars.next+7)%8 && t>=0 && t<1) {
                glBegin(GL_TRIANGLES);
                for (int j=0;j<5;j++) {
                    RayVec dir=n.scaled(.25f)-u.scaled(.22f*cosf(j*5.f))-v.scaled(.22f*sinf(j*5.f));
                    RayVec tip=dir.scaled(t+.15f),base=dir.scaled(t);
                    glColor4f(1,.75f,.2f,1-t);
                    glVertex3f(tip.x,tip.y,tip.z);
                    for (int side:{-1,1}) glVertex3f(base.x+side*u.x*.014f,base.y+side*u.y*.014f,base.z+side*u.z*.014f);
                }
                glEnd();
            }
        }
        glPopMatrix();
    }
}

void unload() {
#ifdef __3DS__
    for (unsigned i=0;i<compiled;++i) indexed[i].release();
    mem::free(indexed); indexed=nullptr; compiled=0;
#endif
    lodAtomic=-1; drawRadius=4.f;
    mem::free(parts); parts=nullptr;
    genericTextures.close(genericReader);
    for (auto& t:textures) { genericTextures.release(t.id,t.shared); t={}; }
    dff_free_model(&mesh);
    remap=0; memset(exhaust,0,sizeof exhaust);
    mesh={}; model={}; road=false; stage=loaded=textureCount=0; wheel=-1;
}
};
// Offline cars can survive a multiplayer session. Keep their slots separate.
constexpr int StreetBase=pc_police::End, StreetCount=6;
RenderModel assets[StreetBase+StreetCount];
constexpr int civilianIDs[]={
    400,404,405,410,412,418,419,421,422,429,434,436,438,439,445,458,
    466,467,474,475,477,478,479,480,489,491,496,500,505,506,507,516,
    517,518,526,527,529,533,534,535,536,540,542,543,545,546,547,549,
    550,551,554,555,558,559,560,561,562,565,566,567,575,576,579,580,
    585,587,589,600,602,603
};
constexpr int FleetSize=sizeof civilianIDs/sizeof *civilianIDs;
struct StreetPool {
    struct Slot { int id; bool ready,used; } slots[StreetCount];
    int order[FleetSize],cursor;
    bool failed[FleetSize];
    void shuffle() {
        unsigned seed=unsigned(time(nullptr));
        for (int i=0;i<FleetSize;++i) {
            seed=1664525u*seed+1013904223u;
            int j=int((seed>>8)%unsigned(i+1));
            order[i]=order[j];
            order[j]=i;
        }
    }
} street;
int unitState[pc_police::End-pc_police::Bike];
int requests[Capacity],states[Capacity];
uint8_t modelSlots[212],idle[Capacity];
int loading;
bool surfacesLoaded;
struct Surface { float dry,wet; int skid,group; };
Surface surfaces[256];
float bodyFrictionByGroup[6][6]={
    {.25f,.25f,.25f,.25f,.25f,.25f}, {.25f,.25f,.25f,.25f,.25f,.25f},
    {.25f,.25f,.25f,.25f,.25f,.25f}, {.25f,.25f,.25f,.25f,.25f,.25f},
    {.25f,.25f,.25f,.25f,.25f,.25f}, {.25f,.25f,.25f,.25f,.25f,.25f}
};

// CSurfaceInfos. Keep tyre grip and the car-body (HARD) material ratios.
void loadSurfaces(original_world& world) {
    for (auto& s:surfaces) s={4.5f,0,0,2};
    for (auto& row:bodyFrictionByGroup) for (float& friction:row) friction=.25f;
    uint8_t *limits=nullptr,*info=nullptr;
    size_t nl=0,ni=0,count=0;
    vehparse_surface* entries=nullptr;
    double adhesion[36];
    if (gamefiles_read_file(&world.files,"data/surface.dat",&limits,&nl) &&
        gamefiles_read_file(&world.files,"data/surfinfo.dat",&info,&ni) &&
        vehparse_surfaces((char*)limits,nl,(char*)info,ni,adhesion,&entries,&count)) {
        // Body spheres do not retain individual COL material IDs. Use CAR
        // (HARD) as the first material and the world contact's actual group.
        // Normalize to HARD/HARD to preserve the existing solver's impulse scale.
        constexpr unsigned hard=1;
        const double baseline=adhesion[hard*6+hard];
        if (baseline>0 && std::isfinite(baseline)) {
            for (unsigned first=0;first<6;++first) for (unsigned second=0;second<6;++second) {
                const double value=adhesion[first*6+second];
                if (value>=0 && std::isfinite(value))
                    bodyFrictionByGroup[first][second]=float(fmin(.8,.25*value/baseline));
            }
        }
        for (size_t i=0;i<count && i<256;i++) {
            const auto& e=entries[i];
            if (unsigned(e.group)<6 && adhesion[e.group]>0)
                surfaces[i]={float(adhesion[e.group]),e.wet*.01f,e.skid,e.group};
        }
    }
    free(entries);
    free(limits);
    free(info);
}
}

void bulletMark(Car& c,const float* origin,const float* hit) {
    assets[c.type].mark(c,origin,hit);
}

bool upgradeReady(int part) {
    if (!scm::partName(part)) return false;
    if (scm::partSlot(part)==9 || scm::partSlot(part)==10) return true;
    return partsByID[part].mesh.atomic_count!=0;
}
bool paintReady(int model,int job) {
    const auto* r=remapFor(model,job);
    return r && r->texture;
}
void streamTuning(original_world& world) {
    auto request=[](int part) {
        const int slot=scm::partSlot(part);
        if (slot<0 || slot==9 || slot==10) return;
        partsByID[part].keep=120;
        if (int pair=scm::pairedPart(part)) partsByID[pair].keep=120;
    };
    const auto* requested=pc_scm::runtime().requestedMods();
    for (int byte=0;byte<25;byte++)
        for (unsigned mask=requested[byte];mask;mask&=mask-1)
            request(1+8*byte+__builtin_ctz(mask));
    for (auto& r:remaps) r.wanted=false;
    const Model* pending=nullptr;
    int job=-1;
    for (const auto& c:cars) if (c.exists) {
        for (int part:c.mods.fitted) if (part) request(part);
        if (c.paintjob<0) continue;
        const auto& m=modelFor(c.type);
        if (c.paintjob>=scm::paintCount(m.ide.id)) continue;
        if (auto* r=remapFor(m.ide.id,c.paintjob)) r->wanted=true;
        else if (!pending || c.occupied) { pending=&m; job=c.paintjob; }
    }
    for (auto& r:remaps) if (r.model && !r.wanted) r.release();
    if (pending) for (auto& r:remaps) if (!r.model) { r.load(world,*pending,job); return; }
    bool loaded=false;
    for (int id=1;id<=194;id++) {
        auto& part=partsByID[id];
        if (!part.keep) continue;
        if (!--part.keep) part.release();
        else if (!loaded && !part.attempted) { part.load(world,id); loaded=true; }
    }
}
int skidSurface(uint8_t surface) { return surfaces[surface].skid; }
bool looseBikeSurface(uint8_t surface) {
    const int group=surfaces[surface].group;
    return group==3 || group==4;
}
bool sandSurface(uint8_t surface) { return surfaces[surface].group==4; }

float bodyFriction(uint8_t surface) {
    return bodyFrictionByGroup[surfaces[surface].group][1];
}
float bodyFriction(uint8_t first,uint8_t second) {
    return bodyFrictionByGroup[surfaces[first].group][surfaces[second].group];
}

float tyreGrip(uint8_t surface,float wet,unsigned flags) {
    const auto& s=surfaces[surface];
    const float ability=vehicle_environment::offroadPercent(s.group,flags)*.01f;
    return fmaxf(.1f,s.dry*(1+s.wet*wet))*ability;
}

// CAutomobile::DoBurstAndSoftGroundRatios. Express line compression in metres.
float sandSink(uint8_t surface,float radius,float speed,float wet,unsigned flags) {
    if (surfaces[surface].group!=4) return 0;
    const float depth=flags&0x200000 ? .15f : flags&0x100000 ? .2f : .3f;
    return radius*depth*fmaxf(.4f,1-.7f*(fabsf(speed)/15+wet));
}

const uint8_t* previewPaint(int index) {
    return unsigned(index)<unsigned(colorCount) ? palette[index] : nullptr;
}

const Model& modelFor(int type) {
    return (assets[type].road || assets[type].model.specialized() || assets[type].model.train()) ? assets[type].model : assets[0].model;
}

int trafficModelType(int id) {
    for (int i=0;i<StreetCount;++i)
        if (street.slots[i].ready && street.slots[i].id==id) return StreetBase+i;
    return -1;
}

void streamTraffic(original_world& world,bool lowEnd) {
    const auto& policy=pc_scm::rules();
    // Explicit SCM requests reuse the dynamic vehicle slots offline. Keep
    // live cars and detached panels pinned after their script releases them.
    int ids[PC_SCRIPT_MODELS];
    unsigned count=pc_script_models(ids);
    int models[Capacity]{},n=0;
    auto pin=[&](int type) {
        if (type<ModelCount || type>=ModelCount+Capacity) return;
        int id=assets[type].model.ide.id;
        for (int j=0;j<n;++j) if (models[j]==id) return;
        if (n<Capacity) models[n++]=id;
    };
    bool busy[StreetCount]{};
    if (count) {
        for (const auto& c:cars) if (c.exists) pin(c.type);
        for (const auto& p:pieces) if (p.bit) pin(p.source.type);
        for (unsigned i=0;i<count;++i) {
            int id=ids[i];
            if (id<400 || id>611) continue;
            int type=trafficModelType(id);
            if (type>=StreetBase) busy[type-StreetBase]=true;
            else if (n<Capacity) models[n++]=id;
        }
        if (n) streamOnline(world,models,-1);
    }
    if (!policy.streaming) return;
    const int limit=policy.carRate && policy.carDensity>0 ? (lowEnd ? 3 : StreetCount) : 0;
    for (const auto& c:cars) if (c.exists && c.type>=StreetBase) busy[c.type-StreetBase]=true;
    for (const auto& p:pieces) if (p.bit && p.source.type>=StreetBase) busy[p.source.type-StreetBase]=true;
    for (int i=0;i<StreetCount;++i) {
        auto& s=street.slots[i];
        auto& asset=assets[StreetBase+i];
        if (busy[i]) { s.used=true; continue; }
        if (s.id && (s.used || i>=limit || policy.traffic.blocked(s.id))) {
            asset.unload();
            s={};
        }
    }
    // Advance at most one loader stage per frame, even after a teleport.
    for (int i=0;i<limit;++i) {
        auto& s=street.slots[i];
        if (s.ready) continue;
        if (!s.id) {
            for (int n=0;n<FleetSize;++n) {
                int index=street.order[street.cursor];
                street.cursor=(street.cursor+1)%FleetSize;
                int id=civilianIDs[index];
                if (street.failed[index] || policy.traffic.blocked(id)) continue;
                bool reserved=false;
                for (const auto& slot:street.slots) if (slot.id==id) reserved=true;
                if (reserved) continue;
                s.id=id;
                break;
            }
            if (!s.id) return;
        }
        auto& asset=assets[StreetBase+i];
        int result=asset.load(world,s.id);
        if (result<0 || (result>0 && !asset.road)) {
            for (int k=0;k<FleetSize;++k) if (civilianIDs[k]==s.id) street.failed[k]=true;
            asset.unload();
            s={};
        } else s.ready=result>0;
        return;
    }
}

void loadedTraffic(scm::LoadedCarChoices& choices) {
    static_assert(pc_police::Cruiser+StreetCount<=scm::LoadedCarChoices::Capacity);
    auto add=[&](int type) {
        const auto& asset=assets[type];
        const auto& ide=asset.model.ide;
        if (asset.road) choices.add(ide.id,ide.car_class,ide.frequency,false);
    };
    for (int i=0;i<pc_police::Cruiser;++i) add(i);
    for (int i=0;i<StreetCount;++i) if (street.slots[i].ready) add(StreetBase+i);
}

int chooseTrafficType(unsigned roll) {
    int choices[pc_police::Cruiser+StreetCount],count=0,best=Capacity+1;
    auto consider=[&](int type) {
        const auto& asset=assets[type];
        if (!asset.road || pc_scm::rules().traffic.blocked(asset.model.ide.id)) return;
        int copies=0;
        for (const auto& c:cars) if (c.exists && c.type==type) ++copies;
        if (copies<best) { count=0; best=copies; }
        if (copies==best) choices[count++]=type;
    };
    for (int i=0;i<pc_police::Cruiser;++i) consider(i);
    for (int i=0;i<StreetCount;++i) if (street.slots[i].ready) consider(StreetBase+i);
    return count ? choices[roll%count] : -1;
}

// Keep at most two completed models warm across brief stream-outs.
// A live request can reclaim either slot immediately, even before expiry.
static void evictOnline(int j) {
    for (auto& p:pieces) if (p.source.type==ModelCount+j) p={};
    if (onlineDictionary.owner==requests[j]) onlineDictionary.clear();
    modelSlots[requests[j]-400]=0;
    assets[ModelCount+j].unload();
    requests[j]=states[j]=idle[j]=0;
}
void clearOnlineModels() {
    for (int j=0;j<Capacity;j++) if (requests[j]) evictOnline(j);
    onlineDictionary.clear();
    for (auto& p:pieces) if (p.source.type>=ModelCount) p={};
}
VehicleTextureStats vehicleTextureStats() {
    VehicleTextureStats result{};
    result.readers=genericTextures.readers;
    for (const auto& e:genericTextures.entries) if (e.id) {
        ++result.unique;
        result.references+=e.references;
    }
    return result;
}
int onlineType(int id) {
    for (int j=0;j<ModelCount;j++) if (assets[j].model.ide.id==id) return j;
    int j=id>=400 && id<=611 ? int(modelSlots[id-400])-1 : -1;
    return j>=0 && states[j]>0 ? ModelCount+j : 0;
}
void streamOnline(original_world& world,const int (&models)[Capacity],int priority) {
    bool wanted[212]{};
    for (int id:models) if (id>=400 && id<=611) wanted[id-400]=true;
    int spare=-1,oldest=-1,warm=0;
    for (int j=0;j<Capacity;j++) {
        if (requests[j]) {
            if (wanted[requests[j]-400]) idle[j]=0;
            else if (states[j]<=0 || ++idle[j]>60 || warm>=2) evictOnline(j);
            else {
                ++warm;
                if (oldest<0 || idle[j]>idle[oldest]) oldest=j;
            }
        }
        if (!requests[j]) spare=j;
    }
    for (int k=-1;k<Capacity;k++) {
        int i=k<0 ? priority : k;
        if (i<0 || i>=Capacity) continue;
        int id=models[i];
        if (id<400 || id>611 || !wanted[id-400]) continue;
        wanted[id-400]=false;
        int slot=int(modelSlots[id-400])-1;
        if (slot>=0 && states[slot]!=0) continue;
        if (slot<0) {
            if (assets[onlineType(id)].model.ide.id==id) continue;
            slot=spare>=0 ? spare : oldest;
            if (slot<0) continue;
            if (requests[slot]) evictOnline(slot);
            requests[slot]=id;
            modelSlots[id-400]=uint8_t(slot+1);
        }
        auto& asset=assets[ModelCount+slot];
        states[slot]=asset.load(world,id,true);
        if (states[slot]<0) {
            fprintf(stderr,"Unable to load online vehicle model %d\n",id);
            asset.unload();
        }
        break;
    }
}

int load(original_world& world) {
    constexpr int ids[ModelCount]={Greenwood,426,401,pc_police::Vehicle};
    if (!surfacesLoaded) {
        street.shuffle();
        loadSurfaces(world);
        colorCount=0;
        uint8_t* data=nullptr;
        size_t size=0;
        if (gamefiles_read_file(&world.files,"data/carcols.dat",&data,&size)) {
            for (size_t pos=0;pos<size && colorCount<256;) {
                char line[96]{};
                size_t start=pos;
                while (pos<size && data[pos]!='\n') ++pos;
                if (pos-start<sizeof line) memcpy(line,data+start,pos-start);
                ++pos;
                if (!strncmp(line,"end",3)) break;
                unsigned r,g,b;
                if (sscanf(line,"%u , %u , %u",&r,&g,&b)==3) {
                    auto& rgb=palette[colorCount++];
                    rgb[0]=r; rgb[1]=g; rgb[2]=b;
                }
            }
            free(data);
        }
        surfacesLoaded=true;
        return 0;
    }
    if (loading==ModelCount) return loadRoads(world) ? 1 : 0;
    int result=assets[loading].load(world,ids[loading]);
    if (result>0 && !assets[loading].road) result=-1;
    if (result<0) {
        if (!loading) return -1;
        assets[loading].unload();
    }
    if (result) ++loading;
    return 0;
}

void detachPart(const Car& car,unsigned bit) {
    auto& piece=pieces[nextPiece++%12];
    piece={car,bit,0};
}

void stepDebris() {
    for (auto& piece:pieces) if (piece.bit && ++piece.ticks>=150) piece={};
}

void draw(const unsigned char light[3]) {
    pc_visibility::vehicles={};
    finish.begin();
    for (const auto& car:cars) if (car.exists && car.inArea(world::area())) assets[car.type].draw(car,light);
    for (const auto& piece:pieces) if (piece.bit) assets[piece.source.type].fragment(piece,light);
    tyres::draw();
}

void unload() {
    clearOnlineModels();
    plates.clear();
    for (auto& r:remaps) r.release();
    for (auto& p:partsByID) p.release();
    for (auto& piece:pieces) piece={};
    for (auto& asset:assets) asset.unload();
    memset(unitState,0,sizeof unitState);
    loading=0;
    street={};
    surfacesLoaded=false;
    clearRoads();
}
}

namespace pc_police {
bool available(int type) {
    return type>=Bike && type<End && pc_car::unitState[type-Bike]>0 &&
           !pc_scm::rules().traffic.blocked(vehicles[type-Bike]);
}

// One existing DFF/TXD loader stage per frame. Keep models pinned while
// any spawned, parked or stolen vehicle still references that slot.
void stream(original_world& world) {
    using namespace pc_car;
    if (!pc_scm::rules().streaming) return;
    int stars=wanted() ? player::g.wantedLevel : 0;
    bool loaded=false;
    for (int type=Bike;type<End;++type) {
        int id=vehicles[type-Bike];
        auto& state=unitState[type-Bike];
        auto& asset=assets[type];
        bool need=type==Bike ? stars && stars<3 && bikeShift() :
            type==Enforcer ? stars==4 : type==Rancher ? stars==5 :
            type==Heli ? pc_scm::rules().pursuitHeli(stars) : stars==6;
        if (!need || pc_scm::rules().traffic.blocked(id)) {
            if (!state && !asset.stage) continue;
            bool used=false;
            for (auto& c:cars) if (c.exists && c.type==type) used=true;
            if (!used) {
                for (auto& part:pieces) if (part.source.type==type) part={};
                asset.unload();
                state=0;
            }
            continue;
        }
        if (loaded || state) continue;
        loaded=true;
        state=asset.load(world,id);
        if (state>0 && !asset.road && !asset.model.specialized()) state=-1;
        if (state<0) {
            fprintf(stderr,"Police vehicle %d unavailable\n",id);
            asset.unload();
        }
    }
}
}
