#include "platform/pc/police.h"
#include "platform/pc/radar.h"
extern "C" {
#include "platform/pc/hud.h"
#include "tools/portable/txd.h"
}
#include "game/player.h"
#include "game/hud_names.h"
#include "game/zones.h"
#include "mem/mem.h"
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr int Side=12,Tile=128,Size=Side*Tile;
constexpr float Tau=6.283185307f;
GLuint map,font;
// eRadarSprite indexes. The dictionary uses the original spelling of hostpital.
constexpr const char* iconNames[]={
    "", "", "centre", "", "north", "airYard", "ammugun", "barbers",
    "BIGSMOKE", "boatyard", "burgerShot", "bulldozer", "CATALINAPINK", "CESARVIAPANDO", "chicken", "CJ",
    "CRASH1", "diner", "emmetGun", "enemyAttack", "fire", "girlfriend", "hostpital", "LocoSyndicate",
    "MADDOG", "mafiaCasino", "MCSTRAP", "modGarage", "OGLOC", "pizza", "police", "propertyG",
    "propertyR", "race", "RYDER", "saveGame", "school", "qmark", "SWEET", "tattoo",
    "THETRUTH", "waypoint", "TorenoRanch", "triads", "triadsCasino", "tshirt", "WOOZIE", "ZERO",
    "dateDisco", "dateDrink", "dateFood", "truck", "cash", "Flag", "gym", "impound",
    "light", "runway", "gangB", "gangP", "gangY", "gangN", "gangG", "spray", "TORENO"
};
constexpr unsigned IconCount=sizeof iconNames/sizeof *iconNames;
GLuint icons[IconCount];
uint8_t* dictionary;
size_t dictionarySize;
int textureIndex;

int job,missing;
float range=180;
const img_entry* tiles[Side*Side];

void bindNew(GLuint& id) {
    glGenTextures(1,&id);
    glBindTexture(GL_TEXTURE_2D,id);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}

// Decode at most one additional texture alongside each radar tile.
void loadIcon() {
    txd_texture t{};
    while (dictionary && txd_get(dictionary,dictionarySize,textureIndex++,&t)) {
        if (strncasecmp(t.name,"radar_",6)) continue;
        for (unsigned id=1;id<IconCount;id++) {
            if (icons[id] || !*iconNames[id] || strcasecmp(t.name+6,iconNames[id])) continue;
            uint8_t* pixels=nullptr;
            uint16_t w,h;
            if (!txd_decode(&t,0,&pixels,&w,&h)) break;
            bindNew(icons[id]);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
            free(pixels);
            return;
        }
    }
    free(dictionary);
    dictionary=nullptr;
}

void loadFont(original_world& world) {
    uint8_t* data=nullptr;
    size_t length=0;
    if (!gamefiles_read_file(&world.files,"models/fonts.txd",&data,&length)) return;
    txd_texture t{};
    for (int i=0;txd_get(data,length,i,&t);i++) {
        if (strcasecmp(t.name,"font1")) continue;
        uint8_t* pixels=nullptr;
        uint16_t w,h;
        if (!txd_decode(&t,0,&pixels,&w,&h)) break;
        bindNew(font);
        glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        free(pixels);
        break;
    }
    free(data);
}

// Decode one original radar TXD per loading step. The single atlas lets
// bilinear filtering cross tile boundaries without seams or gameplay I/O.
void loadTile(original_world& world,int key) {
    mem::Scratch scratch;
    const auto* entry=tiles[key];
    uint8_t* data=entry ? (uint8_t*)scratch.alloc(entry->size) : nullptr;
    uint8_t* rgba=nullptr;
    uint16_t w=0,h=0;
    txd_texture tx{};
    if (data && gamefiles_read_range(&world.files,0,uint32_t(entry->offset),uint32_t(entry->offset>>32),
                                     entry->size,data) && txd_get(data,entry->size,0,&tx))
        txd_decode(&tx,0,&rgba,&w,&h);
    auto* rgb=(uint16_t*)scratch.alloc(Tile*Tile*2);
    if (!rgba || !w || !h) ++missing;
    if (rgb) {
        for (int y=0;y<Tile;y++) for (int x=0;x<Tile;x++) {
            uint16_t c=0x7519;
            if (rgba && w && h) {
                const uint8_t* p=rgba+4ull*((y*h/Tile)*unsigned(w)+x*w/Tile);
                c=((p[0]>>3)<<11)|((p[1]>>2)<<5)|(p[2]>>3);
            }
            rgb[y*Tile+x]=c;
        }
        glBindTexture(GL_TEXTURE_2D,map);
        glTexSubImage2D(GL_TEXTURE_2D,0,key%Side*Tile,key/Side*Tile,Tile,Tile,
                        GL_RGB,GL_UNSIGNED_SHORT_5_6_5,rgb);
    }
    free(rgba);
}

