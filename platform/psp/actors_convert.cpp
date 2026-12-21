#include "src/game/ped_reaction.h"
#include "src/game/vehicle_handling.h"
// Host-only DFF skinning and IFP sampling. Keep the PSP runtime independent
// of the desktop renderer and avoid per-character bone matrices on the GE.
#include "actors.h"
#include "src/game/shoulders.h"
extern "C" {
#include "tools/portable/dff_mesh.h"
#include "tools/portable/txd.h"
#include "tools/portable/ifp.h"
#include "tools/portable/img.h"
#include "tools/portable/pedpath.h"
#include "tools/portable/vehparse.h"
#include "tools/portable/pedparse.h"
}
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <strings.h>
#include <vector>
#include <zlib.h>

using namespace street;
using Bytes=std::vector<unsigned char>;
static void check(bool ok,const char* what) {
    if (!ok) { fprintf(stderr,"PSP actor conversion failed at %s\n",what); exit(1); }
}
static Bytes read(FILE* f,size_t n) {
    Bytes b(n);
    check(fread(b.data(),1,n,f)==n,"read");
    return b;
}
struct Archive {
    FILE* f;
    img_entry* entries;
    size_t count;
    explicit Archive(std::string file) {
        f=fopen(file.c_str(),"rb");
        check(f,file.c_str());
        auto h=read(f,8);
        size_t n;
        check(img_index_size(h.data(),8,&n),"IMG");
        rewind(f);
        auto b=read(f,n);
        check(img_parse_index(b.data(),n,&entries,&count),"index");
    }
    ~Archive() { fclose(f); img_free(entries); }
    Bytes get(std::string name) {
        for (size_t i=0;i<count;i++) if (!strcasecmp(entries[i].name,name.c_str())) {
            check(!fseek(f,entries[i].offset,SEEK_SET),"seek");
            return read(f,entries[i].size);
        }
        check(false,name.c_str());
        return {};
    }
};

static Directory dir{};
static Bytes generic;
static Bytes blob;
static unsigned append(const void* p,unsigned size) {
    unsigned at=(blob.size()+15)&~15u;
    check(at+size<=MaxBytes,"SPA budget");
    blob.resize(at+size);
    memcpy(blob.data()+at,p,size);
    return at;
}

using Image=std::array<unsigned,4096>;
static bool decode(const Bytes& data,const char* name,Image& image,int digits=0) {
    txd_texture t;
    for (int i=0;txd_get(data.data(),data.size(),i,&t);i++) if (!strcasecmp(t.name,name)) {
        unsigned char* pixels=nullptr;
        uint16_t w,h;
        check(txd_decode(&t,0,&pixels,&w,&h) && w && h,name);
        for (int y=0;y<64;y++) for (int x=0;x<64;x++)
        {
            int u=x*w/64,v=y*h/64;
            if (digits) {
                // Pack font1 digits, colon and dollar into three rows.
                if (y>=60) continue;
                int id=y/20*4+x/16, glyph=id==11 ? 93 : 144+id;
                if (digits==2) { if (id>=6) continue; glyph="BUSTED"[id]-32; }
                if (digits==3) { if (id>=int(sizeof StuntLetters)-1) continue; glyph=StuntLetters[id]-32; }
                u=(glyph%16*16+x%16)*w/256;
                v=(glyph/16*20+y%20)*h/256;
            }
            memcpy(&image[y*64+x],pixels+4*(v*w+u),4);
        }
        free(pixels);
        return true;
    }
    return false;
}
static unsigned texture(const Image& image) {
    static std::map<Image,unsigned> cache;
    auto found=cache.find(image);
    if (found!=cache.end()) return found->second;
    uint16_t out[4096];
    for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
        unsigned v=image[y*64+x];
        out[(y/8*8+x/8)*64+y%8*8+x%8]=((v>>4)&15)|((v>>8)&240)|((v>>12)&3840)|((v>>16)&61440);
    }
    return cache[image]=append(out,sizeof out);
}

