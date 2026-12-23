#include "game/server_collision.h"
extern "C" {
#include "tools/portable/server_col.h"
#include "tools/portable/cluster.h"
}

// Shared desktop and handheld RenderWare loader. Never register server
// names in the original world's archives or the global texture dictionary.
namespace {
#ifdef __3DS__
constexpr unsigned ObjectSlots=4, FileMiB=2, TriangleLimit=4096;
#elif defined(__vita__)
constexpr unsigned ObjectSlots=8, FileMiB=4, TriangleLimit=10000;
#else
constexpr unsigned ObjectSlots=24, FileMiB=16, TriangleLimit=40000;
#endif
struct CustomAsset {
    mem::Scratch scratch;
    const uint8_t* dictionary{};
    unsigned length{},pixels{};

    bool load(int id,dff_model& mesh,bool geometryOnly=false) {
        const auto& session=mp_game::modelSession();
        const auto& dl=session.downloads;
        int slot=dl.index(id);
        if (slot<0) return false;
        const auto& m=dl.models[slot];
        if (m.ready!=3 || m.size[0]>FileMiB*1024*1024 || m.size[1]>FileMiB*1024*1024) return false;
        {
            mem::Scratch tmp;
            auto* data=static_cast<uint8_t*>(tmp.alloc(m.size[0]));
            if (!session.readModel(m,0,data) || !dff_parse_server_model(data,m.size[0],&mesh,TriangleLimit,TriangleLimit*2)) return false;
        }
        if (!mesh.geometry_count || mesh.geometry_count>16 || (id>0 && mesh.geometry_count!=1)) return false;
        unsigned triangles=0,materials=0;
        for (unsigned i=0;i<mesh.geometry_count;i++) {
            const auto& g=mesh.geometries[i];
            triangles+=g.triangle_count;
            materials+=g.material_count;
            if (!g.vertices || !g.triangles || !g.material_count || materials>16 ||
                triangles>TriangleLimit || g.vertex_count>65535) return false;
            for (unsigned j=0;j<g.triangle_count;j++) {
                auto t=g.triangles+4*j;
                if (t[0]>=g.vertex_count || t[1]>=g.vertex_count || t[2]>=g.vertex_count || t[3]>=g.material_count)
                    return false;
            }
            for (unsigned j=0;j<g.vertex_count*3;j++)
                if (!(fabs(g.vertices[j])<=4096)) return false;
            if (id<0) continue;
            auto* skin=g.skin;
            if (!skin || !skin->num_bones || skin->num_bones>N || mesh.hanim_count!=skin->num_bones) return false;
            for (unsigned j=0;j<skin->num_bones*16;j++)
                if (!(fabs(skin->inv_matrices[j])<=16)) return false;
            for (unsigned j=0;j<g.vertex_count*4;j++)
                if (!(skin->weights[j]>=0 && skin->weights[j]<=1) ||
                    (skin->weights[j] && skin->indices[j]>=skin->num_bones)) return false;
        }
        return geometryOnly || loadDictionary(m);
    }

    bool loadDictionary(const mp::Downloads::Model& m) {
        const auto& session=mp_game::modelSession();
        length=m.size[1];
        if (length>FileMiB*1024*1024) return false;
        auto* bytes=static_cast<uint8_t*>(scratch.alloc(length));
        if (!session.readModel(m,1,bytes)) return false;
        dictionary=bytes;
        txd_texture first{};
        return txd_get(dictionary,length,0,&first);
    }