void disc(float x,float y,float r) {
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x,y);
    for (int i=0;i<=96;i++) {
        float a=i*Tau/96;
        glVertex2f(x+r*cosf(a),y+r*sinf(a));
    }
    glEnd();
}

void arrow(float size) {
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(0,-size);
    glVertex2f(size*.7f,size*.81f);
    glVertex2f(0,size*.51f);
    glVertex2f(-size*.7f,size*.81f);
    glEnd();
}

void markers(const original_world& world,float c,float s,float radius) {
    const auto& p=player::g;
    const auto& traces=pc_radar::traces();
    auto draw=[&](float wx,float wy,unsigned sprite,float size,bool nearby,scm::TextColour colour) {
        float dx=wx-p.x,dy=wy-p.y;
        float x=(dx*c-dy*s)*radius/range,y=-(dx*s+dy*c)*radius/range;
        const GLuint texture=sprite<IconCount ? icons[sprite] : 0;
        if (texture) size*=1.9f;
        float limit=radius-1.415f*(size+1);
        float d=x*x+y*y;
        if (!isfinite(d)) return;
        if (d>limit*limit) {
            if (nearby) return;
            float factor=limit/sqrtf(d);
            x*=factor; y*=factor;
        }
        if (texture) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,texture);
            glColor3ub(255,255,255);
            glBegin(GL_QUADS);
            glTexCoord2f(0,0); glVertex2f(x-size,y-size);
            glTexCoord2f(1,0); glVertex2f(x+size,y-size);
            glTexCoord2f(1,1); glVertex2f(x+size,y+size);
            glTexCoord2f(0,1); glVertex2f(x-size,y+size);
            glEnd();
            glDisable(GL_TEXTURE_2D);
        } else {
            glColor4ub(8,10,10,colour.a);
            glRectf(x-size-2,y-size-2,x+size+2,y+size+2);
            glColor4ub(colour.r,colour.g,colour.b,colour.a);
            glRectf(x-size,y-size,x+size,y+size);
        }
    };
    for (size_t i=0;i<world.landmark_count;i++) {
        const auto& l=world.landmarks[i];
        draw(l.x,l.y,l.sprite,6,true,scm::hudColour(4));
    }
    for (const auto& m:traces.slots) {
        if (!traces.visible(m) || !m.radius) continue;
        unsigned sprite=m.target==scm::ScriptRadar::Coord || m.target==scm::ScriptRadar::Contact ? m.handle : 0;
        draw(m.x,m.y,sprite,fminf(18,5.f*m.radius),m.shortRange && !(m.always && traces.zoom),m.tint());
    }
}

void radar(const pc_world_view& view,float dt) {
    const float yaw=view.yaw;
    const auto& p=player::g;
    float target=180+fminf(170,p.speed*5);
    const int zoom=pc_radar::traces().zoom;
    if (zoom>0) target=fminf(900,fmaxf(50,zoom));
    range+=(target-range)*fminf(1,fmaxf(0,dt)*3);
    constexpr float R=91;
    float s=sinf(yaw),c=cosf(yaw);
    glPushMatrix();
    glTranslatef(132,590,0);
    glColor3ub(12,14,15);
    disc(0,0,R+6);
    glColor3ub(108,164,203);
    disc(0,0,R);
    // CRadar: world north is the top row, positive X goes east.
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,map);
    glColor3ub(255,255,255);
    glBegin(GL_TRIANGLE_FAN);
    auto point=[&](float x,float y) {
        float u=(p.x+3000+range*(c*x-s*y))/6000;
        float v=(3000-p.y+range*(s*x+c*y))/6000;
        glTexCoord2f(u,v);
        glVertex2f(x*R,y*R);
    };
    point(0,0);
    for (int i=0;i<=96;i++) point(cosf(i*Tau/96),sinf(i*Tau/96));
    glEnd();
    glDisable(GL_TEXTURE_2D);
    if (pc_radar::visibility().hidden()!=scm::HudVisibility::Blip) markers(view.world,c,s,R);
    glPushMatrix();
    glTranslatef(-s*(R-5),-c*(R-5),0);
    glColor3ub(10,12,14);
    disc(0,0,12);
    glColor3ub(255,255,255);
    glRectf(-5,-6,-2,6);
    glRectf(2,-6,5,6);
    glBegin(GL_QUADS);
    glVertex2f(-4,-6); glVertex2f(-2,-6); glVertex2f(4,6); glVertex2f(2,6);
    glEnd();
    glPopMatrix();
    glRotatef(-(p.heading+yaw)*360/Tau,0,0,1);
    glColor3ub(8,10,10);
    arrow(16);
    glColor3ub(255,255,248);
    arrow(11);
    glPopMatrix();
}

