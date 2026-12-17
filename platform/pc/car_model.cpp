#include "platform/pc/police.h"
#include "platform/pc/car.h"
#include "platform/pc/tyre_effects.h"
#include "platform/pc/pedestrians.h"
#include "game/player.h"
#include "mem/mem.h"
extern "C" {
#include "tools/portable/txd.h"
}
#include <GL/gl.h>
#include <math.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace pc_car {
namespace {
struct Part {
    unsigned bit;
    int hinge;
    bool intact,damaged,lod;
};
struct Fragment {
    Car source;
    unsigned bit,ticks;
};
Fragment pieces[12]{};
unsigned nextPiece;

struct RenderModel {
Model model{};
int paint;
dff_model mesh;
int stage,wheel=-1;
float wheelScale[2];
int dummies[4];
Part* parts=nullptr;
struct Texture { char name[128]; GLuint id; };
Texture textures[48];
unsigned textureCount,loaded;
uint8_t* generic;
size_t genericSize;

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
    free(entries);
    free(data);
    auto& h=model.handling;
    // cTransmission::InitGearRatios. The parser stores speed per 50 Hz tick
    // and acceleration per driven wheel. Convert once to metres and seconds.
    int n=h.gears=h.gears<1 ? 1 : h.gears>6 ? 6 : h.gears;
    const float top=h.max_vel*50,half=top/(2*n);
    const float factor=h.handling_flags&1 ? 5 : h.handling_flags&2 ? 4 : 3;
    const float base=h.engine_accel*2500*.4;
    model.gears[0]={float(h.max_reverse*50),-.5f,base*(n>1 ? 4.5f : 1.f)};
    float prev=0,down=-.5f;
    for (int i=1;i<=n;i++) {
        float end=half+(top-half)*i/n;
        float ratio=n>1 ? float(n-i)/(n-1) : 0;
        model.gears[i]={down,i==n ? top : prev+.6667f*(end-prev),base*(1+factor*ratio*ratio)};
        down=prev+.42f*(end-prev);
        prev=end;
    }
    return h.mass>0 && h.turn_mass>0 && top>0 && h.max_flat>0 && h.engine_accel>0 && h.brake_decel>0 &&
           h.steering_lock>0 && model.ide.wheel_front>.1;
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
    for (unsigned i=0;i<model.body.count;i++) {
        const auto& sphere=model.body.spheres[i];
        model.roofZ=fmaxf(model.roofZ,sphere.z+sphere.r);
    }
    const char* names[]={"wheel_lf_dummy","wheel_rf_dummy","wheel_lb_dummy","wheel_rb_dummy"};
    parts=(Part*)mem::alloc(sizeof(Part)*mesh.frame_count,mem::TAG_WORLD);
    if (!parts) return false;
    for (int& id:dummies) id=-1;
    for (unsigned i=0;i<mesh.frame_count;i++) {
        const auto& f=mesh.frames[i];
        if (f.parent>=int(i)) return false;
        // CVehicleModelInfo component names. Classify once, not per draw pass.
        static constexpr const char* namesByPart[]={
            "bonnet_","boot_","door_lf_","door_rf_","door_lr_","door_rr_",
            "wing_lf_","wing_rf_","wing_lr_","wing_rr_","windscreen_","bump_front_","bump_rear_"
        };
        auto& part=parts[i];
        part={0,-1,strstr(f.name,"_ok")!=nullptr,strstr(f.name,"_dam")!=nullptr,strstr(f.name,"_vlo")!=nullptr};
        for (int k=0;k<13;k++) if (!strncmp(f.name,namesByPart[k],strlen(namesByPart[k]))) {
            part.bit=k<6 ? Doors[k] : Panels[k-6];
            if (k<6 && strstr(f.name,"_dummy")) part.hinge=k;
            break;
        }
        if (!strcmp(f.name,"ped_frontseat")) {
            auto& seat=model.seat;
            seat[0]=-fabs(f.pos[0]); seat[1]=f.pos[1]; seat[2]=f.pos[2];
        }
        for (int j=0;j<4;j++) if (!strcmp(f.name,names[j])) dummies[j]=i;
    }
    for (int id:dummies) if (id<0) return false;
    for (int i=0;i<4;i++) {
        const auto& pos=mesh.frames[dummies[i]].pos;
        model.wheel[i][0]=pos[0];
        model.wheel[i][1]=pos[1];
        model.wheel[i][2]=pos[2];
    }
    // CAutomobile::SetupSuspensionLines / CalculateHeightAboveRoad.
    const auto& spring=model.handling.suspension;
    if (!(spring[0]>.25 && spring[3]>spring[4])) return false;
    const float rest=spring[4]+(spring[3]-spring[4])*.25/spring[0];
    model.rideHeight=model.ide.wheel_front*.5f-model.wheel[0][2]-rest;
    model.wheelbase=mesh.frames[dummies[0]].pos[1]-mesh.frames[dummies[2]].pos[1];
    for (unsigned i=0;i<mesh.atomic_count;i++) {
        const auto& a=mesh.atomics[i];
        if (a.frame>=mesh.frame_count || a.geometry>=mesh.geometry_count) return false;
        if (!strcmp(mesh.frames[a.frame].name,"wheel")) wheel=a.geometry;
        const auto& g=mesh.geometries[a.geometry];
        for (unsigned j=0;j<g.material_count;j++) {
            const char* name=g.materials[j].texture;
            if (!*name) continue;
            unsigned k=0;
            while (k<textureCount && strcmp(textures[k].name,name)) ++k;
            if (k==textureCount && k<48) memcpy(textures[textureCount++].name,name,128);
        }
    }
    gamefiles_read_file(&world.files,"models/generic/vehicle.txd",&generic,&genericSize);
    if (model.wheelbase<=1 || wheel<0) return false;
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

void loadTexture(original_world& world,Texture& t) {
    uint8_t* pixels=nullptr;
    uint16_t w=0,h=0;
    if (!original_world_load_texture(&world,model.ide.txd,t.name,&pixels,&w,&h)) {
        txd_texture entry{};
        for (size_t i=0;generic && txd_get(generic,genericSize,i,&entry);i++)
            if (!strcasecmp(entry.name,t.name)) {
                txd_decode(&entry,0,&pixels,&w,&h);
                break;
            }
    }
    if (!pixels) return;
    glGenTextures(1,&t.id);
    glBindTexture(GL_TEXTURE_2D,t.id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    free(pixels);
}

void geometry(const dff_geometry& g,const unsigned char* light,bool glass) {
    if (!g.vertices || !g.triangles) return;
    for (unsigned m=0;m<g.material_count;m++) {
        const auto& mat=g.materials[m];
        const auto* c=mat.rgba;
        // The cracked windscreen stores coverage in its texture, even
        // when the material itself is nearly opaque.
        if ((c[3]<240 || !strcasecmp(mat.texture,"vehicleshatter128"))!=glass) continue;
        GLuint id=0;
        if (g.uvs && *mat.texture)
            for (unsigned k=0;k<textureCount;k++)
                if (!strcmp(textures[k].name,mat.texture)) { id=textures[k].id; break; }
        if (id) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,id); }
        else glDisable(GL_TEXTURE_2D);
        // CVehicleModelInfo primary and secondary paint placeholders.
        static const unsigned char primary[][3]={{46,109,78},{150,49,38},{195,182,141},{52,83,133},{90,95,102},{15,17,19}},secondary[]={201,208,185};
        const auto* rgb=c[0]==60 && c[1]==255 && !c[2] ? primary[paint] :
                        c[0]==255 && !c[1] && c[2]==175 ? secondary : c;
        glColor4ub(rgb[0]*light[0]/255,rgb[1]*light[1]/255,rgb[2]*light[2]/255,c[3]);
        glBegin(GL_TRIANGLES);
        for (unsigned t=0;t<g.triangle_count;t++) {
            const auto* idx=g.triangles+4*t;
            if (idx[3]!=m || idx[0]>=g.vertex_count || idx[1]>=g.vertex_count || idx[2]>=g.vertex_count) continue;
            for (int j=0;j<3;j++) {
                if (id) glTexCoord2dv(g.uvs+2*idx[j]);
                const auto* v=g.vertices+3*idx[j];
                if (g.normals) {
                    const double* n=g.normals+3*idx[j];
                    float shade=.78f+.18f*n[2]-.1f*n[0]+.08f*n[1];
                    glColor4f(rgb[0]*light[0]*shade/65025.f,rgb[1]*light[1]*shade/65025.f,
                              rgb[2]*light[2]*shade/65025.f,c[3]/255.f);
                }
                glVertex3dv(v);
            }
        }
        glEnd();
    }
}

bool applyFrame(int index,const Car& car,unsigned isolated=0) {
    int chain[32],n=0;
    bool matched=!isolated;
    unsigned component=0;
    for (int i=index;i>=0;i=mesh.frames[i].parent) {
        const auto& part=parts[i];
        if (n==32 || part.lod || (part.bit&car.missing)) return false;
        if (part.bit==isolated) matched=true;
        if (!component && part.bit) component=part.bit;
        if (part.damaged ? !(part.bit&car.damaged) : part.intact && (part.bit&car.damaged)) return false;
        chain[n++]=i;
    }
    if (!matched) return false;
    if (!isolated && component && car.dent(component)) {
        // Body-space offset once per atomic, before the hinge transforms.
        const float d=car.dent(component)*.01f;
        if (component&(Front|Rear)) glTranslatef(0,component==Front ? -d : d,0);
        else if (component&(Hood|Trunk)) glTranslatef(0,component==Hood ? -d : d,d*.5f);
        else if (component&(LeftFront|LeftRear|RightFront|RightRear))
            glTranslatef(component&(LeftFront|LeftRear) ? d : -d,0,0);
    }
    while (n) {
        int frame=chain[--n];
        const auto& f=mesh.frames[frame];
        const auto* r=f.rot;
        const GLdouble m[]={r[0],r[1],r[2],0,r[3],r[4],r[5],0,r[6],r[7],r[8],0,
                            f.pos[0],f.pos[1],f.pos[2],1};
        glMultMatrixd(m);
        int hinge=parts[frame].hinge;
        if (hinge>=0 && car.doors[hinge]>0) {
            float ratio=car.doors[hinge];
            if (hinge<2) glRotatef((hinge ? -65.f : 58.f)*ratio,1,0,0);
            else glRotatef((hinge&1 ? 69.f : -69.f)*ratio,0,0,1);
        }
    }
    return true;
}

int load(original_world& world,int id) {
    if (stage==0) { if (!readDefinitions(world,id)) return -1; ++stage; return 0; }
    if (stage==1) { if (!readModel(world)) return -1; ++stage; return 0; }
    if (loaded<textureCount) { loadTexture(world,textures[loaded++]); return 0; }
    free(generic); generic=nullptr;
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

void draw(const Car& car,const unsigned char light[3]) {
    paint=car.paint;
    glPushMatrix();
    glTranslatef(car.x,car.z,-car.y);
    glRotatef(car.heading*57.29578f,0,1,0);
    glRotatef(-90,1,0,0);
    glRotatef(car.pitch*57.29578f,1,0,0);
    glRotatef(car.roll*57.29578f,0,1,0);
    if (car.contacts || (car.traffic && !car.coast && !car.vertical)) {
        // A soft footprint follows the plane fitted to the four wheel contacts.
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glBegin(GL_TRIANGLE_FAN);
        glColor4f(0,0,0,.68f);
        glVertex3f(0,0,.035f-model.rideHeight);
        glColor4f(0,0,0,0);
        for (int i=0;i<=24;i++) {
            float angle=i*(6.2831853f/24);
            glVertex3f(1.75f*cosf(angle),3.65f*sinf(angle),.035f-model.rideHeight);
        }
        glEnd();
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
    }
    for (int i=0;i<4;i++) {
        glPushMatrix();
        glTranslatef(0,0,car.travel[i]);
        applyFrame(dummies[i],car);
        if (i<2) glRotatef(car.steer*57.29578f,0,0,1);
        // DFF order FL,FR,RL,RR differs from eCarWheel FL,RL,FR,RR.
        static constexpr unsigned bits[]={1,4,2,8};
        if (car.burst&bits[i]) {
            float diameter=i<2 ? model.ide.wheel_front : model.ide.wheel_rear;
            glTranslatef(0,0,-.14f*diameter);
            glScalef(1.08f,1,.72f);
        }
        glRotatef(-(car.occupied ? car.wheelSpin[i] : car.spin)*57.29578f,1,0,0);
        if (!(i&1)) glScalef(-1,1,1);
        float scale=wheelScale[i/2];
        glScalef(scale,scale,scale);
        geometry(mesh.geometries[wheel],light,false);
        glPopMatrix();
    }
    for (int pass=0;pass<2;pass++) {
        if (pass) {
            bool local=car.stage!=Stage::Free && car.stage!=Stage::Approach;
            if (local) {
                float at[3];
                doorPoint(car,at);
                glPushMatrix();
                glTranslatef(at[0],at[1],at[2]);
                pc_actor_draw(light);
                glPopMatrix();
            }
            if ((!local && car.occupied) || car.traffic) {
                const auto& seat=model.seat;
                glPushMatrix();
                glTranslatef(seat[0],seat[1],seat[2]);
                if (car.occupied) pc_actor_draw(light);
                else if (hypotf(car.x-player::g.x,car.y-player::g.y)>22 ||
                         !pc_ped::drawDriver(int(&car-cars),light)) driver();
                glPopMatrix();
            }
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        }
        for (unsigned i=0;i<mesh.atomic_count;i++) {
            const auto& a=mesh.atomics[i];
            if (int(a.geometry)==wheel) continue;
            glPushMatrix();
            if (applyFrame(a.frame,car)) geometry(mesh.geometries[a.geometry],light,pass!=0);
            glPopMatrix();
        }
    }
    glDisable(GL_TEXTURE_2D);
    if (burning(car)) {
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
            if (applyFrame(a.frame,car,piece.bit)) geometry(mesh.geometries[a.geometry],light,pass!=0);
            glPopMatrix();
        }
    }
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glPopMatrix();
}

void unload() {
    mem::free(parts); parts=nullptr;
    free(generic); generic=nullptr; genericSize=0;
    for (auto& t:textures) { if (t.id) glDeleteTextures(1,&t.id); t={}; }
    dff_free_model(&mesh);
    mesh={}; model={}; stage=loaded=textureCount=0; wheel=-1;
}
} assets[ModelCount];
int loading;
bool surfacesLoaded;
struct Surface { float dry,wet; int skid,group; };
Surface surfaces[256];