    bool image(const char* name,Image& image) {
        txd_texture t{};
        for (int i=0;i<128 && txd_get(dictionary,length,i,&t);i++) {
            if (strcasecmp(t.name,name)) continue;
            if (t.width>2048 || t.height>2048) return false;
            unsigned level=0;
            while (level+1<t.level_count && level<8 &&
                   (unsigned(t.width>>level)>FileMiB*128 || unsigned(t.height>>level)>FileMiB*128)) ++level;
            pixels+=unsigned(t.width>>level)*unsigned(t.height>>level);
            return pixels<=FileMiB*262144 && txd_decode(&t,level,&image.data,&image.w,&image.h);
        }
        return false;
    }
};

static_assert(ObjectSlots<=col::ServerSlots);

// Generate a reduced index list outside the draw call. Keep original UVs
// and material assignments, even where coincident vertices have seams.
void buildLod(const dff_geometry& g,cluster_result& lod) {
    if (g.triangle_count<128 || g.triangle_count>8192 || g.vertex_count>12288) return;
    mem::Scratch temp;
    auto* vertices=static_cast<cluster_vertex*>(temp.alloc(sizeof(cluster_vertex)*g.vertex_count));
    auto* faces=static_cast<cluster_face*>(temp.alloc(sizeof(cluster_face)*g.triangle_count));
    if (!vertices || !faces) return;
    for (unsigned i=0;i<g.vertex_count;i++) {
        const auto* v=g.vertices+i*3;
        vertices[i]={v[0],v[1],v[2]};
    }
    unsigned present=0;
    for (unsigned i=0;i<g.triangle_count;i++) {
        const auto* t=g.triangles+4*i;
        faces[i]={t[0],t[1],t[2],t[3]};
        present|=1u<<t[3];
    }
    if (!cluster_decimate(vertices,g.vertex_count,faces,g.triangle_count,g.triangle_count/2,&lod)) return;
    unsigned retained=0;
    for (size_t i=0;i<lod.count;i++) retained|=1u<<faces[lod.kept[i]].material;
    if (!lod.representatives || retained!=present || lod.count<g.triangle_count/5)
        cluster_free(&lod);
}

static bool uploadImage(GLuint& texture,const Image& image) {
    glGenTextures(1,&texture);
    if (!texture) return false;
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,image.w,image.h,0,GL_RGBA,GL_UNSIGNED_BYTE,image.data);
    return glGetError()==GL_NO_ERROR;
}

// SetObjectMaterial sends its source model as a 16-bit field. A negative
// simple model identifies a private TXD even if its DFF was never placed.
struct ServerMaterial {
    int model{};
    char name[64]{};
    GLuint texture{};
    unsigned used{};
    bool pending{};
    void clear() {
        if (texture) glDeleteTextures(1,&texture);
        *this={};
    }
};
ServerMaterial overrides[ObjectSlots];
unsigned materialTick;
struct ServerObject {
    int id{};
    dff_model mesh{};
    GLuint textures[16]{};
    bool textured{};
    unsigned nextLod{};
    cluster_result lod[16]{};
    void clear() {
        for (auto& l:lod) cluster_free(&l);
        if (id) glDeleteTextures(16,textures);
        dff_free_model(&mesh);
        *this={};
    }
    bool geometry(int model) {
        id=model;
        CustomAsset asset;
        return asset.load(id,mesh,true);
    }
    bool upload(const mp::Downloads::Model& model) {
        CustomAsset asset;
        if (!asset.loadDictionary(model)) return false;
        unsigned k=0;
        for (unsigned i=0;i<mesh.geometry_count;i++) {
            const auto& g=mesh.geometries[i];
            for (unsigned j=0;j<g.material_count;j++,k++) {
                auto name=g.materials[j].texture;
                if (!*name) continue;
                Image image;
                if (!g.uvs || !asset.image(name,image)) return false;
                if (!uploadImage(textures[k],image)) return false;
            }
        }
        return true;
    }
} serverObjects[ObjectSlots];
std::bitset<mp::Downloads::Capacity> rejected;
int serverHour,blockedKey=-1;
unsigned blockedSpace;
struct ServerCollision {
    int id{},record=-1;
    worldcol_entry data{};
    void clear(unsigned slot) {
        if (record>=0) col::bindServerModel(slot,nullptr,0);
        free(data.record);
        *this={};
    }
} physics[col::ServerSlots];
std::bitset<mp::Downloads::Capacity> noCollisionData;

}

void mp_game::clearObjects() {
    for (auto& o:serverObjects) o.clear();
    for (auto& entry:overrides) entry.clear();
    for (unsigned i=0;i<col::ServerSlots;++i) physics[i].clear(i);
    blockedKey=-1;
    noCollisionData.reset();
    rejected.reset();
}

static bool useLod(const ServerObject& o,unsigned i,float distance2) {
    double threshold=fmax(42.0,6.0*o.mesh.geometries[i].sphere[3]);
    return o.lod[i].count && distance2>threshold*threshold;
}

unsigned mp_game::customTriangles(int id,float distance) {
    unsigned count=0;
    for (const auto& o:serverObjects) if (o.id==id && o.textured)
        for (unsigned i=0;i<o.mesh.geometry_count;i++)
            count+=useLod(o,i,distance*distance) ? o.lod[i].count : o.mesh.geometries[i].triangle_count;
    return count;
}

static bool inHours(const mp::Downloads::Model& m);

