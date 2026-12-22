#include "platform/pc/script_hud.h"
#include <initializer_list>
#include <new>
#include "platform/pc/preview.h"
#include "mem/mem.h"
extern "C" {
#include "tools/portable/txd.h"
}
#include <GL/gl.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "platform/pc/preview_assets.h"
#if defined(__vita__) || defined(__3DS__)
#include "platform/vita/world_pack.h"
#endif
namespace pc_weapons { original_world& multiplayerAssets(); }

namespace preview {
namespace {
using Label=mp::Session::Label;
constexpr int Side=128;
struct Image {
    uint8_t* pixels{};
    uint16_t w{},h{};
    ~Image() { free(pixels); }
    bool sprite(original_world& world,const char* spec) {
        // Server strings may name entries, never paths.
        const char* sep=strchr(spec,':');
        if (!sep || sep==spec || sep-spec>32 || !sep[1] || strlen(sep+1)>32) return false;
        for (auto p=spec;*p;p++)
            if (p!=sep && !(*p>='a' && *p<='z') && !(*p>='A' && *p<='Z') &&
                !(*p>='0' && *p<='9') && *p!='_' && *p!='-') return false;
        char dict[33]{};
        memcpy(dict,spec,sep-spec);
        if (original_world_load_texture(&world,dict,sep+1,&pixels,&w,&h)) return true;
        char path[64];
        snprintf(path,sizeof path,"models/%s.txd",dict);
        uint8_t* bytes;
        size_t length;
        if (!gamefiles_read_file(&world.files,path,&bytes,&length)) return false;
        txd_texture t{};
        for (int i=0;txd_get(bytes,length,i,&t);++i) if (!strcasecmp(t.name,sep+1)) {
            txd_decode(&t,0,&pixels,&w,&h);
            break;
        }
        free(bytes);
        return pixels!=nullptr;
    }
};

bool definition(original_world& world,unsigned id,ide_object& o) {
    static constexpr struct { unsigned id; const char* name; } aliases[]={
#include "src/multiplayer/skins.inc"
    };
    for (auto alias:aliases) if (id==alias.id) {
        o.id=id;
        strcpy(o.name,alias.name);
        strcpy(o.txd,alias.name);
        if (id>=300 && id<=302) {
            ide_object base{};
            if (definition(world,id-20,base)) strcpy(o.txd,base.txd);
        }
        return true;
    }
    if (const auto* found=original_world_model(&world,id)) {
        o=*found;
        return true;
    }
    if (id>611) return false;
    const char* file=id>=400 ? "data/vehicles.ide" : id<312 ? "data/peds.ide" : "data/default.ide";
    uint8_t* data;
    size_t size;
    if (!gamefiles_read_file(&world.files,file,&data,&size)) return false;
    bool found=false;
    for (size_t i=0;i<size;) {
        char line[192]{};
        size_t n=0;
        while (i<size && data[i]!='\n') {
            char c=data[i++];
            if (n<sizeof line-1) line[n++]=c==',' ? ' ' : c>='A' && c<='Z' ? c+32 : c;
        }
        ++i;
        unsigned number;
        if (sscanf(line,"%u %127s %127s",&number,o.name,o.txd)==3 && number==id) {
            o.id=number;
            found=true;
            break;
        }
    }
    free(data);
    return found;
}

struct Vertex { float x,y,z,u,v; };
struct Rotation {
    float c,s;
    explicit Rotation(float deg): c(cosf(deg*.017453293f)),s(sinf(deg*.017453293f)) {}
    void apply(float& a,float& b) const {
        float t=a*c-b*s;
        b=b*c+a*s;
        a=t;
    }
};

// Bake a small perspective thumbnail once. This also works on the 3DS
// immediate-mode shim without an offscreen GL framebuffer.
struct Canvas {
    uint8_t rgba[Side*Side][4];
    float depth[Side*Side];
    static constexpr float focal=Side; // RwCamera view window (0.5, 0.5)
    float left=1e30f,right=-1e30f,top=1e30f,bottom=-1e30f,nearY=1e30f,farY=-1e30f;
    float cx,cy,cz,distance;
    unsigned model;
    dff_body bounds{};
    bool vehicle;
    Rotation rx,ry,rz;
    explicit Canvas(const Label& l):model(l.model),vehicle(l.model>=400 && l.model<=611),
        rx(l.rotation[0]),ry(l.rotation[1]),rz(vehicle ? -l.rotation[2] : l.rotation[2]) {}
    void project(Vertex& out,int pass,float x,float y,float z,float u,float v) {
        if (!pass) {
            left=fminf(left,x); right=fmaxf(right,x);
            top=fminf(top,z); bottom=fmaxf(bottom,z);
            nearY=fminf(nearY,y); farY=fmaxf(farY,y);
            return;
        }
        x-=cx; y-=cy; z-=cz;
        rx.apply(y,z); ry.apply(z,x); rz.apply(x,y);
        out={x,-z,distance-y,u,v};
    }
    void begin(float zoom) {
        memset(rgba,0,sizeof rgba);
        for (float& d:depth) d=1e30f;
        // Fit the unrotated model once so turning it doesn't change camera distance.
        cx=(left+right)*.5f; cy=(nearY+farY)*.5f; cz=(top+bottom)*.5f;
        // CSnapShotHelper uses the collision sphere. Packed meshes have
        // no COL header, so bound the mesh by its unrotated box diagonal.
        float radius=.5f*hypotf(hypotf(right-left,farY-nearY),bottom-top);
        if (bounds.bound_radius>0) {
            radius=bounds.bound_radius;
            // Vehicle snapshots rotate about the chassis origin.
            cx=vehicle ? 0 : bounds.bound_center[0];
            cy=vehicle ? 0 : bounds.bound_center[1];
            cz=vehicle ? 0 : bounds.bound_center[2];
        }
        if (radius<=.1f) radius=1;
        if (model<=311) {
            distance=fminf(20,2.25f*zoom);
            if (distance<.5f) distance=1;
            cz-=model==162 ? .15f : .05f;
        } else if (vehicle) {
            distance=fminf(30,(1+2*radius)*zoom);
            if (distance<.5f) distance=1;
            switch (model) {
            case 430: case 446: case 452: case 453: case 454:
            case 472: case 473: case 484: case 493: case 595:
                distance=5.5f+2.5f*radius;
            }
        } else {
            if (radius>100) radius=10;
            distance=fminf(50,(.1f+2.25f*radius)*zoom);
            if (distance<.5f) distance=2;
        }
    }
    void triangle(Vertex a,Vertex b,Vertex c,const uint8_t* color,const Image& tex) {
        // Clip in camera space before perspective division. Clamping depth
        // stretched triangles behind the camera across zoomed previews.
        const float plane=.01f;
        Vertex poly[4];
        int n=0;
        Vertex prev=c;
        for (Vertex v:{a,b,c}) {
            if ((v.z>=plane)!=(prev.z>=plane)) {
                float t=(plane-prev.z)/(v.z-prev.z);
                poly[n++]={prev.x+t*(v.x-prev.x),prev.y+t*(v.y-prev.y),plane,
                           prev.u+t*(v.u-prev.u),prev.v+t*(v.v-prev.v)};
            }
            if (v.z>=plane) poly[n++]=v;
            prev=v;
        }
        for (int i=0;i<n;i++) {
            auto& v=poly[i];
            v.x=Side*.5f+v.x*focal/v.z;
            v.y=Side*.5f+v.y*focal/v.z;
        }
        for (int i=2;i<n;i++) raster(poly[0],poly[i-1],poly[i],color,tex);
    }
    void raster(Vertex a,Vertex b,Vertex c,const uint8_t* color,const Image& tex) {
        float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
        float ex=c.x-a.x,ey=c.y-a.y,ez=c.z-a.z;
        float area=dx*ey-dy*ex;
        if (fabsf(area)<.001f) return;
        // Reconstruct camera-space edges before shading. Orient two-sided faces
        // towards the lens, then light them from above and to the left.
        float bx=(dx*b.z+(a.x-Side*.5f)*dz)/focal,by=(dy*b.z+(a.y-Side*.5f)*dz)/focal;
        float cx=(ex*c.z+(a.x-Side*.5f)*ez)/focal,cy=(ey*c.z+(a.y-Side*.5f)*ez)/focal;
        float nx=by*ez-dz*cy,ny=dz*cx-bx*ez,nz=bx*cy-by*cx;
        float diffuse=(area<0 ? -1.f : 1.f)*(.3f*nx+.76f*ny+.57f*nz)/
                      sqrtf(fmaxf(1e-20f,nx*nx+ny*ny+nz*nz));
        float light=.49f+.51f*fminf(1,fmaxf(0,diffuse));
        float ia=1/a.z,ib=1/b.z,ic=1/c.z;
        int x0=int(fmaxf(0,fminf(a.x,fminf(b.x,c.x)))),x1=int(fminf(Side-1,fmaxf(a.x,fmaxf(b.x,c.x))));
        int y0=int(fmaxf(0,fminf(a.y,fminf(b.y,c.y)))),y1=int(fminf(Side-1,fmaxf(a.y,fmaxf(b.y,c.y))));
        for (int y=y0;y<=y1;y++) for (int x=x0;x<=x1;x++) {
            float px=x+.5f-a.x,py=y+.5f-a.y;
            float u=(px*ey-py*ex)/area,v=(py*dx-px*dy)/area;
            if (u<0 || v<0 || u+v>1) continue;
            float z=1/((1-u-v)*ia+u*ib+v*ic);
            int i=y*Side+x;
            if (z>=depth[i]) continue;
            const uint8_t* sample=nullptr;
            if (tex.pixels && tex.w && tex.h) {
                u*=ib*z; v*=ic*z;
                float s=a.u+u*(b.u-a.u)+v*(c.u-a.u),t=a.v+u*(b.v-a.v)+v*(c.v-a.v);
                unsigned col=unsigned((s-floorf(s))*tex.w)%tex.w,row=unsigned((t-floorf(t))*tex.h)%tex.h;
                sample=tex.pixels+4*(row*tex.w+col);
                if (sample[3]<64) continue;
            }
            depth[i]=z;
            for (int k=0;k<3;k++) rgba[i][k]=uint8_t(color[k]*light*(sample ? sample[k]/255.f : 1.f));
            rgba[i][3]=255;
        }
    }
#if defined(__vita__) || defined(__3DS__)
    bool packed(const Label& l) {
        unsigned size=packedMesh(l.model,nullptr,VW_MAX);
        if (!size) return false;
        mem::Scratch temp;
        auto bytes=static_cast<uint8_t*>(temp.alloc(size));
        auto rgba8=static_cast<uint8_t*>(temp.alloc(VW_SIDE*VW_SIDE*4));
        if (!bytes || !rgba8 || !packedMesh(l.model,bytes,size)) return false;
        for (int pass=0;pass<2;pass++) {
            if (pass) begin(l.zoom);
            // packedMesh has already checked all vertices, batches and indices.
            const uint8_t* p=bytes;
            while (p<bytes+size) {
                auto g=reinterpret_cast<const pc_geometry*>(p);
                auto v=reinterpret_cast<const pc_vertex*>(g+1);
                mem::Scratch scratch;
                auto vertices=static_cast<Vertex*>(scratch.alloc(g->vertices*sizeof(Vertex)));
                if (!vertices) return false;
                for (unsigned i=0;i<g->vertices;i++) {
                    auto& a=v[i];
                    project(vertices[i],pass,a.xyz[0],a.xyz[1],a.xyz[2],a.uv[0],a.uv[1]);
                }
                p=reinterpret_cast<const uint8_t*>(v+g->vertices);
                for (unsigned i=0;i<g->batches;i++) {
                    auto b=reinterpret_cast<const pc_batch*>(p);
                    auto indices=reinterpret_cast<const uint16_t*>(b+1);
                    p+=sizeof *b+((b->count*2+3)&~3u);
                    if (!pass) continue;
                    Image tex;
                    if (packedTexture(vw_texture(b),rgba8,tex.w,tex.h)) tex.pixels=rgba8;
                    for (unsigned k=0;k<b->count;k+=3)
                        triangle(vertices[indices[k]],vertices[indices[k+1]],vertices[indices[k+2]],b->color,tex);
                    tex.pixels=nullptr;
                }
            }
        }
        return true;
    }
#endif
    bool outfit(const Label& l) {
        const float* points[5]{};
        const dff_geometry* meshes[5]{};
        uint8_t* swatch[5]{};
        // Use one shared projection for all five skinned parts.
        for (int pass=0;pass<2;pass++) {
            if (pass) begin(l.zoom);
            for (int i=0;i<5;i++) {
                if (!pass) meshes[i]=playerPart(i,points[i],swatch[i]);
                if (!meshes[i]) return false;
                const auto& g=*meshes[i];
                mem::Scratch scratch;
                auto* v=static_cast<Vertex*>(scratch.alloc(g.vertex_count*sizeof(Vertex)));
                if (!v) return false;
                for (unsigned j=0;j<g.vertex_count;j++) {
                    const float* p=points[i]+j*3;
                    project(v[j],pass,p[0],p[1],p[2],g.uvs[j*2],g.uvs[j*2+1]);
                }
                if (!pass) continue;
                Image tex;
                tex.w=tex.h=OutfitSide;
                tex.pixels=swatch[i];
                const uint8_t white[]={255,255,255};
                for (unsigned j=0;j<g.triangle_count;j++) {
                    const auto* t=g.triangles+4*j;
                    if (t[0]<g.vertex_count && t[1]<g.vertex_count && t[2]<g.vertex_count)
                        triangle(v[t[0]],v[t[1]],v[t[2]],white,tex);
                }
                tex.pixels=nullptr;
            }
        }
        return true;
    }
    bool render(original_world& world,const Label& l,const ide_object& obj,const dff_model& m) {
        bool vehicle=l.model>=400 && l.model<=611;
        unsigned wheel=m.geometry_count;
        if (vehicle) for (unsigned i=0;i<m.atomic_count;i++) {
            auto a=m.atomics[i];
            if (a.frame<m.frame_count && !strcmp(m.frames[a.frame].name,"wheel")) wheel=a.geometry;
        }
        const bool wheels=wheel<m.geometry_count;
        for (int pass=0;pass<2;pass++) {
            if (pass) {
                if (left>right) return false;
                begin(l.zoom);
            }
            for (unsigned i=0;i<m.atomic_count+(wheels ? m.frame_count : 0);i++) {
                bool dummy=i>=m.atomic_count;
                auto atom=dummy ? dff_atomic{i-m.atomic_count,wheel} : m.atomics[i];
                if (atom.frame>=m.frame_count || atom.geometry>=m.geometry_count) continue;
                auto name=m.frames[atom.frame].name;
                if (dummy && (strncmp(name,"wheel_",6) || !strstr(name,"_dummy"))) continue;
                if (!dummy && wheels && atom.geometry==wheel) continue;
                if (strstr(name,"_dam") || strstr(name,"_vlo") || !strncmp(name,"extra",5)) continue;
                auto& g=m.geometries[atom.geometry];
                mem::Scratch scratch;
                auto* vertices=static_cast<Vertex*>(scratch.alloc(sizeof(Vertex)*g.vertex_count));
                if (!vertices) return false;
                for (unsigned j=0;j<g.vertex_count;j++) {
                    auto p=g.vertices+3*j;
                    float x=p[0],y=p[1],z=p[2];
                    if (dummy && name[6]=='l') x=-x;
                    // Skinned vertices are in root bone space, not pelvis space.
                    int f=g.skin && m.frame_count>1 ? 1 : atom.frame;
                    for (unsigned k=0;unsigned(f)<m.frame_count && k<m.frame_count;k++) {
                        auto& frame=m.frames[f];
                        if (frame.parent<0) break;
                        auto r=frame.rot;
                        float xx=x*r[0]+y*r[3]+z*r[6]+frame.pos[0];
                        float yy=x*r[1]+y*r[4]+z*r[7]+frame.pos[1];
                        z=x*r[2]+y*r[5]+z*r[8]+frame.pos[2];
                        x=xx; y=yy; f=frame.parent;
                    }
                    project(vertices[j],pass,x,y,z,g.uvs ? g.uvs[2*j] : 0,g.uvs ? g.uvs[2*j+1] : 0);
                }
                if (!pass) continue;
                for (unsigned j=0;j<g.material_count;j++) {
                    auto& mat=g.materials[j];
                    const auto* c=mat.rgba;
                    if (c[3]<80) continue;
                    bool primary=vehicle && c[0]==60 && c[1]==255 && !c[2];
                    bool trim=vehicle && c[0]==255 && !c[1] && c[2]==175;
                    Image tex;
                    if (primary || trim) {
                        auto paint=pc_car::previewPaint(primary ? l.primary : l.secondary);
                        static const uint8_t neutral[]={195,198,205};
                        c=paint ? paint : neutral;
                    } else if (vehicle && c[3]<255 && c[0]>200 && c[1]>200 && c[2]>200) {
                        static constexpr uint8_t window[]={86,96,108};
                        c=window;
                    } else if (*mat.texture && g.uvs)
                        original_world_load_texture(&world,obj.txd,mat.texture,&tex.pixels,&tex.w,&tex.h);
                    for (unsigned k=0;k<g.triangle_count;k++) {
                        auto t=g.triangles+4*k;
                        if (t[3]!=j || t[0]>=g.vertex_count || t[1]>=g.vertex_count || t[2]>=g.vertex_count) continue;
                        triangle(vertices[t[0]],vertices[t[1]],vertices[t[2]],c,tex);
                    }
                }
            }
        }
        return true;
    }
};

struct Entry {
    GLuint texture{};
    bool used{},visible{};
    unsigned style{},model{};
    float rotation[3]{},zoom{};
    int primary{},secondary{};
    char name[66]{};
    bool matches(const Label& l) const {
        if (!used || style!=l.style) return false;
        if (style==4) return !strcasecmp(name,l.text);
        return model==l.model && zoom==l.zoom && primary==l.primary && secondary==l.secondary &&
               !memcmp(rotation,l.rotation,sizeof rotation);
    }
    void reset() {
        if (texture) glDeleteTextures(1,&texture);
        *this={};
    }
    void upload(int w,int h,const void* pixels) {
        glGenTextures(1,&texture);
        if (!texture) return;
        glBindTexture(GL_TEXTURE_2D,texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    }
    void load(original_world& world,const Label& l) {
        reset();
        used=visible=true; style=l.style;
        if (style==4) {
            strcpy(name,l.text);
            Image sprite;
            if (sprite.sprite(world,name)) {
                if (sprite.w<=Side && sprite.h<=Side) upload(sprite.w,sprite.h,sprite.pixels);
                else {
                    mem::Scratch scratch;
                    auto pixels=static_cast<uint8_t*>(scratch.alloc(Side*Side*4));
                    if (!pixels) return;
                    for (int y=0;y<Side;y++) for (int x=0;x<Side;x++)
                        memcpy(pixels+4*(y*Side+x),sprite.pixels+4*((y*sprite.h/Side)*sprite.w+x*sprite.w/Side),4);
                    upload(Side,Side,pixels);
                }
            }
            return;
        }
        model=l.model; zoom=l.zoom; primary=l.primary; secondary=l.secondary;
        memcpy(rotation,l.rotation,sizeof rotation);
        ide_object obj{};
        dff_model mesh{};
        mem::Scratch scratch;
        void* storage=scratch.alloc(sizeof(Canvas));
        if (!storage) return;
        auto canvas=new(storage) Canvas(l);
        if (!model) {
            if (canvas->outfit(l)) upload(Side,Side,canvas->rgba);
            else reset();
            return;
        }
        auto& source=model>=300 && model<=311 ? pc_weapons::multiplayerAssets() : world;
        if (definition(world,model,obj) && original_world_load_vehicle_mesh(&source,&obj,&mesh,&canvas->bounds)) {
            auto& textures=model>=300 && model<=302 ? world : source;
            if (canvas->render(textures,l,obj,mesh)) upload(Side,Side,canvas->rgba);
            dff_free_model(&mesh);
        }
#if defined(__vita__) || defined(__3DS__)
        else if (canvas->packed(l)) upload(Side,Side,canvas->rgba);
#endif
    }
} cache[24];

// Script bindings outlive individual HUD draws. Never evict a bound sprite
// to make room for a multiplayer preview. Duplicate bindings share one upload.
constexpr int Slots=scm::SpriteCommands::Slots;
Entry scriptCache[Slots];
Entry* bound[Slots]{};
bool rebuildScripts=false;

Entry* lookup(const Label& label) {
    for (auto& e:cache) if (e.matches(label)) return &e;
    return nullptr;
}
void loadVisible(original_world& world,const Label& next) {
    Entry* slot=nullptr;
    for (auto& e:cache) if (!e.visible) {
        slot=&e;
        if (!e.used) break;
    }
    if (slot) slot->load(world,next);
}
}

void scriptTextures(original_world& world,scm::SpriteCommands& queue,unsigned* textures) {
    if (queue.dirty || rebuildScripts) {
        // Match retained textures before reclaiming slots for new dictionaries.
        for (auto& e:scriptCache) e.visible=false;
        int next=-1;
        queue.dirty=rebuildScripts=false;
        for (int i=0;i<Slots;i++) {
            auto& b=queue.bindings[i];
            bound[i]=nullptr;
            b.changed=b.preload=false;
            if (!b.name[0]) continue;
            char key[35];
            snprintf(key,sizeof key,"%s:%s",b.dictionary,b.name);
            for (auto& e:scriptCache) if (e.used && !strcasecmp(e.name,key)) {
                bound[i]=&e;
                e.visible=true;
                break;
            }
            if (!bound[i]) {
                b.preload=true;
                if (next<0) next=i;
            }
        }
        for (auto& e:scriptCache) if (e.used && !e.visible) e.reset();
        // One new TXD upload per HUD tick. Visible requests take priority.
        for (int i=0;i<queue.count;i++) {
            int slot=queue.draws[i].slot;
            if (slot && queue.bindings[slot-1].preload) { next=slot-1; break; }
        }
        if (next>=0) {
            const auto& b=queue.bindings[next];
            Label l{};
            l.style=4;
            snprintf(l.text,sizeof l.text,"%s:%s",b.dictionary,b.name);
            for (auto& e:scriptCache) if (!e.used) {
                e.load(world,l);
                for (int i=0;i<Slots;i++) {
                    auto& other=queue.bindings[i];
                    if (!other.preload) continue;
                    if (!strcmp(other.dictionary,b.dictionary) && !strcmp(other.name,b.name)) {
                        other.preload=false;
                        bound[i]=&e;
                    } else queue.dirty=true;
                }
                break;
            }
        }
    }
    for (int i=0;i<Slots;i++) textures[i+1]=bound[i] ? bound[i]->texture : 0;
}

void clear() {
    for (auto& e:cache) e.reset();
    for (auto& e:scriptCache) e.reset();
    for (auto& slot:bound) slot=nullptr;
    rebuildScripts=true;
}
void update(original_world& world,const mp::Session& session) {
    for (auto& e:cache) e.visible=false;
    const Label* next=nullptr;
    for (int i=0;i<session.labels.size();i++) {
        const auto& l=session.labels[i];
        if (l.id<0 || !l.image() || l.right<=0 || l.bottom<=0 ||
            (l.style==4 && strlen(l.text)>=sizeof cache[0].name)) continue;
        if (auto e=lookup(l)) e->visible=true;
        else if (!next) next=&l;
    }
    // Pin visible entries before evicting, and limit misses to one per tick.
    if (!next) return;
    loadVisible(world,*next);
}
void draw(const Label& l,float x,float y,float w,float h,unsigned rgb) {
    auto e=lookup(l);
    auto quad=[&] {
        glBegin(GL_QUADS);
        glTexCoord2f(0,0); glVertex2f(x,y);
        glTexCoord2f(1,0); glVertex2f(x+w,y);
        glTexCoord2f(1,1); glVertex2f(x+w,y+h);
        glTexCoord2f(0,1); glVertex2f(x,y+h);
        glEnd();
    };
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    if (l.style==5 && (l.background>>24)) {
        unsigned b=l.background;
        glColor4ub(b,b>>8,b>>16,b>>24);
        quad();
    }
    if (e && e->texture) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,e->texture);
        glColor4ub(rgb>>16,rgb>>8,rgb,l.colour>>24);
        quad();
        glDisable(GL_TEXTURE_2D);
    }
    glColor4ub(255,255,255,255);

}
}
