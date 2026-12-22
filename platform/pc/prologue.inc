// CCutsceneMgr::SetupCutsceneToStart. Each .cut model has its own root
// animation relative to the scene offset, including duplicates of a prop.
namespace {
struct CastMember {
    animstore::Clip* clip{};
    anim::Player actor{};
    Part part{};
    anim::Skeleton rig{};
    anim::Node nodes[N]{};
    s32 bind[N*12]{},positions[N*3]{};
    GLuint textures[16]{};
    char names[16][128]{};
    bool cj{},skinned{},vehicle{};
};
CastMember* castMembers[16]{};
unsigned castCount;

void loadSceneModel(CastMember& member,const char* model) {
    char dff[32],txd[32];
    snprintf(dff,sizeof dff,"%s.dff",model);
    snprintf(txd,sizeof txd,"%s.txd",model);
    auto& part=member.part;
    auto loadDictionary=[&](const uint8_t* data,size_t size,bool generic) {
        txd_texture t{};
        int j=0;
        while (j<16 && member.textures[j]) ++j;
        for (int n=0;j<16 && txd_get(data,size,n,&t);++n) {
            if (generic) {
                bool needed=false;
                for (unsigned k=0;k<part.model.geometry_count;k++) {
                    const auto& g=part.model.geometries[k];
                    for (unsigned a=0;a<g.material_count;a++)
                        if (!strcasecmp(g.materials[a].texture,t.name)) needed=true;
                }
                if (!needed || !strcasecmp(t.name,"vehiclegrunge256")) continue;
            }
            bool duplicate=false;
            for (int k=0;k<j;k++) if (!strcasecmp(member.names[k],t.name)) duplicate=true;
            if (duplicate) continue;
            Image img;
            if (!txd_decode(&t,0,&img.data,&img.w,&img.h)) continue;
            snprintf(member.names[j],sizeof member.names[j],"%s",t.name);
            glGenTextures(1,&member.textures[j]);
            glBindTexture(GL_TEXTURE_2D,member.textures[j]);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,img.w,img.h,0,GL_RGBA,GL_UNSIGNED_BYTE,img.data);
            ++j;
        }
    };
    auto loadArchive=[&](const char* path,const char* fallback) {
        FILE* f=files::open(path,"rb");
        if (!f) return;
        mem::Scratch scratch;
        uint8_t header[8];
        size_t size=0,n=0;
        img_entry* index=nullptr;
        if (fread(header,1,8,f)==8 && img_index_size(header,8,&size) && size>=8 && size<=2*1024*1024) {
            auto* data=(uint8_t*)scratch.alloc(size);
            rewind(f);
            if (data && fread(data,1,size,f)==size) img_parse_index(data,size,&index,&n);
        }
        for (size_t i=0;i<n;i++) {
            const auto& e=index[i];
            const bool mesh=!fallback && !strcasecmp(e.name,dff);
            if (!mesh && strcasecmp(e.name,fallback ? fallback : txd)) continue;
            if (!e.size || e.size>512*1024 || fseeko(f,e.offset,SEEK_SET)) continue;
            auto* data=(uint8_t*)scratch.alloc(e.size);
            if (!data || fread(data,1,e.size,f)!=e.size) continue;
            if (mesh) {
                if (!part.model.geometries) dff_parse_model(data,e.size,&part.model);
                continue;
            }
            loadDictionary(data,e.size,false);
        }
        img_free(index);
        fclose(f);

    };
    loadArchive("game:/models/cutscene.img",nullptr);
    if (!part.model.geometry_count) return;
    const bool car=!strcasecmp(model,"cstaxi92") || !strcasecmp(model,"cscopcarla92");
    member.vehicle=car;
    if (car) {
        // The stock cstaxi92.txd is empty. Wheels, sign and interior
        // come from the normal vehicle dictionary.
        if (!strcasecmp(model,"cstaxi92")) loadArchive("game:/models/gta3.img","taxi.txd");
        mem::Scratch scratch;
        FILE* shared=files::open("game:/models/generic/vehicle.txd","rb");
        if (shared) {
            fseek(shared,0,SEEK_END);
            long length=ftell(shared);
            rewind(shared);
            if (length>0 && length<=4*1024*1024) {
                auto* bytes=(uint8_t*)scratch.alloc(length);
                if (bytes && fread(bytes,1,length,shared)==size_t(length)) loadDictionary(bytes,length,true);
            }
            fclose(shared);
        }
    }
    part.mesh=part.model.geometries;
    if (part.mesh->skin) {
        member.skinned=preparePart(part) &&
            makeSkeleton(part,member.rig,member.nodes,member.bind,member.positions);
        return;
    }