// CSurfaceInfos. Keep only the rubber row of the adhesion table.
void loadSurfaces(original_world& world) {
    for (auto& s:surfaces) s={4.5f,0,0,2};
    uint8_t *limits=nullptr,*info=nullptr;
    size_t nl=0,ni=0,count=0;
    vehparse_surface* entries=nullptr;
    double adhesion[36];
    if (gamefiles_read_file(&world.files,"data/surface.dat",&limits,&nl) &&
        gamefiles_read_file(&world.files,"data/surfinfo.dat",&info,&ni) &&
        vehparse_surfaces((char*)limits,nl,(char*)info,ni,adhesion,&entries,&count)) {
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

int skidSurface(uint8_t surface) { return surfaces[surface].skid; }
bool sandSurface(uint8_t surface) { return surfaces[surface].group==4; }

float tyreGrip(uint8_t surface,float wet,unsigned flags) {
    const auto& s=surfaces[surface];
    const float ability=s.group<=2 ? 1.f : flags&0x200000 ? 1.4f : flags&0x100000 ? 1.15f : 1.f;
    return fmaxf(.1f,s.dry*(1+s.wet*wet))*ability;
}

// CAutomobile::DoBurstAndSoftGroundRatios. Express line compression in metres.
float sandSink(uint8_t surface,float radius,float speed,float wet,unsigned flags) {
    if (surfaces[surface].group!=4) return 0;
    const float depth=flags&0x200000 ? .15f : flags&0x100000 ? .2f : .3f;
    return radius*depth*fmaxf(.4f,1-.7f*(fabsf(speed)/15+wet));
}

const Model& modelFor(int type) { return assets[type].model; }

int load(original_world& world) {
    constexpr int ids[ModelCount]={Greenwood,426,401,pc_police::Vehicle};
    if (!surfacesLoaded) {
        loadSurfaces(world);
        surfacesLoaded=true;
        return 0;
    }
    if (loading==ModelCount) return loadRoads(world) ? 1 : 0;
    int result=assets[loading].load(world,ids[loading]);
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
    for (const auto& car:cars) if (car.exists) assets[car.type].draw(car,light);
    for (const auto& piece:pieces) if (piece.bit) assets[piece.source.type].fragment(piece,light);
    tyres::draw();
}

void unload() {
    for (auto& piece:pieces) piece={};
    for (auto& asset:assets) asset.unload();
    loading=0;
    surfacesLoaded=false;
    clearRoads();
}
}