// Same Pricedown remapping as the handheld HUD.
void digits(const char* text,float right,float top,float width,float height,int red,int green,int blue,int alpha=255) {
    if (!font) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,font);
    glBegin(GL_QUADS);
    for (int i=0;i<=8;i++) {
        float x=right,y=top;
        if (i==8) glColor4ub(red,green,blue,alpha);
        else {
            glColor4ub(6,9,11,alpha);
            x+=roundf(2.5f*cosf(i*Tau/8));
            y+=roundf(2.5f*sinf(i*Tau/8));
        }
        for (int j=int(strlen(text))-1;j>=0;j--) {
            char ch=text[j];
            if (ch==' ') { x-=width*.55f; continue; }
            int glyph=ch>='0' && ch<='9' ? 144+ch-'0' : ch=='$' ? 93 : ch==':' ? 154 :
                      ch==39 ? 206 : ch=='.' ? 207 : ch=='&' ? 10 : ch-32;
            float u=(glyph%16)*16/256.f,v=(glyph/16)*20/256.f;
            x-=ch==':' || ch=='I' || ch==39 ? width*.55f : width;
            glTexCoord2f(u,v); glVertex2f(x,y);
            glTexCoord2f(u+15/256.f,v); glVertex2f(x+width,y);
            glTexCoord2f(u+15/256.f,v+19/256.f); glVertex2f(x+width,y+height);
            glTexCoord2f(u,v+19/256.f); glVertex2f(x,y+height);
        }
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

struct Name {
    int state,timer,fade;
    const GxtChar *last,*show;

    void draw(const GxtChar* request,Name& other,int ms,float right,float top,bool vehicle) {
        if (request && !strcmp((const char*)request,"MISSING")) request=nullptr;
        int alpha=hud_names::nameFsm(state,timer,fade,request,last,show,other.state,ms);
        const auto flash=vehicle ? scm::HudVisibility::Car : scm::HudVisibility::Zone;
        if (alpha<=0 || !show || !*show || pc_radar::visibility().hidden()==flash) return;
        char label[64]{};
        int n=0;
        for (;n<63 && show[n];n++) {
            int c=show[n];
            if (c>='a' && c<='z') c-='a'-'A';
            label[n]=c>=32 && c<=90 ? char(c) : ' ';
        }
        digits(label,right,top,fminf(22,580.f/n),38,vehicle ? 120 : 236,
               vehicle ? 186 : 234,vehicle ? 123 : 225,alpha);
    }
} zone,vehicle;

void names(float right,float dt) {
    auto& p=player::g;
    const auto& visible=pc_radar::visibility();
    const auto& car=pc_car::current();
    p.zoneName=zones::nameAt(p.x,p.y);
    p.vehicleName=car.occupied ? TheText.get(pc_car::modelFor(car.type).ide.gxt) : nullptr;
    const auto* area=visible.areaMs ? TheText.get(visible.areaKey) : p.zoneName;
    int ms=int(fminf(1,fmaxf(0,dt))*1000+.5f);
    zone.draw(visible.zones ? area : nullptr,vehicle,ms,right,644,false);
    vehicle.draw(visible.cars ? p.vehicleName : nullptr,zone,ms,right,601,true);
}

void stats(const pc_world_view& view,float right) {
    using Flash=scm::HudVisibility;
    const int hidden=pc_radar::visibility().hidden();
    const auto& p=player::g;
    char text[24];
    if (hidden!=Flash::Clock) {
        snprintf(text,sizeof text,"%02u:%02u",view.clock.hour%24,view.clock.minute%60);
        digits(text,right,26,28,43,229,236,240);
    }
    if (hidden!=Flash::Score) {
        if (p.money<0) snprintf(text,sizeof text,"-$%07lld",-(long long)p.money);
        else snprintf(text,sizeof text,"$%08d",p.money);
        if (p.money<0) digits(text,right,70,23,39,220,62,54);
        else digits(text,right,70,23,39,86,157,87);
    }
    if (hidden!=Flash::Health) {
        float health=p.maxHealth>0 ? fminf(1,fmaxf(0,p.health/p.maxHealth)) : 0;
        glColor3ub(8,9,10);
        glRectf(right-207,117,right,137);
        glColor3ub(72,22,21);
        glRectf(right-204,120,right-3,134);
        glColor3ub(201,45,41);
        glRectf(right-204,120,right-204+201*health,134);
    }
    bool armoured=p.armour>0 && p.maxArmour>0;
    if (armoured && hidden!=Flash::Armour) {
        glColor3ub(8,9,10);
        glRectf(right-207,142,right,162);
        glColor3ub(59,63,67);
        glRectf(right-204,145,right-3,159);
        glColor3ub(225,229,232);
        glRectf(right-204,145,right-204+201*fminf(1,p.armour/p.maxArmour),159);
    }
    if (hidden==Flash::Wanted) return;
    for (int i=0;i<p.wantedLevel;i++) {
        const float x=right-16-34*i,y=armoured ? 185 : 160;
        for (int layer=0;layer<2;layer++) {
            if (layer) glColor3ub(255,191,50);
            else glColor3ub(10,10,10);
            glBegin(GL_TRIANGLE_FAN);
            glVertex2f(x,y);
            for (int k=0;k<=10;k++) {
                float r=(k%2 ? 8.f : 17.f)*(layer ? .73f : 1.f);
                glVertex2f(x+r*sinf(k*Tau/10),y-r*cosf(k*Tau/10));
            }
            glEnd();
        }
    }
}
}