int mp_game::customCollision(int id) {
    const auto& dl=modelSession().downloads;
    int key=dl.index(id);
    if (key<0 || !inHours(dl.models[key])) return HiddenModel;
    if (rejected[key]) return -1;
    for (const auto& c:physics) if (c.id==id) return c.record;
    return -1;
}

static float focusX,focusY,focusZ;
static bool inHours(const mp::Downloads::Model& m) {
    return m.on==m.off || (m.on<m.off ? serverHour>=m.on && serverHour<m.off :
                                         serverHour>=m.on || serverHour<m.off);
}

// Keep collision independent of mesh, texture and LOD eviction. The list
// contains scene objects only, never decorative pickups or cash drops.
mp_game::CollisionUpdate mp_game::streamCollision(const mp_placement* list,int count,
        float x,float y,float z,int hour,float vx,float vy,bool destination) {
    CollisionUpdate result{serverHour!=hour,false};
    serverHour=hour;
    const auto& session=modelSession();
    const auto& dl=session.downloads;
    struct Candidate { int key,slot; float score; };
    Candidate wanted[col::ServerSlots];
    unsigned n=0;
    // Sweep up to one second ahead, keeping the current support first.
    const float lead=fminf(1.f,48.f/fmaxf(1.f,hypotf(vx,vy)));
    vx*=lead; vy*=lead;
    const float len2=vx*vx+vy*vy;
    for (int i=0;i<count;++i) {
        const auto& p=list[i];
        if (!p.custom) continue;
        int key=dl.index(p.custom);
        if (key<0 || rejected[key] || noCollisionData[key] || !inHours(dl.models[key])) continue;
        float dx=p.matrix[12]-x,dy=-p.matrix[14]-y,dz=p.matrix[13]-z;
        float t=len2>0 ? fminf(1,fmaxf(0,(dx*vx+dy*vy)/len2)) : 0;
        int slot=-1;
        for (unsigned j=0;j<col::ServerSlots;++j)
            if (physics[j].id==p.custom) { slot=int(j); break; }
        float radius=slot<0 ? 0 : physics[slot].data.radius/16.f;
        const float lateral=fmaxf(0,hypotf(dx-t*vx,dy-t*vy)-radius);
        const float vertical=destination ? 0 : fmaxf(0,fabsf(dz)-radius);
        if (lateral>64 || vertical>64) continue;
        float score=lateral*lateral+vertical*vertical+100*t*t;
        if (dz<=0 && dz>=-4-radius) score*=.5f;
        if (slot>=0) score=score*.8f-.01f;
        unsigned pos=0;
        while (pos<n && wanted[pos].key!=key) ++pos;
        if (pos<n && wanted[pos].score<=score) continue;
        if (pos==col::ServerSlots) {
            if (wanted[n-1].score<=score) continue;
            --pos;
        } else if (pos==n) ++n;
        while (pos && wanted[pos-1].score>score) { wanted[pos]=wanted[pos-1]; --pos; }
        wanted[pos]={key,slot,score};
    }

    // Reserve existing candidates before admitting new records. A model
    // displaced by the byte limit must not trigger another read every tick.
    bool keep[col::ServerSlots]{},reserved[col::ServerSlots]{};
    for (unsigned i=0;i<n;++i) if (wanted[i].slot>=0) reserved[wanted[i].slot]=true;
    // Bound disk work even when several large DFFs share a destination.
    constexpr unsigned maxFile=FileMiB*1024*1024;
    unsigned used=0,reads=destination ? 4 : 1,readBytes=0;
    for (unsigned i=0;i<col::ServerSlots;++i) if (!reserved[i] && physics[i].id) {
        physics[i].clear(i);
        result.changed=true;
    }
    for (unsigned i=0;i<n;++i) {
        auto& w=wanted[i];
        const auto& m=dl.models[w.key];
        if (w.slot>=0) {
            const auto bytes=physics[w.slot].data.length;
            if (bytes>col::ServerBytes-used) break;
            used+=bytes;
            keep[w.slot]=true;
            continue;
        }
        if (blockedKey==w.key && blockedSpace==col::ServerBytes-used) break;
        if (m.size[0]>maxFile) { noCollisionData.set(w.key); continue; }
        if (!reads || m.ready!=3 || m.size[0]>maxFile-readBytes) {
            if (destination && w.score<=64) result.pending=true;
            continue;
        }
        --reads;
        mem::Scratch tmp;
        readBytes+=m.size[0];
        auto* data=static_cast<uint8_t*>(tmp.alloc(m.size[0]));
        if (!data) break;
        size_t length=0;
        const auto* chunk=session.readModel(m,0,data) ?
            dff_collision_chunk(data,m.size[0],&length) : nullptr;
        worldcol_entry entry{};
        if (!chunk || !worldcol_parse_server(chunk,length,&entry) || !entry.record ||
            entry.length>col::ServerBytes) {
            free(entry.record);
            noCollisionData.set(w.key);
            continue;
        }
        if (entry.length>col::ServerBytes-used) {
            blockedKey=w.key;
            blockedSpace=col::ServerBytes-used;
            free(entry.record);
            break;
        }
        unsigned victim=0;
        while (victim<col::ServerSlots && (keep[victim] || reserved[victim])) ++victim;
        if (victim==col::ServerSlots) { free(entry.record); break; }
        auto& c=physics[victim];
        c.data=entry;
        c.id=m.id;
        c.record=col::bindServerModel(victim,entry.record,entry.radius);
        if (c.record<0) { c.clear(victim); break; }
        keep[victim]=true;
        used+=entry.length;
        result.changed=true;
    }
    for (unsigned i=0;i<col::ServerSlots;++i) if (!keep[i] && physics[i].id) {
        physics[i].clear(i);
        result.changed=true;
    }
    return result;
}

