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

    bool load(int id,dff_model& mesh) {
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
                if (fabs(g.vertices[j])>4096) return false;
            if (id<0) continue;
            auto* skin=g.skin;
            if (!skin || !skin->num_bones || skin->num_bones>N || mesh.hanim_count!=skin->num_bones) return false;
            for (unsigned j=0;j<skin->num_bones*16;j++)
                if (!(fabs(skin->inv_matrices[j])<=16)) return false;
            for (unsigned j=0;j<g.vertex_count*4;j++)
                if (!(skin->weights[j]>=0 && skin->weights[j]<=1) ||
                    (skin->weights[j] && skin->indices[j]>=skin->num_bones)) return false;
        }
        length=m.size[1];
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

struct ServerObject {
    int id{};
    dff_model mesh{};
    GLuint textures[16]{};
    void clear() {
        if (id) glDeleteTextures(16,textures);
        dff_free_model(&mesh);
        *this={};
    }
    bool load(int model) {
        id=model;
        CustomAsset asset;
        if (!asset.load(id,mesh)) return false;
        unsigned k=0;
        for (unsigned i=0;i<mesh.geometry_count;i++) {
            const auto& g=mesh.geometries[i];
            for (unsigned j=0;j<g.material_count;j++,k++) {
                auto name=g.materials[j].texture;
                if (!*name) continue;
                Image image;
                if (!g.uvs || !asset.image(name,image)) return false;
                glGenTextures(1,textures+k);
                glBindTexture(GL_TEXTURE_2D,textures[k]);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,image.w,image.h,0,GL_RGBA,GL_UNSIGNED_BYTE,image.data);
                if (!textures[k] || glGetError()!=GL_NO_ERROR) return false;
            }
        }
        return true;
    }
} serverObjects[ObjectSlots];
bool rejected[mp::Downloads::Capacity];
int serverHour;
}

void mp_game::clearObjects() {
    for (auto& o:serverObjects) o.clear();
    memset(rejected,0,sizeof rejected);
}

void mp_game::streamObjects(const mp_placement* list,int count,float x,float y,float z,int hour) {
    serverHour=hour;
    const auto& dl=modelSession().downloads;
    ServerObject* available=nullptr;
    bool pinned[ObjectSlots]{};
    float best=1e30f;
    int wanted=-1;
    for (int i=0;i<count;i++) {
        const auto& p=list[i];
        if (!p.custom) continue;
        float dx=p.matrix[12]-x,dy=-p.matrix[14]-y,dz=p.matrix[13]-z;
        float d=dx*dx+dy*dy+dz*dz;
        if (d>p.distance*p.distance) continue;
        int k=dl.index(p.custom);
        if (k<0 || rejected[k] || dl.models[k].ready!=3) continue;
        unsigned j=0;
        while (j<ObjectSlots && serverObjects[j].id!=p.custom) ++j;
        if (j<ObjectSlots) pinned[j]=true;
        else if (d<best) { best=d; wanted=k; }
    }
    if (wanted<0) return;
    for (unsigned i=0;i<ObjectSlots;i++) if (!pinned[i]) {
        available=&serverObjects[i];
        if (!available->id) break;
    }
    if (!available) return;
    available->clear();
    if (!available->load(dl.models[wanted].id)) {
        available->clear();
        rejected[wanted]=true;
    }
}

int mp_draw_custom(const mp_placement* p,const unsigned char* light) {
    static const unsigned char white[]={255,255,255};
    if (!light) light=white;
    const auto& dl=mp_game::modelSession().downloads;
    int index=dl.index(p->custom);
    if (index<0) return 1;
    const auto& m=dl.models[index];
    if (m.on!=m.off && (m.on<m.off ? serverHour<m.on || serverHour>=m.off :
                                     serverHour<m.on && serverHour>=m.off)) return 1;
    for (const auto& o:serverObjects) if (o.id==p->custom) {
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
            for (unsigned j=0;j<g.material_count;j++,k++) {
                const auto* mat=p->materials[k];
                GLuint tex=mat && mat->kind==2 ? mp_text_texture(mat) : o.textures[k];
                if (tex) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,tex); }
                else glDisable(GL_TEXTURE_2D);
                uint8_t rgba[4];
                auto c=mp_tint(mat,g.materials[j].rgba,rgba);
                glColor4ub(c[0]*light[0]/255,c[1]*light[1]/255,c[2]*light[2]/255,c[3]);
                glBegin(GL_TRIANGLES);
                for (unsigned t=0;t<g.triangle_count;t++) {
                    const auto* tri=g.triangles+t*4;
                    if (tri[3]!=j) continue;
                    for (int v=0;v<3;v++) {
                        auto pos=g.vertices+3*tri[v];
                        if (tex && g.uvs) glTexCoord2f(g.uvs[2*tri[v]],g.uvs[2*tri[v]+1]);
                        glVertex3f(pos[0],pos[2],-pos[1]);
                    }
                }
                glEnd();
            }
        }
        glPopMatrix();
        return 1;
    }
    return 0;
}