    // The taxi and patrol car are rigid atomics attached to animated frames.
    // Include untagged child frames (notably the fourth wheel) in the bind pose.
    const auto& m=part.model;
    if (!m.frame_count || m.frame_count>N) return;
    for (unsigned i=0;i<m.frame_count;i++) {
        const auto& frame=m.frames[i];
        if (frame.parent < -1 || frame.parent>=int(i)) return;
        int id=-1;
        for (unsigned j=0;j<m.hanim_count;j++)
            if (m.hanim[j].frame==i) id=m.hanim[j].id;
        if (car) id=pc_frame_tag(frame.name);
        member.nodes[i]={int16_t(frame.parent),int16_t(id)};
        for (int j=0;j<9;j++) member.bind[i*12+j]=lround(frame.rot[j]*4096);
        for (int j=0;j<3;j++) {
            member.positions[i*3+j]=lround(frame.pos[j]*4096);
            member.bind[i*12+9+j]=member.positions[i*3+j];
        }
    }
    member.rig={uint16_t(m.frame_count),member.nodes,nullptr,member.bind,member.positions,nullptr};
    if (!anim::prepare(&member.rig)) member.rig={};
}

void drawProp(CastMember& member,const s32* world,const unsigned char* light,bool glass) {
    const auto& model=member.part.model;
    GLfloat view[16];
    if (member.vehicle) glGetFloatv(GL_MODELVIEW_MATRIX,view);
    for (unsigned j=0;j<model.atomic_count;j++) {
        const auto& at=model.atomics[j];
        if (at.frame>=model.frame_count || at.geometry>=model.geometry_count) continue;
        const auto* m=world+12*at.frame;
        const auto& g=model.geometries[at.geometry];
        if (!g.vertices || !g.triangles) continue;
        pc_car::SurfaceLight surface{};
        if (member.vehicle && g.normals) {
            // Rigid props are transformed on the CPU. Include each animated
            // frame when projecting the eye and sun into the mesh's axes.
            float eye[16]{};
            for (int col=0;col<4;col++) for (int row=0;row<3;row++) {
                float value=col==3 ? view[12+row] : 0;
                for (int k=0;k<3;k++) value+=view[4*k+row]*(m[3*col+k]/4096.f);
                eye[4*col+row]=value;
            }
            surface.transform(eye);
        }
        GLuint bound=0;
        glDisable(GL_TEXTURE_2D);
        pc_mesh::Triangles batch(false,true);
        for (unsigned t=0;t<g.triangle_count;t++) {
            const auto* id=g.triangles+4*t;
            if (id[0]>=g.vertex_count || id[1]>=g.vertex_count || id[2]>=g.vertex_count) continue;
            if (id[3]>=g.material_count) continue;
            const auto& mat=g.materials[id[3]];
            if (member.vehicle && (mat.rgba[3]<240)!=glass) continue;
            // Cutscene cars store actual paint RGB, not IDE paint indices.
            const bool paint=member.vehicle && !strcasecmp(mat.texture,"vehiclegrunge256");
            const bool pane=glass && !strcasecmp(mat.texture,"vehiclegeneric256");
            GLuint tex=0;
            if (!paint && !pane && g.uvs && *mat.texture) for (int n=0;n<16 && member.textures[n];n++)
                if (!strcasecmp(member.names[n],mat.texture)) { tex=member.textures[n]; break; }
            if (tex!=bound) {
                batch.end();
                if (tex) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D,tex); }
                else glDisable(GL_TEXTURE_2D);
                bound=tex;
                batch=pc_mesh::Triangles(tex!=0,true);
            }
            const auto* c=mat.rgba;
            for (int k=0;k<3;k++) {
                if (member.vehicle && g.normals && (paint || pane))
                    surface.color(surface.sample(g.normals+3*id[k]),c,light,c[3]/255.f,pane,&batch);
                else batch.color(c[0]*light[0]/65025.f,c[1]*light[1]/65025.f,c[2]*light[2]/65025.f,c[3]/255.f);
                const auto* p=g.vertices+3*id[k];
                double v[3];
                for (int a=0;a<3;a++) v[a]=(m[9+a]+m[a]*p[0]+m[a+3]*p[1]+m[a+6]*p[2])/4096.;
                if (tex) batch.uv(g.uvs+2*id[k]);
                batch.vertex(v);
            }
        }
        batch.end();
    }
}