unsigned mp_material_texture(const mp_material* mat) {
    if (!mat) return 0;
    if (mat->kind==2) return mp_text_texture(mat);
    if (mat->kind!=1 || mat->model<32768 || !*mat->texture) return 0;
    const int id=int(mat->model)-65536;
    if (id< -30000 || id> -1000) return 0;
    ServerMaterial* slot=nullptr;
    for (auto& e:overrides) {
        if (e.model==id && !strcasecmp(e.name,mat->texture)) {
            e.used=materialTick;
            return e.texture;
        }
        if (!slot || !e.model || (slot->model && materialTick-e.used>materialTick-slot->used))
            slot=&e;
    }
    // A miss only queues work. Never read the server cache during drawing.
    if (slot && (!slot->model || materialTick-slot->used>3)) {
        const auto& dl=mp_game::modelSession().downloads;
        const int k=dl.index(id);
        if (k<0 || dl.models[k].ready!=3) return 0;
        slot->clear();
        slot->model=id;
        slot->used=materialTick;
        slot->pending=true;
        memcpy(slot->name,mat->texture,sizeof slot->name);
    }
    return 0;
}

bool mp_game::streamObjects(const mp_placement* list,int count,float x,float y,float z,int hour) {
    ++materialTick;
    const bool timeChanged=serverHour!=hour;
    serverHour=hour;
    focusX=x; focusY=y; focusZ=z;
    const auto& dl=modelSession().downloads;
    // Rank distinct models, with a small eviction margin for resident ones.
    struct Candidate { int key,slot; float score; } wanted[ObjectSlots]{};
    unsigned n=0;
    for (int i=0;i<count;i++) {
        const auto& p=list[i];
        if (!p.custom) continue;
        float dx=p.matrix[12]-x,dy=-p.matrix[14]-y,dz=p.matrix[13]-z;
        float d=dx*dx+dy*dy+dz*dz;
        float range=fmaxf(48,p.distance+12);
        if (d>range*range) continue;
        int k=dl.index(p.custom);
        if (k<0 || rejected[k] || dl.models[k].ready!=3 || !inHours(dl.models[k])) continue;
        int slot=-1;
        for (unsigned j=0;j<ObjectSlots;j++) if (serverObjects[j].id==p.custom) { slot=int(j); break; }
        if (slot>=0) d*=.81f;
        unsigned pos=0;
        while (pos<n && wanted[pos].key!=k) ++pos;
        if (pos<n && wanted[pos].score<=d) continue;
        if (pos==ObjectSlots) {
            if (wanted[n-1].score<=d) continue;
            --pos;
        } else if (pos==n) ++n;
        while (pos && d<wanted[pos-1].score) { wanted[pos]=wanted[pos-1]; --pos; }
        wanted[pos]={k,slot,d};
    }
    bool pinned[ObjectSlots]{};
    for (unsigned i=0;i<n;i++) if (wanted[i].slot>=0) pinned[wanted[i].slot]=true;
    // Split DFF/COL parsing, TXD upload and LOD generation across ticks.
    for (unsigned i=0;i<n;i++) {
        const auto& w=wanted[i];
        if (w.slot>=0) {
            auto& o=serverObjects[w.slot];
            if (o.textured) continue;
            if (o.upload(dl.models[w.key])) { o.textured=true; return timeChanged; }
            rejected[w.key]=true;
            o.clear();
            return true;
        }
        unsigned victim=0;
        for (unsigned j=0;j<ObjectSlots;j++) if (!pinned[j]) {
            victim=j;
            if (!serverObjects[j].id) break;
        }
        auto& o=serverObjects[victim];
        o.clear();
        if (!o.geometry(dl.models[w.key].id)) {
            o.clear();
            rejected[w.key]=true;
        }
        return true;
    }
    for (auto& e:overrides) if (e.pending) {
        e.pending=false;
        const int k=dl.index(e.model);
        if (k<0 || materialTick-e.used>3) { e.clear(); continue; }
        CustomAsset source;
        Image img;
        if (source.loadDictionary(dl.models[k]) && source.image(e.name,img) &&
            !uploadImage(e.texture,img)) {
            glDeleteTextures(1,&e.texture);
            e.texture=0;
        }
        // Keep failed lookups cached as well, until eviction or world change.
        return timeChanged;
    }
    for (unsigned i=0;i<n;i++) {
        auto& o=serverObjects[wanted[i].slot];
        if (o.nextLod<o.mesh.geometry_count) {
            unsigned j=o.nextLod++;
            buildLod(o.mesh.geometries[j],o.lod[j]);
            break;
        }
    }
    return timeChanged;
}