extern "C" int pc_hud_step(pc_world_view* view) {
    auto& world=view->world;
    if (!job) {
        loadFont(world);
        gamefiles_read_file(&world.files,"models/hud.txd",&dictionary,&dictionarySize);
        if (!font) fprintf(stderr,"HUD font1 unavailable\n");
        for (size_t i=0;i<world.archive_count[0];i++) {
            auto& e=world.archives[0][i];
            unsigned key;
            char tail;
            if (sscanf(e.name,"radar%u.txd%c",&key,&tail)==1 && key<Side*Side) tiles[key]=&e;
        }
        bindNew(map);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,Size,Size,0,GL_RGB,GL_UNSIGNED_SHORT_5_6_5,nullptr);
    } else if (job<=Side*Side) {
        loadTile(world,job-1);
        if (dictionary) loadIcon();
    }
    else return 1;
    ++job;
    if (job==Side*Side+1) fprintf(stderr,"HUD: %d radar tiles loaded\n",Side*Side-missing);
    return job>Side*Side;
}

// CRadar::Draw3dMarkers. Match the DS script ring independently of HUD visibility.
extern "C" void pc_draw_world_blips(const pc_world_view* view) {
    const auto& radar=pc_radar::traces();
    bool drawing=false;
    for (const auto& m:radar.slots) {
        if (!radar.worldMarker(m,radar.area)) continue;
        float dx=m.x-view->x,dy=m.y-view->y;
        if (dx*dx+dy*dy>view->view_range*view->view_range) continue;
        if (!drawing) {
            glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_CULL_FACE);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
            drawing=true;
        }
        auto c=m.tint();
        glColor4ub(c.r,c.g,c.b,c.a*17/31);
        glBegin(GL_QUAD_STRIP);
        for (int i=0;i<=8;i++) {
            float x=m.x+.8f*cosf(i*Tau/8),z=-m.y+.8f*sinf(i*Tau/8);
            glVertex3f(x,m.z,z);
            glVertex3f(x,m.z+1.2f,z);
        }
        glEnd();
    }
    if (drawing) glPopAttrib();
}

extern "C" void pc_hud_draw(const pc_world_view* view,int width,int height,float dt) {
    if (width<=0 || height<=0 || job<=Side*Side) return;
    float scale=fminf(height/720.f,width/960.f);
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_TRANSFORM_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,width/scale,height/scale,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glTranslatef(0,height/scale-720,0);
    const auto& visible=pc_radar::visibility();
    if (visible.radar && visible.hidden()!=scm::HudVisibility::Radar) radar(*view,dt);
    if (visible.hud) names(width/scale-40,dt);
    glLoadIdentity();
    if (visible.hud) stats(*view,width/scale-40);
    if (pc_car::deathBanner()) digits("WASTED",width/scale*.5f+132,height/scale*.43f,44,77,196,39,39);
    else if (pc_police::banner()) digits("BUSTED",width/scale*.5f+132,height/scale*.43f,44,77,121,175,226);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

extern "C" void pc_hud_close() {
    zone={}; vehicle={};
    free(dictionary);
    dictionary=nullptr;
    textureIndex=0;
    glDeleteTextures(IconCount,icons);
    memset(icons,0,sizeof icons);
    glDeleteTextures(1,&map);
    glDeleteTextures(1,&font);
    map=font=job=missing=0;
    memset(tiles,0,sizeof tiles);
    range=180;
}