bool drawPrologue(const unsigned char light[3]) {
    float anchor[3];
    int time,fraction;
    if (!pc_scm::prologuePose(anchor,time,&fraction)) return false;
    pc_car::finish.begin();
    glPushMatrix();
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT);
#ifdef GL_ALPHA_TEST
    glDisable(GL_ALPHA_TEST);
#endif
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glTranslatef(anchor[0],anchor[2],-anchor[1]);
    glRotatef(-90,1,0,0);
    // Draw glass only after passengers and all opaque props.
    for (int pass=0;pass<2;pass++) {
        if (pass) glDepthMask(GL_FALSE);
        for (unsigned i=0;i<castCount;i++) {
            auto& member=*castMembers[i];
            if (!member.clip || (pass && !member.vehicle)) continue;
            glColor3ubv(light);
            glEnable(GL_TEXTURE_2D);
            anim::Local local[N],next[N];
            const anim::Local* poses[]={local,next};
            const s32 weights[]={4096-fraction,fraction};
            s32 world[N*12];
            auto& rig=member.cj ? skeleton : member.rig;
            anim::setTime(member.actor,time);
            anim::sampleLocal(&rig,member.actor,local);
            if (fraction) {
                anim::setTime(member.actor,time+1);
                anim::sampleLocal(&rig,member.actor,next);
            }
            anim::blendWorld(&rig,poses,weights,fraction ? 2 : 1,world);
            if (member.cj) {
                anim::shoulderBoneRotation(world,shoulders);
                for (int j=0;j<5;j++) drawPart(parts[j],textures[j==2 ? 0 : j],rig,world);
            } else if (member.skinned) drawPart(member.part,member.textures[0],rig,world);
            else drawProp(member,world,light,pass!=0);
        }
    }
    glDepthMask(GL_TRUE);
    glPopAttrib();
    glPopMatrix();
    return true;
}
}

void pc_scm::closeCast() {
    while (castCount) {
        auto* m=castMembers[--castCount];
        animstore::release(m->clip);
        glDeleteTextures(16,m->textures);
        mem::free(m->part.inverse);
#ifdef __3DS__
        m->part.indexed.release();
#endif
        mem::free(m->part.vertices);
        dff_free_model(&m->part.model);
        mem::free(m->rig.bindQ);
        m->~CastMember();
        mem::free(m);
    }
}

void pc_scm::loadCastMember(const char* scene,const char* model,const char* clip) {
    if (castCount>=16) return;
    int block=animstore::findBlock(scene);
    if (block<0) {
        char file[32];
        snprintf(file,sizeof file,"%s.ifp",scene);
        block=animstore::openArchive(file);
    }
    if (block<0) return;
    void* storage=mem::alloc(sizeof(CastMember),mem::TAG_MODEL);
    if (!storage) return;
    auto* m=new(storage) CastMember{};
    castMembers[castCount++]=m;
    m->clip=animstore::acquire(block,clip);
    if (!m->clip) return;
    m->cj=!strcasecmp(model,"csplay");
    if (!m->cj) loadSceneModel(*m,model);
    auto& rig=m->cj ? skeleton : m->rig;
    if (!rig.numBones || !anim::play(m->actor,&rig,animstore::entry(m->clip))) {
        animstore::release(m->clip);
        m->clip=nullptr;
    }
    m->actor.loop=m->actor.extractRoot=0;
}