// CObjectPool::Create uses NoModelFile when loading a registered DFF
// fails. Keep the normal base while streaming or if the pack lacks it.
int mp_custom_fallback(const mp_placement* p) {
    if (!p->custom) return p->model;
    int index=mp_game::modelSession().downloads.index(p->custom);
    return index>=0 && rejected[index] ? 18631 : p->model;
}

int mp_draw_custom(const mp_placement* p,const unsigned char* light,void* view) {
    static const unsigned char white[]={255,255,255};
    if (!light) light=white;
    const auto& dl=mp_game::modelSession().downloads;
    int index=dl.index(p->custom);
    if (index<0) return 1;
    const auto& m=dl.models[index];
    if (!inHours(m)) return 1;
    float dx=p->matrix[12]-focusX,dy=-p->matrix[14]-focusY,dz=p->matrix[13]-focusZ;
    for (const auto& o:serverObjects) if (o.id==p->custom && o.textured) {
        glPushMatrix();
#ifdef __3DS__
        double transform[16];
        for (int i=0;i<16;i++) transform[i]=p->matrix[i];
        glMultMatrixd(transform);
#else
        glMultMatrixf(p->matrix);
#endif
        unsigned k=0;
        for (unsigned i=0;i<o.mesh.geometry_count;i++) {
            const auto& g=o.mesh.geometries[i];
            const auto& lod=o.lod[i];
            bool far=useLod(o,i,dx*dx+dy*dy+dz*dz);
            for (unsigned j=0;j<g.material_count;j++,k++) {
                const auto* mat=p->materials[k];
                GLuint tex=mp_material_texture(mat);
                const bool stock=!tex && mat && mp_bind_stock_material(view,mat);
                if (!tex && !stock) tex=o.textures[k];
                if (tex) glBindTexture(GL_TEXTURE_2D,tex);
                if (tex || stock) glEnable(GL_TEXTURE_2D);
                else glDisable(GL_TEXTURE_2D);
                uint8_t rgba[4];
                auto c=mp_tint(mat,g.materials[j].rgba,rgba);
                glColor4ub(c[0]*light[0]/255,c[1]*light[1]/255,c[2]*light[2]/255,c[3]);
                pc_mesh::Triangles batch((tex || stock) && g.uvs);
                for (unsigned t=0;t<(far ? lod.count : g.triangle_count);t++) {
                    const auto* tri=g.triangles+4*(far ? lod.kept[t] : t);
                    if (tri[3]!=j) continue;
                    for (int v=0;v<3;v++) {
                        auto pos=g.vertices+3*tri[v];
                        if ((tex || stock) && g.uvs) batch.uv(g.uvs+2*tri[v]);
                        if (far) {
                            auto& r=lod.representatives[tri[v]];
                            batch.vertex(r.x,r.z,-r.y);
                        } else batch.vertex(pos[0],pos[2],-pos[1]);
                    }
                }
                batch.end();
            }
        }
        glPopMatrix();
        return 1;
    }
    return 0;
}