struct Matrix {
    double m[4][3]{};
    Matrix operator*(const Matrix& b) const {
        Matrix result;
        for (int i=0;i<4;i++) for (int j=0;j<3;j++) {
            for (int k=0;k<3;k++) result.m[i][j]+=m[i][k]*b.m[k][j];
            if (i==3) result.m[i][j]+=b.m[i][j];
        }
        return result;
    }
    void transform(const double* p,double* out,double weight=1) const {
        for (int j=0;j<3;j++)
            out[j]+=weight*(p[0]*m[0][j]+p[1]*m[1][j]+p[2]*m[2][j]+m[3][j]);
    }
};
static ifp_package *clips,*pistol,*pedClips,*rifle,*pump,*buddy,*grenade,*bmx,*bikes;
static Motion motion(const char* name) {
    for (unsigned a=0;a<ifp_animation_count(clips);a++) if (!strcasecmp(ifp_animation_name(clips,a),name)) {
        ifp_sequence_info root{};
        check(ifp_sequence_view(clips,a,0,&root) && root.translated && root.frames,name);
        auto last=root.frames-1;
        return {float(ifp_frame_value(clips,a,0,last,6)-ifp_frame_value(clips,a,0,0,6))/1024,
                ifp_frame_value(clips,a,0,last,4)/60.f};
    }
    check(false,name);
    return {};
}
static Matrix sample(ifp_package* package,Matrix local,int bone,const char* clip,float phase) {
    unsigned a=0;
    while (a<ifp_animation_count(package) && strcasecmp(ifp_animation_name(package,a),clip)) ++a;
    check(a<ifp_animation_count(package),clip);
    for (unsigned i=0;i<ifp_sequence_count(package,a);i++) {
        ifp_sequence_info info{};
        if (!ifp_sequence_view(package,a,i,&info) || info.bone!=bone || !info.frames) continue;
        auto key=[&](unsigned frame,int c){return double(ifp_frame_value(package,a,i,frame,c));};
        double t=phase*key(info.frames-1,4);
        unsigned b=0;
        while (b+1<info.frames && key(b,4)<t) ++b;
        unsigned l=b ? b-1 : 0;
        double f=(t-key(l,4))/std::max(1.,key(b,4)-key(l,4));
        double dot=0,q[4],len=0;
        for (int j=0;j<4;j++) dot+=key(l,j)*key(b,j);
        for (int j=0;j<4;j++) {
            q[j]=(1-f)*key(l,j)+f*(dot<0 ? -1 : 1)*key(b,j);
            len+=q[j]*q[j];
        }
        if (len<1) return local;
        double s=2/len,x=q[0],y=q[1],z=q[2],w=q[3];
        Matrix r{{{1-s*(y*y+z*z),s*(x*y+w*z),s*(x*z-w*y)},
                  {s*(x*y-w*z),1-s*(x*x+z*z),s*(y*z+w*x)},
                  {s*(x*z+w*y),s*(y*z-w*x),1-s*(x*x+y*y)}}};
        for (int j=0;j<3;j++) r.m[3][j]=local.m[3][j];
        if (bone==0 && info.translated) {
            for (int j=strncasecmp(clip,"CAR_",4) ? 2 : 0;j<3;j++)
                r.m[3][j]=((1-f)*key(l,5+j)+f*key(b,5+j))/1024;
        }
        return r;
    }
    return local;
}
using Pose=std::vector<Matrix>;
static Pose skin(const dff_model& m,const dff_skin& sk,const char* clip,float phase,bool player) {
    unsigned n=sk.num_bones;
    check(n && n==m.hanim_count,"HAnim");
    Pose inv(n),world(n);
    int parent=-1;
    std::vector<int> stack;
    for (unsigned i=0;i<n;i++) {
        auto p=sk.inv_matrices+i*16;
        Matrix bind{};
        for (int j=0;j<4;j++) for (int k=0;k<3;k++) {
            inv[i].m[j][k]=p[j*4+k];
            if (j<3) {
                bind.m[k][j]=p[j*4+k];
                bind.m[3][j]-=p[12+k]*p[j*4+k];
            }
        }
        Matrix local=parent<0 ? bind : bind*inv[parent];
        // Weapon IFPs can contain only upper-body tracks. Keep the PED root,
        // legs and any unkeyed arm in the standing pose.
        if (clips!=pedClips) local=sample(pedClips,local,m.hanim[i].id,"idle_stance",0);
        if (!strncasecmp(clip,"Driveby_",8)) local=sample(pedClips,local,m.hanim[i].id,"CAR_sit",0);
        local=sample(clips,local,m.hanim[i].id,clip,phase);
        world[i]=parent<0 ? local : local*world[parent];

        if (m.hanim[i].flags&2) stack.push_back(parent);
        parent=i;
        if (m.hanim[i].flags&1) {
            parent=stack.empty() ? -1 : stack.back();
            if (!stack.empty()) stack.pop_back();
        }
    }
    if (player) {
        auto bone=[&](int id) {
            for (unsigned i=0;i<n;i++) if (m.hanim[i].id==id) return int(i);
            return -1;
        };
        // Like pc::aimArms, align each segment with the shot before baking.
        // The authored Colt clip relies on runtime arm IK.
        bool colt=!strcasecmp(clip,"colt45_fire");
        if (colt || !strcasecmp(clip,"RIFLE_fire") || !strcasecmp(clip,"shotgun_fire") || !strcasecmp(clip,"buddy_fire")) {
            int wrist=bone(24);
            check(wrist>=0,"wrist");
            double kick=.12*std::max(0.,1.-fabs(phase-.43)*6);
            for (int id:{22,23,24}) {
                if (!colt && id!=24) continue; // Keep the authored two-handed grip.
                int j=bone(id),end=bone(id+1);
                check(j>=0 && (id==24 || end>=0),"arm");
                auto& base=world[j];
                Matrix r{};
                if (id==24) {
                    double s=sin(kick),c=cos(kick);
                    Matrix target{{{0,c,s},{-1,0,0},{0,-s,c}}};
                    for (int a=0;a<3;a++) for (int b=0;b<3;b++) for (int k=0;k<3;k++)
                        r.m[a][b]+=base.m[k][a]*target.m[k][b];
                } else {
                    double u[3],v[]={id==22 ? .28 : -.14,1,id==22 ? -.12 : .38+kick};
                    double len=0,dot=0;
                    for (int k=0;k<3;k++) {
                        u[k]=world[end].m[3][k]-base.m[3][k];
                        len+=u[k]*u[k];
                    }
                    check(len>.001,"arm length");
                    double scale=hypot(hypot(v[0],v[1]),v[2]);
                    for (int k=0;k<3;k++) { u[k]/=sqrt(len); v[k]/=scale; dot+=u[k]*v[k]; }
                    check(dot>-.99999,"arm direction");
                    for (int a=0;a<3;a++) for (int b=0;b<3;b++)
                        r.m[a][b]=(a==b)+2*u[a]*v[b]-(u[a]+v[a])*(u[b]+v[b])/(1+dot);
                }
                for (int b=0;b<3;b++) for (int a=0;a<3;a++)
                    r.m[3][b]+=base.m[3][a]*((a==b)-r.m[a][b]);
                for (unsigned k=0;k<n;k++) if (m.hanim[k].id>=id && m.hanim[k].id<=26) world[k]=world[k]*r;
            }
        }
        anim::ShoulderBones shoulders[]={{bone(302),bone(32),bone(31)},{bone(301),bone(22),bone(21)}};
        std::vector<s32> fixed(n*12);
        for (unsigned i=0;i<n*12;i++) fixed[i]=lround(world[i/12].m[i%12/3][i%3]*4096);
        anim::shoulderBoneRotation(fixed.data(),shoulders);
        for (unsigned i=0;i<n*12;i++) world[i/12].m[i%12/3][i%3]=fixed[i]/4096.;
    }
    return world;
}
static std::vector<Vertex> vertices;
static std::vector<float> lights;
static void geometry(Model& model,const dff_geometry& g,const std::vector<Pose>& poses,
                     const Bytes& txd,unsigned forced,unsigned paint) {
    unsigned base=vertices.size();
    check(g.vertex_count && g.vertex_count<65536 && g.vertices,"vertices");
    for (const auto& pose:poses) for (unsigned i=0;i<g.vertex_count;i++) {
        double p[3]{};
        if (g.skin) {
            for (int j=0;j<4;j++) {
                auto k=i*4+j;
                if (g.skin->weights[k]<=0) continue;
                check(g.skin->indices[k]<pose.size(),"bone index");
                pose[g.skin->indices[k]].transform(g.vertices+3*i,p,g.skin->weights[k]);
            }
        } else pose[0].transform(g.vertices+3*i,p);
        if (paint) {
            double normal[3]{};
            if (g.normals) {
                auto rot=pose[0];
                for (auto& value:rot.m[3]) value=0;
                rot.transform(g.normals+3*i,normal);
            }
            double sun=normal[2]*.84-normal[0]*.42-normal[1]*.32;
            lights.push_back(.54f+.58f*std::max(0.,sun)+.12f*normal[2]);
        }
        auto uv=g.uvs ? g.uvs+2*i : nullptr;
        vertices.push_back({uv ? float(uv[0]) : 0,uv ? float(uv[1]) : 0,float(p[0]),float(p[2]),float(-p[1])});
    }
    for (unsigned j=0;j<g.material_count;j++) {
        std::vector<uint16_t> ids;
        for (unsigned i=0;i<g.triangle_count;i++) {
            auto tri=g.triangles+4*i;
            if (tri[3]!=j) continue;
            for (int k=0;k<3;k++) {
                check(tri[k]<g.vertex_count,"index");
                ids.push_back(tri[k]);
            }
        }
        if (ids.empty()) continue;
        check(dir.parts<384 && ids.size()<65536,"material budget");
        auto& b=dir.part[dir.parts++];
        b={};
        ++model.count;
        b.vertices=base;
        b.stride=g.vertex_count;
        b.count=ids.size();
        b.indices=append(ids.data(),ids.size()*2);
        auto& mat=g.materials[j];
        Image image;
        b.pixels=forced;
        if (!forced && mat.texture[0] && (decode(txd,mat.texture,image) || (paint && decode(generic,mat.texture,image)))) {
            b.pixels=texture(image);
        }
        auto c=mat.rgba;
        b.colour=0xff000000u|(c[2]<<16)|(c[1]<<8)|c[0];
        if (paint && c[0]==60 && c[1]==255) b.colour=paint;
        else if (paint && c[3]<200) b.colour=0xff423831;
        else if (paint && c[0]==255 && c[1]==0 && c[2]==175) b.colour=0xff999999;
        if (forced) b.colour=0xffffffff;
        if (paint && ((!strcasecmp(mat.texture,"vehiclegrunge256") && (b.colour==paint || b.colour==0xff999999)) ||
                      c[3]<200)) b.pixels=0;
    }
}
static void finish(Model& model) {
    std::vector<float> floor(model.frames,100);
    for (unsigned i=model.first;i<dir.parts;i++) {
        auto& b=dir.part[i];
        for (unsigned f=0;f<model.frames;f++) for (unsigned v=0;v<b.stride;v++)
            floor[f]=std::min(floor[f],vertices[b.vertices+b.stride*f+v].y);
    }
    // Car clips retain root motion relative to the door, including seat height.
    if (&model==dir.model) for (unsigned f=4*Steps;f<actionStart(Jump) && f<model.frames;f++) floor[f]=0;
    if (&model==dir.model) for (unsigned f=actionStart(Pedal);f<model.frames;f++)
        if (f<actionStart(BikeFall) || (f>=actionStart(CarLeft) && f<actionStart(RollLeft))) floor[f]=0;
    unsigned id=&model-dir.model;
    if (id==2) {
        floor[DriverSeat]=0;
        // CAR_jackedLHS starts at the seat relative to the open door.
        for (unsigned f=Jacked;f<StandUp;f++)
            floor[f]=std::min(floor[f],-.94f);
    }
    // The runtime moves the rolling player through collision.
    // Centre each pose to avoid applying the authored travel twice.
    unsigned first=id==0 ? actionStart(RollLeft) : model.frames;
    for (unsigned f=first;f<model.frames && f<actionStart(JumpRight);f++) {
        float xmin=100,xmax=-100,zmin=100,zmax=-100;
        for (unsigned i=model.first;i<dir.parts;i++) {
            auto& b=dir.part[i];
            for (unsigned v=0;v<b.stride;v++) {
                auto& p=vertices[b.vertices+f*b.stride+v];
                xmin=std::min(xmin,p.x); xmax=std::max(xmax,p.x);
                zmin=std::min(zmin,p.z); zmax=std::max(zmax,p.z);
            }
        }
        unsigned base=0;
        while (base<vertices.size()) {
            unsigned n=0;
            for (unsigned i=model.first;i<dir.parts;i++) if (dir.part[i].vertices==base) n=dir.part[i].stride;
            check(n>0,"pose stride");
            for (unsigned j=0;j<n;j++) {
                auto& p=vertices[base+n*f+j];
                p.x-=(xmin+xmax)*.5f; p.z-=(zmin+zmax)*.5f;
            }
            base+=n*model.frames;
        }
    }
    if (id>=PedCount && id<Cash) for (auto& p:dir.rig[id-PedCount].pivot) p.y-=floor[0];
    // Held meshes keep their original grip origin.
    if (id>=Colt) floor[0]=0;
    unsigned pos=0;
    while (pos<vertices.size()) {
        unsigned stride=0;
        for (unsigned i=model.first;i<dir.parts;i++) if (dir.part[i].vertices==pos) stride=dir.part[i].stride;
        check(stride>0,"empty mesh");
        for (unsigned f=0;f<model.frames;f++) for (unsigned v=0;v<stride;v++) vertices[pos++].y-=floor[f];
    }
    if (id<2 || id==Cop) {
        unsigned start=wristBase(id);
        for (unsigned f=0;f<model.frames;f++) dir.hand[start+f].basis[10]-=floor[f];
    }
    // Paint and lighting are per vertex. Combine materials that share a
    // texture and pivot before sending them to the GE.
    struct Group { std::vector<BodyVertex> body; std::vector<uint16_t> ids; };
    std::map<std::pair<unsigned,unsigned>,Group> groups;
    unsigned offset=lights.empty() ? append(vertices.data(),vertices.size()*sizeof(Vertex)) : 0;
    for (unsigned i=model.first;i<dir.parts;i++) {
        auto& b=dir.part[i];
        if (lights.empty()) {
            b.vertices=offset+b.vertices*sizeof(Vertex);
            continue;
        }
        // Split material boundaries so paint and glass can use different vertex colours.
        auto& group=groups[{b.component,b.pixels}];
        auto& body=group.body;
        std::vector<int> map(b.stride,-1);
        for (unsigned j=0;j<b.count;j++) {
            uint16_t id;
            memcpy(&id,blob.data()+b.indices+j*2,2);
            if (map[id]<0) {
                unsigned k=b.vertices+id;
                const auto& v=vertices[k];
                unsigned rgb=0xff000000;
                float shine=(b.colour==0xff423831 ? 55 : 19)*std::max(0.f,lights[k]-.65f);
                for (int shift=0;shift<24;shift+=8)
                    rgb|=unsigned(std::min(255.f,((b.colour>>shift)&255)*lights[k]+shine))<<shift;
                map[id]=body.size();
                body.push_back({v.u,v.v,rgb,v.x,v.y,v.z});
            }
            check(map[id]<65536,"vehicle vertex limit");
            group.ids.push_back(map[id]);
        }
    }
    if (!groups.empty()) {
        dir.parts=model.first;
        for (auto& pair:groups) {
            auto& group=pair.second;
            auto& b=dir.part[dir.parts++];
            b={};
            b.component=pair.first.first;
            b.pixels=pair.first.second;
            check(group.ids.size()<=65535,"vehicle index limit");
            b.count=group.ids.size();
            b.stride=group.body.size();
            b.indices=append(group.ids.data(),b.count*sizeof(uint16_t));
            b.vertices=append(group.body.data(),b.stride*sizeof(BodyVertex));
        }
        model.count=dir.parts-model.first;
    }
    printf("%u parts, %zu vertices, base %.2f\n",model.count,vertices.size(),floor[0]);
    vertices.clear();
    lights.clear();
}
static void character(Archive& archive,unsigned id,const char* name) {
    auto& model=dir.model[id];
    model={dir.parts,0,id ? pedFrames(id) : HeroFrames,{},{},{},{}};
    const char* walk=id==3 ? "woman_walknorm" : id ? "walk_civi" : "walk_player";
    model.walk=motion(walk);
    if (id) model.run=motion("run_civi");
    if (!id) {
        model.run=motion("run_player");
        model.sprint=motion("sprint_civi");
        model.idle=motion("idle_stance");
        dir.duckStride=motion("GunCrouchFwd").stride;
    }
    const char* parts[]={"vest","head","hands","jeans","sneaker"};
    const char* dictionaries[]={"player_torso","player_face",nullptr,"jeansdenim","sneakerbincblk"};
    const char* textures[]={"torso","face",nullptr,"legs","sneakerbincblk"};
    unsigned torso=0;
    std::vector<Pose> poses;
    for (int i=0;i<(id ? 1 : 5);i++) {
        auto data=archive.get(std::string(id ? name : parts[i])+".dff");
        dff_model m{};
        check(dff_parse_model(data.data(),data.size(),&m) && m.geometry_count,name);
        auto& g=m.geometries[0];
        check(g.skin,name);
        if (!i) for (unsigned f=0;f<model.frames;f++) {

            unsigned start=id ? 1+Steps : 4*Steps;
            if (f>=start) {
                const char* actions[]={"CAR_open_LHS","CAR_getin_LHS","CAR_closedoor_LHS","CAR_getout_LHS","CAR_close_LHS",
                    "CAR_open_RHS","CAR_getin_RHS","CAR_closedoor_RHS","CAR_getout_RHS","CAR_close_RHS","CAR_shuffle_RHS","JUMP_launch","JUMP_glide","JUMP_land",
                    "FightA_1","FightA_2","colt45_fire","colt45_reload","HIT_front","KO_shot_front",
                    "RIFLE_fire","RIFLE_load","shotgun_fire","buddy_fire","buddy_reload","WEAPON_throw",
                    "BMX_pedal","BMX_still","BIKEs_Ride","BIKEs_Still",
                    "BMX_jumponL","BMX_jumponR","BIKEs_jumponL","BIKEs_jumponR",
                    "BMX_bunnyhop","BMX_back","BIKEs_Back","BMX_fwd","BIKEs_Fwd","BIKE_fall_off","getup",
                    "Driveby_L","Driveby_R","BIKEs_drivebyLHS","BIKEs_drivebyRHS","BIKEs_drivebyFT","CAR_pullout_LHS","CAR_rollout_LHS","CAR_rollout_RHS",
                    "JUMP_launch_R","FALL_land","WEAPON_crouch","GunCrouchFwd","FightA_3","FightA_G"};
                static_assert(sizeof(actions)/sizeof(*actions)==Clips);
                if (id==2 && f>=DriverSeat) {
                    if (f==DriverSeat) poses.push_back(skin(m,*g.skin,"CAR_sit",0,false));
                    else if (f<StandUp) {
                        // Skip duplicate seated keys, then sample the pull and fall.
                        float t=f==Jacked ? 0 : .9f+.2f*(f-Jacked-1);
                        float duration=motion("CAR_jackedLHS").duration;
                        auto pose=skin(m,*g.skin,"CAR_jackedLHS",t/duration,false);
                        if (f==StandUp-1) dir.landing={float(pose[0].m[3][0]),0,float(-pose[0].m[3][1])};
                        poses.push_back(pose);
                    } else poses.push_back(skin(m,*g.skin,"getup",float(f-StandUp)/(DriverEnd-1-StandUp),false));
                    continue;
                }
                if (id && f>=PedRun && f<PedFire) {
                    poses.push_back(skin(m,*g.skin,"run_civi",float(f-PedRun)/NpcSteps,false));
                    continue;
                }
                unsigned k=id ? (f>=PedFire ? Fire : f>=PedPunch ? Punch : Hit+(f-start)/NpcSteps) : 0;
                if (!id) while (f>=actionStart(k+1)) ++k;
                auto ped=clips;
                if (k==Fire || k==Reload) clips=pistol;
                else if (k==RifleFire || k==RifleLoad) clips=rifle;
                else if (k==ShellFire) clips=pump;
                else if (k==ShortFire || k==ShellLoad) clips=buddy;
                else if (k==Throw) clips=grenade;
                else if (k>=BikeLeft && k<=BikeFront) clips=bikes;
                else if (k>=Pedal && k<BikeFall) {
                    bool bicycle=k<=BMXStill || (k>=BmxMount && k<NrgMount) || k==Bunny || k==BmxBack || k==BmxForward;
                    clips=bicycle ? bmx : bikes;
                }
                unsigned count=id ? NpcSteps : samples(k);
                unsigned key=id ? (f-start)%NpcSteps : f-actionStart(k);
                float t=count==1 ? 0.f : float(key)/(count-1);
                if (!key) {
                    unsigned a=0;
                    while (a<ifp_animation_count(clips) && strcasecmp(ifp_animation_name(clips,a),actions[k])) ++a;
                    ifp_sequence_info root{};
                    check(a<ifp_animation_count(clips) && ifp_sequence_view(clips,a,0,&root) && root.frames,actions[k]);
                    dir.duration[k]=ifp_frame_value(clips,a,0,root.frames-1,4)/60.f;
                    check(dir.duration[k]>0,actions[k]);
                }
                // Bake only the active loop from weapon.dat (30 Hz).
                if (k==RifleFire || k==ShellFire || k==ShortFire) {
                    float frames=k==ShellFire ? 32 : k==ShortFire ? 10 : 4;
                    t=std::min(1.f,(6+frames*t)/(30*dir.duration[k]));
                }
                poses.push_back(skin(m,*g.skin,actions[k],t,!id || k==Fire));
                clips=ped;
                continue;
            }
            const char* names[]={"idle_stance",walk,"run_player","sprint_civi"};
            unsigned cycle=id ? unsigned(f!=0) : f/Steps;
            float phase=id ? (f ? float(f-1)/Steps : 0) : float(f%Steps)/Steps;
            poses.push_back(skin(m,*g.skin,names[cycle],phase,!id));
        }
        if (!i && (id<2 || id==Cop)) {
            unsigned hand=0;
            while (hand<m.hanim_count && m.hanim[hand].id!=24) ++hand;
            check(hand<m.hanim_count,"right hand");
            // Map the original gun-local X/Y/Z axes to PSP X/Z/-Y.
            for (unsigned f=0;f<poses.size();f++) {
                auto& wrist=dir.hand[(wristBase(id))+f];
                for (int j=0;j<4;j++) {
                    auto row=poses[f][hand].m[j];
                    wrist.basis[j*3]=row[0];
                    wrist.basis[j*3+1]=row[2];
                    wrist.basis[j*3+2]=-row[1];
                }
            }
        }
        unsigned forced=0;
        Bytes txd;
        if (id) txd=archive.get(std::string(name)+".txd");
        else if (i==2) forced=torso;
        else {
            Image base;
            check(decode(archive.get(std::string(dictionaries[i])+".txd"),textures[i],base),textures[i]);
            if (!i) {
                Image shirt;
                check(decode(archive.get("vest.txd"),"vest",shirt),"vest");
                for (unsigned k=0;k<base.size();k++) {
                    unsigned a=shirt[k]>>24,v=0xff000000;
                    for (int j=0;j<24;j+=8)
                        v|=((((shirt[k]>>j)&255)*a+((base[k]>>j)&255)*(255-a))/255)<<j;
                    base[k]=v;
                }
            }
            forced=texture(base);
            if (!i) torso=forced;
        }
        auto local=poses;
        for (auto& pose:local) {
            check(g.skin->num_bones==pose.size(),"outfit rig");
            for (unsigned k=0;k<pose.size();k++) {
                Matrix inverse;
                for (unsigned r=0;r<4;r++) for (unsigned c=0;c<3;c++)
                    inverse.m[r][c]=g.skin->inv_matrices[k*16+r*4+c];
                pose[k]=inverse*pose[k];
            }
        }
        geometry(model,g,local,txd,forced,0);
        dff_free_model(&m);
    }
    finish(model);
}
static void car(Archive& archive,unsigned id,std::string name,unsigned paint,const vehparse_handling_entry* entries,size_t count) {
    auto& rig=dir.rig[id-PedCount];
    for (size_t i=0;i<count;i++) {
        auto& h=entries[i];
        if (strcasecmp(h.name,id==Patrol ? "POLICE_LA" : name.c_str())) continue;
        rig.accel=handling::acceleration(h.engine_accel);
        rig.gearTop=handling::speed(h.max_vel);
        rig.handlingFlags=h.handling_flags;
        rig.brakeBias=h.brake_bias;
        rig.tractionBias=h.traction_bias;
        rig.brake=handling::acceleration(h.brake_decel);
        rig.limit=handling::speed(h.max_flat);
        rig.reverse=-handling::speed(h.max_reverse);
        rig.lock=h.steering_lock*.017453293;
        rig.grip=h.traction_mult;
        rig.mass=h.mass; rig.loss=h.traction_loss; rig.damage=h.damage_mult;
        rig.gears=h.gears;
    }
    check(rig.accel>0 && rig.reverse>0,"handling");
    auto& model=dir.model[id];
    model={dir.parts,0,1,{},{},{},{}};
    auto data=archive.get(name+".dff"),txd=archive.get(name+".txd");
    dff_model m{};
    check(dff_parse_model(data.data(),data.size(),&m),name.c_str());
    Pose transforms(m.frame_count);
    for (unsigned i=0;i<m.frame_count;i++) {
        auto& f=m.frames[i];
        Matrix t{};
        memcpy(t.m,f.rot,sizeof f.rot);
        memcpy(t.m[3],f.pos,sizeof f.pos);
        check(f.parent<int(i),"frame hierarchy");
        transforms[i]=f.parent<0 ? t : t*transforms[f.parent];
    }
    const char* names[]={"ped_frontseat","door_lf_dummy","door_rf_dummy","wheel_lf_dummy","wheel_rf_dummy","wheel_lb_dummy","wheel_rb_dummy"};
    if (id==BMX || id==NRG) {
        names[Left]="forks_front"; names[Right]="handlebars";
        names[LF]=names[RF]="wheel_front";
        names[LR]=names[RR]="wheel_rear";
    }
    for (unsigned k=0;k<Components;k++) {
        unsigned i=0;
        while (i<m.frame_count && strcmp(m.frames[i].name,names[k])) ++i;
        check(i<m.frame_count,names[k]);
        auto p=transforms[i].m[3];
        rig.pivot[k]={float(p[0]),float(p[2]),float(-p[1])};
    }
    rig.pivot[0].x=fabsf(rig.pivot[0].x);
    for (unsigned i=0;i<m.atomic_count;i++) {
        auto a=m.atomics[i];
        auto& g=m.geometries[a.geometry];
        const char* n=m.frames[a.frame].name;
        bool damaged=strstr(n,"_dam");
        unsigned panel=!strncmp(n,"bonnet_",7) ? (damaged ? BentHood : Hood) :
                       !strncmp(n,"windscreen_",11) ? (damaged ? BrokenGlass : Glass) :
                       !strcmp(n,"door_lf_dam") ? BentLeft : !strcmp(n,"door_rf_dam") ? BentRight : Chassis;
        if (strstr(n,"_vlo") || (damaged && !panel) || strstr(n,"extra")) continue;
        if (!strcmp(n,"wheel")) {
            double radius=0;
            for (unsigned j=0;j<g.vertex_count;j++) radius=std::max(radius,hypot(g.vertices[3*j+1],g.vertices[3*j+2]));
            check(radius>.01,"wheel");
            for (unsigned j=0;j<m.frame_count;j++) {
                auto dummy=m.frames[j].name;
                if (strncmp(dummy,"wheel_",6) || !strstr(dummy,"_dummy")) continue;
                Matrix wheel{};
                for (int k=0;k<3;k++) {
                    wheel.m[3][k]=transforms[j].m[3][k];
                    wheel.m[k][k]=.35/radius*(k==0 && dummy[6]=='l' ? -1 : 1);
                }
                unsigned first=dir.parts;
                geometry(model,g,{{wheel}},txd,0,paint);
                for (unsigned k=LF;k<=RR;k++) if (!strcmp(dummy,names[k]))
                    for (unsigned l=first;l<dir.parts;l++) dir.part[l].component=k;
            }
        } else {
            unsigned first=dir.parts;
            geometry(model,g,{{transforms[a.frame]}},txd,0,paint);
            if (id==BMX || id==NRG) {
                unsigned part=!strcmp(n,"wheel_front") ? LF : !strcmp(n,"wheel_rear") ? LR :
                    (!strcmp(n,"forks_front") || !strcmp(n,"handlebars") || !strcmp(n,"mudguard")) ? Left : Chassis;
                for (unsigned l=first;l<dir.parts;l++) dir.part[l].component=part;
                continue;
            }
            if (panel) {
                for (unsigned l=first;l<dir.parts;l++) dir.part[l].component=panel;
                continue;
            }
            for (int j=a.frame;j>=0;j=m.frames[j].parent)
                for (unsigned k=Left;k<=Right;k++) if (!strcmp(m.frames[j].name,names[k]))
                    for (unsigned l=first;l<dir.parts;l++) dir.part[l].component=k;
        }
    }
    dff_free_model(&m);
    finish(model);
}
static void paths(Archive& archive) {
    std::vector<Node> nodes;
    for (int road=1;road>=0;road--) {
        std::map<unsigned,unsigned> lookup;
        std::vector<pedpath_node> raw;
        unsigned start=nodes.size();
        for (unsigned a=0;a<64;a++) {
            auto data=archive.get("nodes"+std::to_string(a)+".dat");
            double bounds[]={-3100,-3100,3100,3100};
            pedpath_node* p=nullptr;
            size_t count;
            check(pedpath_parse(data.data(),data.size(),bounds,road,&p,&count),"paths");
            for (size_t i=0;i<count;i++) {
                nodes.push_back({p[i].x,p[i].y,p[i].z,{}});
                lookup[(a<<16)|p[i].index]=nodes.size()-start;
                raw.push_back(p[i]);
            }
            free(p);
        }
        check(nodes.size()-start<65536,"node count");
        for (size_t i=0;i<raw.size();i++) {
            auto& p=raw[i];
            unsigned used=0;
            for (unsigned j=0;j<p.link_count && used<4;j++) {
                auto l=p.links[j];
                auto it=lookup.find((unsigned(l.area)<<16)|l.node);
                if (it!=lookup.end()) nodes[start+i].link[used++]=it->second;
            }
        }
        if (road) dir.roads=nodes.size();
    }
    dir.total=nodes.size();
    dir.nodes=append(nodes.data(),nodes.size()*sizeof(Node));
}
// CAEMP3BankLoader. Extract only the mono PCM16 effects used by free roam.
// IDs match aepedaudio, aeweaponaudio and aevehicleaudio.
static void sounds(const std::string& root) {
    struct Source { unsigned bank,id; };
    constexpr Source sources[]={
        {0,1},{0,2},{143,87},{143,36},{143,6},{143,53},{143,8},{143,24},
        {143,0},{143,30},{143,55},{138,40},{138,33},{138,37},{39,20},{39,29},
        {138,24},{74,10},{86,1},{86,0},{94,1},{94,0},{52,0},{52,3},{52,2},
        {143,3},{143,5},{143,21},{143,74},{143,23},{143,32},{143,72},
        {124,1},{124,0} // NRG-500 dummy bank from aevehiclesettings.inc
    };
    static_assert(sizeof sources/sizeof *sources==sfx::Count);
    auto open=[&](const char* name) {
        std::string path=root+"/audio/"+name;
        FILE* f=fopen(path.c_str(),"rb");
        check(f,path.c_str());
        return f;
    };
    FILE* banks=open("CONFIG/BankLkup.dat");
    FILE* packs[]={open("sfx/FEET"),open("sfx/GENRL")};
    auto le=[](const unsigned char* p) { return p[0]|unsigned(p[1])<<8|unsigned(p[2])<<16|unsigned(p[3])<<24; };
    unsigned total=0;
    for (unsigned i=0;i<sfx::Count;i++) {
        auto src=sources[i];
        check(!fseek(banks,12*src.bank,SEEK_SET),"BankLkup");
        auto b=read(banks,12);
        check(b[0]==unsigned(src.bank!=0),"unexpected SFX pack");
        auto f=packs[b[0]];
        unsigned pos=le(&b[4]),size=le(&b[8]);
        check(!fseek(f,pos,SEEK_SET),"SFX bank");
        auto h=read(f,4804);
        unsigned count=h[0]+256*h[1];
        check(count<=400 && src.id<count,"SFX index");
        auto entry=h.data()+4+12*src.id;
        unsigned start=le(entry),end=src.id+1<count ? le(entry+12) : size;
        check(start<end && end<=size && (end-start)%2==0 && end-start<=1<<20,"SFX size");
        check(!fseek(f,long(pos)+4804+start,SEEK_SET),"SFX sample");
        auto pcm=read(f,end-start);
        dir.samples[i]={append(pcm.data(),end-start),(end-start)/2,le(entry+8)&65535};
        total+=end-start;
    }
    fclose(banks);
    for (auto f:packs) fclose(f);
    printf("%u PSP sounds, %u PCM bytes\n",sfx::Count,total);
}
int main(int argc,char** argv) {
    if (argc!=3) return 1;
    std::string root=argv[1];
    Archive player(root+"/models/player.img"),world(root+"/models/gta3.img");
    auto f=fopen((root+"/anim/ped.ifp").c_str(),"rb");
    check(f && !fseek(f,0,SEEK_END),"ped.ifp");
    auto n=ftell(f);
    rewind(f);
    auto data=read(f,n);
    fclose(f);
    pedClips=clips=ifp_parse(data.data(),n);
    check(clips,"animation");
    paths(world);
    Archive animations(root+"/anim/anim.img");
    auto colt=animations.get("colt45.ifp");
    pistol=ifp_parse(colt.data(),colt.size());
    check(pistol,"colt45.ifp");
    auto rifleData=animations.get("rifle.ifp");
    rifle=ifp_parse(rifleData.data(),rifleData.size());
    check(rifle,"rifle.ifp");
    auto pumpData=animations.get("shotgun.ifp");
    pump=ifp_parse(pumpData.data(),pumpData.size());
    check(pump,"shotgun.ifp");
    auto buddyData=animations.get("buddy.ifp");
    buddy=ifp_parse(buddyData.data(),buddyData.size());
    check(buddy,"buddy.ifp");
    auto grenadeData=animations.get("grenade.ifp");
    grenade=ifp_parse(grenadeData.data(),grenadeData.size());
    check(grenade,"grenade.ifp");
    auto bmxData=animations.get("bmx.ifp"),bikeData=animations.get("bikes.ifp");
    bmx=ifp_parse(bmxData.data(),bmxData.size());
    bikes=ifp_parse(bikeData.data(),bikeData.size());
    check(bmx && bikes,"bike animations");
    character(player,0,"CJ");
    character(world,1,"fam1");
    character(world,Cop,"lapd1");
    ifp_release(rifle);
    ifp_release(pump);
    ifp_release(buddy);
    ifp_release(bmx);
    ifp_release(bikes);
    ifp_release(grenade);
    ifp_release(pistol);
    pistol=nullptr;

    character(world,2,"wmybmx");
    character(world,3,"bfyri");
    ifp_release(clips);
    f=fopen((root+"/models/generic/vehicle.txd").c_str(),"rb");
    check(f && !fseek(f,0,SEEK_END),"vehicle.txd");
    n=ftell(f);
    rewind(f);
    generic=read(f,n);
    fclose(f);
    f=fopen((root+"/data/handling.cfg").c_str(),"rb");
    check(f && !fseek(f,0,SEEK_END),"handling.cfg");
    n=ftell(f);
    rewind(f);
    auto cfg=read(f,n);
    fclose(f);
    // CSurfaceInfos::GetAdhesiveLimit(SURFACE_WHEELBASE, SURFACE_TARMAC).
    auto table=[&](const char* path) {
        auto file=fopen((root+path).c_str(),"rb");
        check(file && !fseek(file,0,SEEK_END),path);
        long length=ftell(file);
        check(length>0,path);
        rewind(file);
        auto bytes=read(file,length);
        fclose(file);
        return bytes;
    };
    auto limits=table("/data/surface.dat"),info=table("/data/surfinfo.dat");
    vehparse_surface* surfaces=nullptr;
    size_t surfaceCount=0;
    double adhesion[36];
    check(vehparse_surfaces(reinterpret_cast<const char*>(limits.data()),limits.size(),
                            reinterpret_cast<const char*>(info.data()),info.size(),adhesion,&surfaces,&surfaceCount)
          && surfaceCount>1 && unsigned(surfaces[1].group)<6,"tarmac");
    dir.roadGrip=adhesion[surfaces[1].group];
    free(surfaces);
    check(dir.roadGrip>0 && dir.roadGrip<20,"road adhesion");
    vehparse_handling_entry* entries=nullptr;
    size_t count=0;
    check(vehparse_handling(reinterpret_cast<const char*>(cfg.data()),cfg.size(),&entries,&count),"handling.cfg");
    car(world,PedCount,"greenwoo",0xff406332,entries,count);
    car(world,PedCount+1,"taxi",0xff16b6fd,entries,count);
    car(world,PedCount+2,"premier",0xff884434,entries,count);
    car(world,BMX,"bmx",0xff2040bb,entries,count);
    car(world,NRG,"nrg500",0xff278af0,entries,count);
    car(world,Patrol,"copcarla",0xff171717,entries,count);
    free(entries);
    vehparse_special_entry* special=nullptr;
    check(vehparse_special(reinterpret_cast<const char*>(cfg.data()),cfg.size(),&special,&count),"bike handling");
    for (unsigned id : {BMX,NRG}) {
        auto& h=dir.rig[id-PedCount];
        for (size_t i=0;i<count;i++) if (special[i].kind==1 &&
            !strcasecmp(special[i].name,id==BMX ? "BMX" : "NRG500")) {
            h.wheelie=asinf(special[i].values[10]);
            h.stoppie=-asinf(special[i].values[11]);
            h.wheelieStability=special[i].values[13];
            h.stoppieStability=special[i].values[14];
        }
        check(h.stoppie>0 && h.stoppie<1,"stoppie angle");
        check(h.wheelie>0 && h.wheelie<1,"wheelie angle");
    }
    free(special);
    // Street rewards use the same 1212 and 346 models as deadPedPickups.
    const char* props[]={"money","colt45","silenced","desert_eagle","micro_uzi","tec9",
                         "chromegun","sawnoff","shotgspa","ak47","m4","grenade"};
    static_assert(sizeof(props)/sizeof(*props)==Models-Cash);
    for (unsigned id=Cash;id<Models;id++) {
        std::string name=props[id-Cash];
        auto& model=dir.model[id];
        model.first=dir.parts; model.frames=1;
        auto mesh=world.get(name+".dff");
        auto tex=world.get(id==Cash ? "dyn_cash.txd" : name+".txd");
        if (id!=Cash) {
            Image icon{};
            check(decode(tex,(name+"icon").c_str(),icon),(name+"icon").c_str());
            dir.icons[id-Cash]=texture(icon);
        }
        dff_model m{};
        check(dff_parse_model(mesh.data(),mesh.size(),&m),"pickup");
        auto& tip=dir.muzzle[id-Cash];
        for (unsigned j=0;j<m.frame_count;j++) {
            auto& frame=m.frames[j];
            if (!strcasecmp(frame.name,"gunflash") && frame.pos[0]>.01)
                tip={float(frame.pos[0]),float(frame.pos[1]),float(frame.pos[2])};
        }
        Matrix identity{{{1,0,0},{0,1,0},{0,0,1}}};
        for (unsigned j=0;j<m.atomic_count;j++) {
            auto& atom=m.atomics[j];
            check(atom.frame<m.frame_count && atom.geometry<m.geometry_count,"pickup atomic");
            if (!strcasecmp(m.frames[atom.frame].name,"gunflash")) continue;
            geometry(model,m.geometries[atom.geometry],{{identity}},tex,0,0);
        }
        check(model.count,"pickup geometry");
        if (id>=Colt && id!=Cash+Grenade && !tip.x) for (auto& v:vertices)
            if (v.x>tip.x) tip={v.x,-v.z,v.y};
        if (id>=Colt && id!=Cash+Grenade) check(tip.x>.01 && tip.x<1.5,name.c_str());
        finish(model);
        dff_free_model(&m);
    }
    f=fopen((root+"/data/pedstats.dat").c_str(),"rb");
    check(f && !fseek(f,0,SEEK_END),"pedstats");
    n=ftell(f); rewind(f);
    auto stats=read(f,n);
    fclose(f);
    pedparse_stat_entry* types=nullptr;
    count=0;
    pedparse_stats(reinterpret_cast<const char*>(stats.data()),stats.size(),&types,&count);
    const char* profiles[]={"","STAT_GANG2","STAT_STREET_GUY","STAT_COWARD","STAT_COP"};
    for (unsigned i=1;i<PedCount;i++) {
        size_t j=0;
        while (j<count && strcasecmp(types[j].name,profiles[i])) ++j;
        check(j<count,profiles[i]);
        auto v=types[j].values;
        dir.temper[i]=peds::temperament(v[3],v[2]);
        dir.fightRate[i]=std::clamp(int(v[8]),0,100);
    }
    free(types);
    std::vector<uint16_t> atlas(768*768);
    for (int i=0;i<144;i++) {
        char name[16];
        snprintf(name,sizeof name,"radar%02d",i);
        Image tile{};
        check(decode(world.get(std::string(name)+".txd"),name,tile),name);
        for (int y=0;y<64;y++) for (int x=0;x<64;x++) {
            unsigned v=tile[y*64+x];
            atlas[(i/12*64+y)*768+i%12*64+x]=0xf000|((v>>4)&15)|((v>>8)&240)|((v>>12)&3840);
        }
    }
    dir.radar=append(atlas.data(),atlas.size()*2);
    for (bool digits:{false,true}) {
        auto file=root+(digits ? "/models/fonts.txd" : "/models/hud.txd");
        f=fopen(file.c_str(),"rb");
        check(f && !fseek(f,0,SEEK_END),file.c_str());
        auto length=ftell(f);
        rewind(f);
        Image image{};
        auto bytes=read(f,length);
        check(decode(bytes,digits ? "font1" : "fist",image,digits),file.c_str());
        fclose(f);
        (digits ? dir.digits : dir.icons[Fists])=texture(image);
        if (digits) {
            image={};
            check(decode(bytes,"font1",image,2),"BUSTED");
            dir.busted=texture(image);
            image={};
            check(decode(bytes,"font1",image,3),"stunt letters");
            dir.letters=texture(image);
        }
    }
    sounds(root);
    dir.size=blob.size();
    dir.magic=Signature;
    dir.checksum=crc32(0,blob.data(),dir.size);
    f=fopen(argv[2],"wb");
    check(f && fwrite(&dir,sizeof dir,1,f)==1 && fwrite(blob.data(),dir.size,1,f)==1 && !fclose(f),"output");
    printf("SPAO %u bytes, %u parts, %u road and %u pedestrian nodes\n",dir.size,dir.parts,dir.roads,dir.total-dir.roads);
}
