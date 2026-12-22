#include "platform/pc/checkpoints.h"
#include "platform/pc/script_hud.h"
#include "platform/pc/preview.h"
#include "platform/pc/script_world.h"
#include "platform/pc/game_state_bridge.h"
#include "game/scm_vm.h"
#include "platform/pc/preview_assets.h"
#include "platform/pc/textdraw.h"
#include <platform/files.h>
#include "platform/pc/scm.h"
#include "platform/pc/weapons.h"
#include "platform/pc/police.h"
#include "platform/pc/car.h"
#include "platform/pc/online_world.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/radar.h"
#include "src/multiplayer/session.h"
#include "src/multiplayer/codepage.h"
extern "C" {
#include "platform/pc/hud.h"
#include "tools/portable/txd.h"
}
#include "game/player.h"
#include "game/hud_names.h"
#include "game/zones.h"
#include "game/world.h"
#include "game/scm_rules.h"
#include "platform/pc/pedestrians.h"
#include "mem/mem.h"
#include <GL/gl.h>
#include <initializer_list>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr int Side=12,Tile=128,Size=Side*Tile;
constexpr float Tau=6.283185307f;
GLuint map,font,alternateFont,chatFont;
namespace supplement {
#include "src/multiplayer/chat_font.inc"
static_assert(sizeof ink/sizeof *ink==sizeof mp::text::unicode/sizeof *mp::text::unicode);
}
// Measure ink in the decoded atlas once. Some installations use replacement
// fonts whose bearings differ from the original fonts.dat table.
struct Glyph { float left=0,width=1; } glyphs[256];
// font1 rows 6-8 hold accented glyphs in a different order from Windows-1252.
int glyphIndex(unsigned ch) {
    static constexpr unsigned char latin[]={
        192,193,194,196,198,199,200,201,202,203,204,205,206,207,210,211,
        212,214,217,218,219,220,223,224,225,226,228,230,231,232,233,234,
        235,236,237,238,239,242,243,244,246,249,250,251,252,209,241,191
    };
    if (ch>='0' && ch<='9') return 144+ch-'0';
    if (ch>=32 && ch<=126) return ch-32;
    for (unsigned i=0;i<sizeof latin;i++) if (latin[i]==ch) return 96+i;
    switch (ch) {
    case 145: case 146: return 39-32;
    case 147: case 148: case 171: case 187: return 34-32;
    case 150: case 151: return '-'-32;
    case 176: return 92;
    case 195: case 197: return 'A'-32;
    case 227: case 229: return 'a'-32;
    case 213: case 216: return 'O'-32;
    case 245: case 248: return 'o'-32;
    default: return '?'-32;
    }
}
uint8_t fontMask[2][256][256],metrics[2][210];
// CFont::LoadFontValues. The handheld packs can predate fonts.dat.
void loadMetrics() {
    memset(metrics,0,sizeof metrics);
    FILE* f=files::open("game:/data/fonts.dat","rb");
    if (!f) return;
    char line[256];
    unsigned face=2;
    while (fgets(line,sizeof line,f)) {
        if (!strncmp(line,"[FONT_ID]",9) && fgets(line,sizeof line,f)) face=atoi(line);
        else if (face<2 && !strncmp(line,"[PROP]",6)) {
            for (int i=0;i<208 && fgets(line,sizeof line,f);i+=8) {
                char* end=line;
                for (int k=0;k<8;k++) metrics[face][i+k]=strtoul(end,&end,10);
            }
        } else if (face<2 && !strncmp(line,"[UNPROP]",8) && fgets(line,sizeof line,f))
            metrics[face][209]=atoi(line);
        else if (face<2 && !strncmp(line,"[REPLACEMENT_SPACE_CHAR]",24) && fgets(line,sizeof line,f))
            metrics[face][208]=atoi(line);
    }
    fclose(f);
}
struct Sign { GLuint id; mp_material style; unsigned age; } signs[16];
unsigned signAge;
void measureFont(const uint8_t* rgba,int w,int h,int face) {
    for (int y=0;y<256;y++) for (int x=0;x<256;x++)
        fontMask[face][y][x]=rgba[4*((y*h/256)*w+x*w/256)+3];
    if (!face) return;
    for (int ch=33;ch<=255;ch++) {
        int index=glyphIndex(ch),x0=(index%16)*w/16,y0=(index/16)*20*h/256;
        int left=w,right=-1;
        for (int y=0;y<19*h/256;y++) for (int x=0;x<15*w/256;x++) {
            if (rgba[4*((y0+y)*w+x0+x)+3]<64) continue;
            if (x<left) left=x;
            if (x>right) right=x;
        }
        if (left<=right) glyphs[ch]={left*256.f/(15*w),(right-left+1)*256.f/(15*w)};
    }
}
float advanceChar(unsigned ch,float size) {
    if (ch>=128 && chatFont && (mp_playing() || mp_visible()))
        return (supplement::widths[mp::text::glyph(ch)]+1)*size/13.f;
    if (ch==' ') return .38f*size;
    if (ch=='.') return .32f*size;
    if (ch=='_') return .78f*size;
    return (glyphs[ch].width+.105f)*size;
}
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

void loadFont(gamefiles& files) {
    uint8_t* data=nullptr;
    size_t length=0;
    if (!gamefiles_read_file(&files,"models/fonts.txd",&data,&length)) return;
    txd_texture t{};
    for (int i=0;txd_get(data,length,i,&t);i++) {
        int face=!strcasecmp(t.name,"font1");
        if (!face && strcasecmp(t.name,"font2")) continue;
        auto& texture=face ? font : alternateFont;
        if (texture) continue;
        uint8_t* pixels=nullptr;
        uint16_t w,h;
        if (!txd_decode(&t,0,&pixels,&w,&h)) break;
        measureFont(pixels,w,h,face);
        bindNew(texture);
#ifdef __vita__
        // Preserve the glyph mask when the driver ignores GL_ALPHA as an internal format.
        for (size_t j=0;j<size_t(w)*h;++j)
            pixels[4*j]=pixels[4*j+1]=pixels[4*j+2]=255;
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
#else
        glTexImage2D(GL_TEXTURE_2D,0,GL_ALPHA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
#endif
        free(pixels);
    }
    if (!chatFont) {
        mem::Scratch scratch;
        auto* pixels=static_cast<uint8_t*>(scratch.alloc(256*256*4));
        if (pixels) {
            memset(pixels,0,256*256*4);
            for (unsigned i=0;i<sizeof supplement::widths;++i) {
                for (unsigned j=0;j<16*14;++j) {
                    unsigned at=(i/16*14+j/16)*256+i%16*16+j%16;
                    auto* p=pixels+at*4;
                    p[0]=p[1]=p[2]=255;
                    p[3]=((supplement::ink[i][j/4]>>(2*(j%4)))&3)*85;
                }
            }
            bindNew(chatFont);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,256,256,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
        }
    }
    loadMetrics();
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
    if (mp_playing()) {
        float x,y;

        // 018A / 018B semantics, indexed by the server's slot, independent of SCM handles.
        const auto& session=mp_game::radarSession();
        const auto& vis=session.visibility;
        auto marker=[&](unsigned id) {
            float mx,my;
            if (!session.radarPlayer(id,mx,my)) return;
            const auto& score=session.scores[id];
            unsigned col=score.rgb;
            draw(mx,my,IconCount,4,false,{uint8_t(col>>16),uint8_t(col>>8),uint8_t(col),score.alpha});
        };
        if (vis.mode==2 || (vis.mode==1 && !vis.snapshot)) {
            for (const auto& peer:session.peers)
                if (peer.id>=0) marker(peer.id);
        } else if (vis.mode==1) {
            for (unsigned id=0;id<1000;id++)
                if (session.scores[id].marked || session.peerSlot[id]) marker(id);
        }
        const auto* icons=session.icons;
        for (int i=0;i<100;i++) {
            const auto& icon=icons[i];
            if (icon.sprite<0) continue;
            unsigned col=icon.rgba ? icon.rgba : 0xff4338ff;
            draw(icon.x,icon.y,icon.sprite,6,!(icon.style&1),
                 {uint8_t(col>>24),uint8_t(col>>16),uint8_t(col>>8),uint8_t(col)});
        }
        if (mp_game::checkpoint(false,x,y)) draw(x,y,IconCount,6,false,{255,44,36,255});
        if (mp_game::checkpoint(true,x,y)) draw(x,y,IconCount,6,false,{255,44,36,255});
        return;
    }
    const auto& war=pc_scm::rules().war;
    if (war.visible() && !world::area()) {
        const auto& e=war.local;
        draw(e.x,e.y,IconCount,6,false,e.phase==scm::GangWar::Fighting ?
            scm::TextColour{255,62,36,255} : scm::TextColour{255,187,37,255});
        for (int h=2;h<pc_ped::Capacity+2;h++) if (pc_ped::waveMember(h)) {
            if (auto* foe=pc_ped::lookup(h)) draw(foe->x,foe->y,IconCount,3,false,{255,35,35,255});
        }
    }
    for (size_t i=0;i<world.landmark_count;i++) {
        const auto& l=world.landmarks[i];
        if (fabsf(l.x-p.x)>range || fabsf(l.y-p.y)>range || !pc_scm::entranceEnabled(l.x,l.y)) continue;
        draw(l.x,l.y,l.sprite,6,true,scm::hudColour(4));
    }
    for (const auto& m:traces.slots) {
        float x,y;
        if (!m.radius || !pc_scm::markerPosition(m,x,y)) continue;
        unsigned sprite=m.target==scm::ScriptRadar::Coord || m.target==scm::ScriptRadar::Contact ? m.handle : 0;
        draw(x,y,sprite,fminf(18,5.f*m.radius),m.shortRange && !(m.always && traces.zoom),m.tint());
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
    mp_game::drawZones(c,s,R,range);
    if (mp_playing() || pc_radar::visibility().hidden()!=scm::HudVisibility::Blip) markers(view.world,c,s,R);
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
    const auto* area=visible.areaMs ? TheText.get(visible.areaKey) : (mp_game::showZones() ? p.zoneName : nullptr);
    int ms=int(fminf(1,fmaxf(0,dt))*1000+.5f);
    zone.draw(visible.zones ? area : nullptr,vehicle,ms,right,644,false);
    vehicle.draw(visible.cars ? p.vehicleName : nullptr,zone,ms,right,601,true);
}

void stats(const pc_world_view& view,float right) {
    using Flash=scm::HudVisibility;
    const int hidden=pc_radar::visibility().hidden();
    const auto& p=player::g;
    char text[24];
    if (hidden!=Flash::Clock && mp_game::showClock()) {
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
    const bool breathing=p.maxBreath>0 && p.breath<p.maxBreath;
    if (breathing) {
        const int y=armoured ? 167 : 142;
        glColor3ub(8,9,10);
        glRectf(right-207,y,right,y+20);
        glColor3ub(58,177,226);
        glRectf(right-204,y+3,right-204+201*fmaxf(0,p.breath)/p.maxBreath,y+17);
    }
    if (hidden==Flash::Wanted) return;
    const int suspended=pc_scm::suspendedStars(true);
    for (int i=0;i<(suspended ? suspended : p.wantedLevel);i++) {
        const float x=right-16-34*i,y=(armoured ? 185 : 160)+(breathing ? 25 : 0);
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

bool pc_menu_font(gamefiles& files) { if (!font) loadFont(files); return font!=0; }

extern "C" int pc_phone_prompt(void) {
    if (mp_playing() || mp_connecting()) return 0;
    const auto& help=pc_scm::runtime().missionHud().help;
    if (!help.active()) return 0;
    const char* text=pc_scm::messageText(help.key);
    return text && strstr(text,"~k~~PED_ANSWER_PHONE~");
}

extern "C" int pc_hud_step(pc_world_view* view) {
    auto& world=view->world;
    if (!job) {
        if (!font) loadFont(world.files);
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
    else return pc_actor_dress_step();
    ++job;
    if (job==Side*Side+1) fprintf(stderr,"HUD: %d radar tiles loaded\n",Side*Side-missing);
    if (job==Side*Side+1) checkpoints::startup();
    return job>Side*Side && pc_actor_dress_step();
}

// CRadar::Draw3dMarkers. Match the DS script ring independently of HUD visibility.
extern "C" int pc_process_world(void) {
    return mp_playing() || mp_connecting() || pc_scm::rules().processWorld;
}

extern "C" void pc_draw_world_blips(const pc_world_view* view) {
    const auto& radar=pc_radar::traces();
    bool drawing=false;
    for (auto m:radar.slots) {
        if (!pc_scm::markerPosition(m,m.x,m.y,&m.z)) continue;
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
        // CRadar::Draw3dMarkers. Keep the pointer above the tracked entity.
        using Radar=scm::ScriptRadar;
        const unsigned ms=pc_scm::markerTimeMs();
        if (m.target==Radar::Car || m.target==Radar::Char ||
            m.target==Radar::Object || m.target==Radar::Pickup) {
            float height=radar.area ? 1.6f : 1.8f, size=.8f;
            if (m.target==Radar::Car) {
                if (!m.handle || m.handle>pc_car::Capacity) continue;
                const auto& car=pc_car::cars[m.handle-1];
                if (!car.exists) continue;
                const auto& model=pc_car::modelFor(car.type);
                height=2.f+model.roofZ*(model.ide.id==553 ? 5.f/3.f : 1.2f);
                size=2.f;
            } else if (m.target==Radar::Char) {
                height=2.7f;
                size=1.2f;
            } else if (m.target==Radar::Pickup) height+=2.f;
            const float phase=(ms%1024)*Tau/1024.f;
            const float top=m.z+height+.2f*sinf(phase);
            glBegin(GL_TRIANGLES);
            for (int i=0;i<8;i++) {
                const float light=.78f+.22f*cosf(i*Tau/8+phase);
                glColor4ub(c.r*light,c.g*light,c.b*light,255);
                glVertex3f(m.x,top-.55f*size,-m.y);
                for (int k=i;k<=i+1;k++)
                    glVertex3f(m.x+.23f*size*cosf(k*Tau/8),top,-m.y+.23f*size*sinf(k*Tau/8));
            }
            glEnd();
            continue;
        }
        const bool contact=m.target==Radar::Contact;
        const float radius=contact ? 2.f : .8f;
        if (contact) glColor4ub(255,0,0,130+40*sinf((ms%2048)*Tau/2048.f));
        else glColor4ub(c.r,c.g,c.b,c.a*17/31);
        glBegin(GL_QUAD_STRIP);
        for (int i=0;i<=16;i++) {
            float x=m.x+radius*cosf(i*Tau/16),z=-m.y+radius*sinf(i*Tau/16);
            glVertex3f(x,m.z,z);
            glVertex3f(x,m.z+(contact ? 2.f : 1.2f),z);
        }
        glEnd();
    }
    if (drawing) glPopAttrib();
}

// Fixed advance keeps the editor cursor aligned with IP and nickname characters.
float pc_text_width(const char* s,float size,unsigned limit) {
    float w=0;
    for (;limit && *s;++s,--limit) w+=advanceChar(uint8_t(*s),size);
    return w;
}
void pc_menu_text(const char *s,float x,float y,float size,unsigned rgb) {
    if (!font) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,font);
    glColor4ub(rgb>>16,(rgb>>8)&255,rgb&255,255);
    glBegin(GL_QUADS);
    bool extended=false;
    float pen=x;
    for(;*s;s++) {
        unsigned ch=uint8_t(*s);
        x=pen;
        pen+=advanceChar(ch,size);
        bool extra=ch>=128 && chatFont && (mp_playing() || mp_visible());
        if (extra!=extended) {
            glEnd();
            glBindTexture(GL_TEXTURE_2D,extra ? chatFont : font);
            glBegin(GL_QUADS);
            extended=extra;
        }
        if (extra) {
            unsigned index=mp::text::glyph(ch);
            float u=(index%16*16+1)/256.f,v=(index/16*14+1)/256.f;
            float r=u+supplement::widths[index]/256.f,b=v+12/256.f;
            float right=pen-size/13.f;
            glTexCoord2f(u,v); glVertex2f(x,y);
            glTexCoord2f(r,v); glVertex2f(right,y);
            glTexCoord2f(r,b); glVertex2f(right,y+size*1.55f);
            glTexCoord2f(u,b); glVertex2f(x,y+size*1.55f);
            continue;
        }
        if(ch==' ') continue;
        if (*s=='.' || *s=='_') {
            glEnd();
            glDisable(GL_TEXTURE_2D);
            glRectf(x,y+size*1.12f,pen-size*.1f,y+size*1.32f);
            glEnable(GL_TEXTURE_2D);
            glBegin(GL_QUADS);
            continue;
        }
        int glyph=glyphIndex(ch);
        x-=glyphs[ch].left*size;
        float u=(glyph%16)*16/256.f,v=(glyph/16)*20/256.f;
        float r=u+15/256.f,b=v+19/256.f;
        glTexCoord2f(u,v); glVertex2f(x,y);
        glTexCoord2f(r,v); glVertex2f(x+size,y);
        glTexCoord2f(r,b); glVertex2f(x+size,y+size*1.55f);
        glTexCoord2f(u,b); glVertex2f(x,y+size*1.55f);
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

namespace { void scriptHud(original_world& world,float width,float height); }

extern "C" void pc_hud_draw(pc_world_view* view,int width,int height,float dt) {
    pc_game_viewport(width,height);
    if (width<=0 || height<=0 || (job<=Side*Side && !mp_connecting())) return;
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
    if (!mp_playing() && !mp_connecting()) {
        const auto& rules=pc_scm::rules();
        if (!rules.processWorld) glColor3ub(0,0,0);
        else if (rules.presentation.vision==scm::Presentation::Night) glColor4ub(30,235,65,95);
        if (!rules.processWorld || rules.presentation.vision==scm::Presentation::Night)
            glRectf(0,0,width/scale,height/scale);
    }
    if (pc_scm::startingStory()) {
        glColor3ub(0,0,0);
        glRectf(0,0,width/scale,height/scale);
    } else if (mp_game::widescreen() || pc_scm::cutscenePlaying()) {
        // Draw before server TextDraws, chat and dialogs so they remain usable.
        const float h=height/scale, bar=h/8;
        glColor3ub(0,0,0);
        glRectf(0,0,width/scale,bar);
        glRectf(0,h-bar,width/scale,h);
    } else if (!mp_visible() && !mp_spectating()) {
        glTranslatef(0,height/scale-720,0);
        const auto& visible=pc_radar::visibility();
        if (visible.radar && visible.hidden()!=scm::HudVisibility::Radar) radar(*view,dt);
        if (visible.hud) names(width/scale-40,dt);
        glLoadIdentity();
        if (visible.hud) stats(*view,width/scale-40);
        if (visible.hud) if (auto* text=pc_scm::hudNotice()) {
            float x=(width/scale-pc_text_width(text,23,96))*.5f;
            pc_menu_text(text,x+2,202,23,0);
            pc_menu_text(text,x,200,23,0xffca72);
        }
        if (visible.hud && player::g.health>0 && (!pc_car::current().occupied || pc_weapons::driving()) && !pc_vehicle_busy()) {
            if (pc_weapons::armed() || pc_weapon_yolo() || (mp_playing() && player::g.weaponType)) {
                const float x=width/scale-478;
                glDisable(GL_TEXTURE_2D);
                glColor4ub(9,12,18,190);
                glRectf(x-12,27,x+204,109);
                pc_menu_text(pc_weapons::name(),x,35,17,0xffffff);
                const auto& w=player::g.weapon;
                char ammo[32];
                snprintf(ammo,sizeof ammo,"%d / %d",w.clip,w.total-w.clip);
                if (pc_weapons::armed() || (mp_playing() && player::g.weaponType==16))
                    pc_menu_text(!w.total ? "EMPTY" : pc_weapons::reloading() ? "RELOAD" : ammo,x,72,16,0xffca72);
                if (pc_weapon_yolo()) pc_menu_text("YOLO",x+144,37,12,0x6defbe);
            }
            if (pc_weapons::aiming()) {
                glDisable(GL_TEXTURE_2D);
                float offsetY;
                const float x=width/scale*.5f+pc_weapons::reticleOffset(*view,height/scale,&offsetY);
                const float y=height/scale*.5f+offsetY;
                for (int pass=0;pass<2;++pass) {
                    int r=2-pass;
                    if (pass) glColor3ub(255,255,255);
                    else glColor3ub(0,0,0);
                    for (int s=-1;s<=1;s+=2) {
                        glRectf(x-r,y+s*5,x+r,y+s*13);
                        glRectf(x+s*5,y-r,x+s*13,y+r);
                    }
                }
            }
        }
        if (mp_dead() || pc_car::deathBanner()) digits("WASTED",width/scale*.5f+132,height/scale*.43f,44,77,196,39,39);
        else if (pc_police::banner()) digits("BUSTED",width/scale*.5f+132,height/scale*.43f,44,77,121,175,226);
    }
    if (!pc_scm::startingStory() && !mp_playing() && !mp_visible() && !mp_connecting()) scriptHud(view->world,width/scale,height/scale);
    if (checkpoints::active()) {
        glLoadIdentity();
        glScalef(height/(540*scale),height/(540*scale),1);
        checkpoints::draw(width*540.f/height);
    }
    mp_draw(width/scale,height/scale);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glPopAttrib();
}

namespace {
// SA-MP sends ABGR for TextDraws and ARGB for object text. Store ARGB
// while laying out a line, including colour changes across word wraps.
unsigned swapRB(unsigned c) {
    return (c&0xff00ff00u)|((c&255)<<16)|((c>>16)&255);
}
unsigned nextChar(const char*& p,unsigned& colour,unsigned initial) {
    while (*p) {
        unsigned ch=uint8_t(*p++);
        if (ch=='\r') {
            if (*p=='\n') ++p;
            return '\n';
        }
        if (ch=='{' && strspn(p,"0123456789abcdefABCDEF")==8 && p[8]=='}') {
            colour=strtoul(p,nullptr,16);
            p+=9;
            continue;
        }
        if (ch=='{' && strspn(p,"0123456789abcdefABCDEF")==6 && p[6]=='}') {
            colour=(colour&0xff000000u)|strtoul(p,nullptr,16);
            p+=7;
            continue;
        }
        if (ch=='~' && *p && p[1]=='~') {
            const char code=p[0]|32;
            p+=2;
            if (code=='n') return '\n';
            if (code=='s') { colour=initial; continue; }
            if (code=='h') {
                for (unsigned shift:{0u,8u,16u}) {
                    unsigned v=(colour>>shift)&255;
                    colour+=((v>170 ? 255-v : v/2)<<shift);
                }
                continue;
            }
            static constexpr unsigned palette[]={0xff534b,0x68ec88,0x70aaff,0xffcf58,0xffffff,0xb978df,0xff9336,0,0xaaaaaa};
            static constexpr char codes[]="rgbywpolt";
            if (auto* q=strchr(codes,code)) {
                colour=(colour&0xff000000u)|palette[q-codes];
                continue;
            }
            p-=2;
        }
        return ch;
    }
    return 0;
}
// CFont::FindSubFontCharacter. Gothic and subtitles occupy the upper
// atlas rows. Menu and Pricedown use the lower, single-case rows.
int letterIndex(unsigned ch,unsigned style) {
    if (ch<32 || ch>126) {
        int g=glyphIndex(ch);
        if (style<2 || g<96) return g;
        if (g<=118) return g+85;
        if (g<=140) return g+62;
        return g==143 ? 205 : 204;
    }
    if (ch=='_') return 0;
    if (style<2) return ch-32;
    if (ch>='A' && ch<='Z') return 155+ch-'A';
    if (ch>='a' && ch<='z') return 155+ch-'a';
    if (ch=='?') return 91;
    if (ch=='&') return 10;
    if (ch=='^') return 32;
    if (style==3) switch (ch) {
    case '!': return 208;
    case '$': return 93;
    case 39: return 206;
    case '(': case ')': return ch+54;
    case '.': return 207;
    case ':': return 154;
    }
    return glyphIndex(ch);
}
struct Letter {
    unsigned colour;
    float advance;
    uint8_t index;
};
float letterWidth(unsigned face,int glyph,bool proportional) {
    int width=metrics[face][proportional ? glyph : 209];
    return width ? width : !proportional ? 22 : !glyph ? 10 : 19;
}
void tint(unsigned argb) { glColor4ub(argb>>16,argb>>8,argb,argb>>24); }
}

static pc_textdraw::Bounds layoutLabel(const mp::Session::Label& l,float width,float height,
                                        bool draw,bool selected,unsigned highlight,bool script) {
    float sx=width/640,sy=height/(script ? 480 : 448),x=l.x*sx,y=l.y*sy;
    if (l.image()) return {x,y,l.right*sx,l.bottom*sy};
    unsigned style=l.style<4 ? l.style : 1;
    int face=(style==0 || style==2) && alternateFont ? 0 : 1;
    const bool right=l.flags&4,center=!right && (l.flags&8),prop=l.flags&16;
    const float advanceScale=script ? l.w : fminf(8,fabsf(l.w));
    const float sw=advanceScale*sx,sh=(script ? l.h : fminf(12,fabsf(l.h))*.5f)*sy;
    // Break lines before scaling, even for fractional pixel advances.
    const float limit=center ? l.bottom : right ? fabsf(l.right-l.x) : l.right-l.x;
    const float row=18*sh;
    auto start=[&](float span) { return x-(center ? span*.5f : right ? span : 0); };
    static Letter letters[801];
    unsigned count=0,colour=swapRB(l.colour);
    const char* p=l.text;
    while (*p && count<800) {
        unsigned ch=nextChar(p,colour,swapRB(l.colour));
        if (!ch) break;
        int glyph=letterIndex(ch=='\t' ? ' ' : ch,style);
        float advance=(letterWidth(face,glyph,prop)+fminf(8,l.outline))*advanceScale*(ch=='\t' ? 4 : 1);
        letters[count++]={colour,advance,uint8_t(ch=='\n' ? 255 : glyph)};
    }
    float widest=0;
    unsigned lines=0;
    // Same line breaks for the box, hit area and glyphs. Split at spaces.
    auto layoutLines=[&](bool render) {
        unsigned first=0,line=0;
        do {
            unsigned end=first,space=first;
            float span=0,before=0;
            while (end<count && letters[end].index!=255) {
                if (!letters[end].index) { space=end; before=span; }
                if (limit>0 && span+letters[end].advance>limit && end>first) {
                    if (space>first) { end=space; span=before; }
                    break;
                }
                span+=letters[end++].advance;
            }
            widest=fmaxf(widest,span);
            if (render) {
                auto pass=[&](float dx,float dy,bool edge) {
                    float px=start(span*sx)+dx,py=y+line*row+dy;
                    if (py>height || py+20*sh<0) return;
                    for (unsigned j=first;j<end;j++) {
                        const auto& a=letters[j];
                        int g=a.index;
                        if (g && g<208 && px<width && px+32*sw>0) {
                            tint(edge ? swapRB(l.background) : selected ? (a.colour&0xff000000u)|(highlight&0xffffffu) : a.colour);
                            float u=(g%16*16+.5f)/256,v=(g/16*20+.5f)/256;
                            float h=g>=192 ? 16 : 20,r=u+15.f/256,b=v+(h-1)/256;
                            glTexCoord2f(u,v); glVertex2f(px,py);
                            glTexCoord2f(r,v); glVertex2f(px+sw*32,py);
                            glTexCoord2f(r,b); glVertex2f(px+sw*32,py+sh*h);
                            glTexCoord2f(u,b); glVertex2f(px,py+sh*h);
                        }
                        px+=a.advance*sx;
                    }
                };
                if (l.outline) {
                    float d=fminf(8,l.outline);
                    for (int i=-1;i<=1;i++) for (int j=-1;j<=1;j++)
                        if (i || j) pass(d*sx*i,d*sy*j,true);
                } else if (l.shadow) pass(fminf(12,l.shadow)*sx,fminf(12,l.shadow)*sy,true);
                pass(0,0,false);
            }
            line++;
            // Keep the overflow glyph when a single long word wraps.
            first=end;
            if (first<count && (!letters[first].index || letters[first].index==255)) ++first;
        } while (first<count);
        lines=line;
    };
    layoutLines(false);
    float span=limit>0 && ((l.flags&1) || l.selectable) ? limit : widest;
    float high=lines*row;
    span*=sx;
    // TextSize uses horizontal HUD units on both axes for fonts 0–3.
    // Only the painted box has padding. Sprite coordinates use separate axes.
    pc_textdraw::Bounds result{start(span),y,span,high};
    if (l.selectable) {
        float clickable=(center ? l.right : l.bottom)*sx;
        result.h=clickable>0 ? clickable : 0;
        if (limit<=0) result.w=0;
    }
    if (draw) {
        if ((l.flags&1) && l.box>>24) {
            glDisable(GL_TEXTURE_2D);
            tint(swapRB(l.box));
            glRectf(result.x-2*sx,y-2*sy,result.x+span+2*sx,y+high+2*sy);
        }
        if (count && sw && sh && font) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,face ? font : alternateFont);
            glBegin(GL_QUADS);
            layoutLines(true);
            glEnd();
            glDisable(GL_TEXTURE_2D);
        }
    }
    return result;
}

pc_textdraw::Bounds pc_textdraw::layout(const mp::Session::Label& l,float width,float height,
                                        bool draw,bool selected,unsigned highlight) {
    return layoutLabel(l,width,height,draw,selected,highlight,false);
}

namespace {
// Script coordinates use 640x480 and a full glyph height. Keep the network
// TextDraw canvas and size limits independent of these native commands.
void scriptLine(const scm::TextDraw& line,int fade) {
    const auto* source=pc_scm::messageText(line.key);
    if (!source) return;
    const auto& s=line.style;
    const unsigned opacity=s.beforeFade ? 31-fade : 31;
    if (!opacity) return;
    auto pack=[&](scm::TextColour c) {
        return (c.a*opacity/31<<24)|(unsigned(c.b)<<16)|(unsigned(c.g)<<8)|c.r;
    };
    mp::Session::Label l{};
    line.format(source,l.text,sizeof l.text);
    l.x=line.x; l.y=line.y;
    l.w=s.width; l.h=s.height;
    l.style=s.font;
    l.colour=pack(s.colour);
    l.background=pack(s.drop);
    l.shadow=s.shadow; l.outline=s.edge;
    l.flags=(s.background ? 1 : 0)|(s.centre ? 8 : s.right ? 4 : 0)|(s.proportional ? 16 : 0);
    l.box=pack({0,0,0,160});
    const float wrap=s.centre ? s.centreSize : s.right ? line.x : s.wrap-line.x;
    l.bottom=wrap>0 && wrap<640 ? wrap : 640;
    l.right=l.x+(s.right ? -l.bottom : l.bottom);
    layoutLabel(l,640,480,true,false,0,true);
}

// Use the same 256x192 panel layout as ScriptMenu::hit on the DS.
void scriptPanel(const scm::ScriptMenu& p) {
    const auto layout=p.layout();
    const int x=layout.x,y=layout.y,w=layout.w,rows=y+18;
    constexpr unsigned gold=0xf4bb43,white=0xf2f6ff,dark=0x0e1722;
    auto rect=[](int left,int top,int width,int height,unsigned rgb) {
        glColor3ub(rgb>>16,rgb>>8,rgb);
        glRectf(left,top,left+width,top+height);
    };
    auto label=[](int left,int top,int width,int align,unsigned colour,const char* key,
                  const scm::ScriptMenu::Cell* cell=nullptr) {
        if (!*key || width<4) return;
        const char* source=pc_scm::messageText(key);
        scm::TextDraw line{};
        if (cell) {
            line.count=cell->count;
            memcpy(line.numbers,cell->numbers,sizeof line.numbers);
        }
        char text[128];
        line.format(source ? source : key,text,sizeof text);
        for (char* c=text;*c;c++) if (*c=='\n') *c=' ';
        const float size=8,span=pc_text_width(text,size,sizeof text);
        const float fit=span>width ? width/span : 1;
        const float offset=(width-span*fit)*(align==1 ? .5f : align==2 ? 1.f : 0.f);
        glPushMatrix();
        glTranslatef(left+offset,top,0);
        glScalef(fit,1,1);
        pc_menu_text(text,0,0,size,colour);
        glPopMatrix();
        glDisable(GL_TEXTURE_2D);
    };
    if (p.background) rect(x,y,w,layout.h,dark);
    rect(x,y,w,15,0x182a3d);
    rect(x,y+15,w,1,gold);
    label(x+4,y+1,w-8,p.alignment,gold,p.header);
    if (p.grid) {
        for (int i=0;i<p.Colours;++i) {
            const int col=i%p.Across,left=x+col*w/p.Across,top=rows+i/p.Across*16;
            const int width=x+(col+1)*w/p.Across-left;
            if (i==p.selected || p.marked(i)) rect(left,top,width,16,i==p.selected ? white : gold);
            const auto* rgb=pc_car::previewPaint(i);
            rect(left+2,top+2,width-4,12,rgb && p.enabled(i) ? (rgb[0]<<16)|(rgb[1]<<8)|rgb[2] : dark);
        }
        return;
    }
    if (p.selected>=0) rect(x+1,rows+(p.selected+layout.titles)*12,w-2,12,0x305172);
    int offset=0;
    for (int i=0;i<p.count;++i) {
        const auto& column=p.columns[i];
        const int left=x+w*offset/layout.weights;
        offset+=column.width ? column.width : p.width/p.count;
        const int width=x+w*offset/layout.weights-left-8;
        if (layout.titles) label(left+4,rows,width,column.align,gold,column.title);
        for (int j=0;j<layout.rows;++j) {
            const auto& cell=column.cells[j];
            const unsigned colour=!p.enabled(j) ? 0x7d8795 : p.marked(j) ? gold : white;
            label(left+4,rows+(j+layout.titles)*12,width,column.align,colour,cell.key,&cell);
        }
    }
}

// COnscreenTimer reads SCM variables every frame, including while frozen.
void missionValues(const scm::MissionHud& hud) {
    auto row=[](const scm::HudValue& value,int y,bool timer) {
        if (!value.ref || ((value.flashMs/125)&1)) return;
        const char* label=*value.key ? pc_scm::messageText(value.key) : nullptr;
        if (label) {
            float size=fminf(13,13*140/fmaxf(1,pc_text_width(label,13,128)));
            float x=520-pc_text_width(label,size,128);
            pc_menu_text(label,x+1,y+1,size,0);
            pc_menu_text(label,x,y,size,0xffcc75);
        }
        int n=value.value();
        if (!timer && value.alternate) {
            glDisable(GL_TEXTURE_2D);
            glColor3ub(0,0,0);
            glRectf(526,y+2,618,y+14);
            glColor3ub(219,65,50);
            glRectf(528,y+4,528+.88f*fminf(100,fmaxf(0,n)),y+12);
            return;
        }
        char text[24];
        if (timer) {
            int seconds=n>0 ? n/1000 : 0;
            snprintf(text,sizeof text,"%02d:%02d",seconds/60,seconds%60);
        } else snprintf(text,sizeof text,"%d",n);
        float size=fminf(14,14*92/fmaxf(1,pc_text_width(text,14,24)));
        float x=618-pc_text_width(text,size,24);
        pc_menu_text(text,x+1,y+1,size,0);
        pc_menu_text(text,x,y,size,0xffffff);
    };
    if (hud.statMs) {
        char text[48];
        snprintf(text,sizeof text,"STAT %d  %+.4g",hud.statId,double(hud.change));
        pc_menu_text(text,441,236,13,0);
        pc_menu_text(text,440,235,13,hud.change<0 ? 0xff7777 : 0x77ffbb);
    }
    row(hud.timer,135,true);
    for (int i=0;i<4;++i) row(hud.counters[i],155+20*i,false);
    if (!hud.help.active()) return;
    const auto* source=pc_scm::messageText(hud.help.key);
    if (!source) return;
    mp::Session::Label l{};
    // CMessages::InsertPlayerControlKeysInString. Resolve before layout
    // so wrapping uses the actual prompt width.
    struct Key { const char *action,*keyboard,*portable; };
    static const Key keys[]={
#if defined(__3DS__)
        {"PED_ANSWER_PHONE","Left Alt","L"},
#elif defined(__ANDROID__)
        {"PED_ANSWER_PHONE","Left Alt","Phone"},
#else
        {"PED_ANSWER_PHONE","Left Alt","D-pad right"},
#endif
        {"GO_FORWARD","W","Stick up"},{"GO_BACK","S","Stick down"},
        {"GO_LEFT","A","Stick left"},{"GO_RIGHT","D","Stick right"},
        {"PED_SPRINT","Shift","Sprint"},{"PED_JUMPING","Space","Jump"},
        {"PED_DUCK","C","Duck"},{"VEHICLE_ENTER_EXIT","E","Enter"},
        {"VEHICLE_ACCELERATE","W","Accelerate"},{"VEHICLE_BRAKE","S","Brake"},
        {"VEHICLE_STEERLEFT","A","Stick left"},{"VEHICLE_STEERRIGHT","D","Stick right"},
        {"VEHICLE_HANDBRAKE","Space","Handbrake"},{"VEHICLE_HORN","H","Horn"},
        {"PED_FIREWEAPON","Mouse 1","Fire"},{"PED_LOCK_TARGET","Mouse 2","Aim"}
    };
    char formatted[sizeof l.text];
    hud.help.format(source,nullptr,formatted,sizeof formatted);
    size_t used=0;
    for (const char* p=formatted;*p && used+1<sizeof l.text;) {
        if (!strncasecmp(p,"~k~~",4)) {
            const char* end=strchr(p+4,'~');
            if (end) {
                const char* label=nullptr;
                for (const auto& key:keys) if (strlen(key.action)==size_t(end-p-4) &&
                                               !strncasecmp(p+4,key.action,end-p-4)) {
#if defined(__3DS__) || defined(__vita__) || defined(__SWITCH__) || defined(__ANDROID__)
                    label=key.portable;
#else
                    label=key.keyboard;
#endif
                    break;
                }
                if (label) while (*label && used+1<sizeof l.text) l.text[used++]=*label++;
                else for (auto* q=p+4;q<end && used+1<sizeof l.text;q++) l.text[used++]=*q=='_' ? ' ' : *q;
                p=end+1;
                continue;
            }
        }
        l.text[used++]=*p++;
    }
    l.text[used]=0;
    l.x=20; l.y=22; l.right=300;
    l.w=.4f; l.h=.85f; l.style=1; l.flags=1|16;
    l.colour=0xffffffff; l.background=0xff000000; l.box=0xb0000000; l.shadow=1;
    layoutLabel(l,640,480,true,false,0,true);
}

// GXT subtitle positioning is handled by the HUD. Keep these control
// sequences out of the TextDraw glyph parser for all three dialogue paths.
const char* subtitleText(const char* key) {
    const char* line=pc_scm::messageText(key);
    if (line) while (!strncasecmp(line,"~z~",3) || !strncasecmp(line,"[z[",3)) line+=3;
    return line;
}

void missionPrint(const scm::MissionHud& hud,bool big) {
    const auto& msg=big ? hud.big : hud.small;
    if (!msg.active()) return;
    const char* source=subtitleText(msg.key);
    if (!source) return;
    mp::Session::Label l{};
    msg.format(source,*msg.replacement ? pc_scm::messageText(msg.replacement) : nullptr,l.text,sizeof l.text);
    const bool right=big && (msg.style==1 || msg.style==6);
    l.x=right ? 610 : !big && hud.customPosition ? hud.margin : 320;
    l.y=!big ? 410 : right ? 370 : msg.style==4 ? 105 : 195;
    l.w=big ? .85f : .48f; l.h=big ? 1.8f : 1.f;
    l.style=big ? 2 : 1;
    l.flags=(right ? 4 : 8)|16;
    l.bottom=!big && hud.customPosition && hud.messageWidth>0 ? hud.messageWidth : 560;
    l.right=l.x+(right ? -l.bottom : l.bottom);
    l.colour=big ? 0xff66bfee : 0xffffffff;
    l.background=0xff000000; l.outline=big ? 2 : 1;
    layoutLabel(l,640,480,true,false,0,true);
}

void conversationHud(const scm::Conversation& chat) {
    mp::Session::Label l{};
    l.x=320; l.bottom=560; l.right=600;
    l.w=.46f; l.h=.95f; l.style=1; l.flags=8|16;
    l.colour=0xffffffff; l.background=0xff000000; l.outline=1;
    if (chat.captions && pc_game_subtitles()) {
        if (const char* text=subtitleText(chat.key())) {
            snprintf(l.text,sizeof l.text,"%s",text);
            l.y=365;
            layoutLabel(l,640,480,true,false,0,true);
        }
    }
    if (!chat.choosing()) return;
    l.bottom=260; l.y=418; l.colour=0xff66bfee;
    for (int i=0;i<2;i++) {
        const auto* text=pc_scm::messageText(chat.nodes[chat.index].answer[i]);
        snprintf(l.text,sizeof l.text,"%s  %s",i ? "RIGHT" : "LEFT",text ? text : (i ? "No" : "Yes"));
        l.x=i ? 465 : 175; l.right=l.x+l.bottom;
        layoutLabel(l,640,480,true,false,0,true);
    }
}

void scriptQuads(scm::SpriteCommands& q,const unsigned* textures,bool before) {
    for (int i=0;i<q.count;i++) {
        auto& d=q.draws[i];
        if (d.beforeFade!=before) continue;
        if (!(fabsf(d.x)+fabsf(d.width)*.5f<2600 && fabsf(d.y)+fabsf(d.height)*.5f<2000)) continue;
        d.pending=d.slot && !textures[d.slot];
        if (d.pending) continue;
        if (d.slot) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,textures[d.slot]);
        } else glDisable(GL_TEXTURE_2D);
        const float angle=d.angle*.01745329252f,c=cosf(angle),s=sinf(angle);
        glColor4ub(d.colour.r,d.colour.g,d.colour.b,d.colour.a);
        glBegin(GL_QUADS);
        for (int j=0;j<4;++j) {
            float u=j==1 || j==2, v=j>=2;
            float x=(u-.5f)*d.width,y=(v-.5f)*d.height;
            glTexCoord2f(u,v);
            glVertex2f(d.x+x*c-y*s,d.y+x*s+y*c);
        }
        glEnd();
    }
    glDisable(GL_TEXTURE_2D);
    glColor4ub(255,255,255,255);
}

void scriptHud(original_world& world,float width,float height) {
    const auto& vm=pc_scm::runtime();
    const auto& text=vm.textCommands();
    const auto& fade=vm.fade();
    const auto& hud=vm.missionHud();
    const bool show=vm.visibility().hud || hud.force;
    auto& sprites=pc_scm::scriptSprites();
    const char* caption=pc_game_subtitles() ? pc_scm::cutsceneCaption() : nullptr;
    bool values=show && (vm.conversation().visible() || hud.small.active() || hud.big.active() || hud.timer.ref || hud.statMs || hud.help.active());
    if (show) for (const auto& c:hud.counters) values|=c.ref!=nullptr;
    unsigned textures[scm::SpriteCommands::Slots+1]{};
    if (sprites.dirty || sprites.count) preview::scriptTextures(world,sprites,textures);
    const auto& credits=vm.rules().presentation.credits;
    if (!vm.tripOffered() && !credits.running && !caption && !sprites.count && !text.count && !vm.panel(0) && !vm.panel(1) && !fade.alpha && !values) return;
    glDisable(GL_TEXTURE_2D);
    glPushMatrix();
    glLoadIdentity();
    const float scale=fminf(width/640,height/480);
    auto canvas=[&] {
        glTranslatef((width-scale*640)/2,(height-scale*480)/2,0);
        glScalef(scale,scale,1);
    };
    canvas();
    if (vm.tripOffered()) {
        mp::Session::Label l{};
        l.x=320; l.y=403; l.bottom=580; l.right=610;
        l.w=.46f; l.h=.95f; l.style=1; l.flags=8|16;
        l.colour=0xffffffff; l.background=0xff000000; l.outline=1;
        snprintf(l.text,sizeof l.text,"Aim + Right   Skip trip");
        layoutLabel(l,640,480,true,false,0,true);
    }
    if (credits.running) {
        // CCredits::Render uses the same GXT row order and clock as the VM.
        const int offset=int(credits.elapsed/credits.pixelMs);
        mp::Session::Label l{};
        l.x=320; l.bottom=600; l.right=620;
        l.w=.46f; l.h=.95f; l.style=1; l.flags=8|16;
        l.colour=0xffffffff; l.background=0xff000000; l.outline=1;
        for (int row=offset>credits.height ? (offset-credits.height)/credits.spacing : 0;
             row<credits.rows(); ++row) {
            int y=credits.height+row*credits.spacing-offset;
            if (y>=credits.height) break;
            char key[16];
            snprintf(key,sizeof key,"CRED%03d",credits.key(row));
            if (const char* line=pc_scm::messageText(key)) {
                snprintf(l.text,sizeof l.text,"%s",line);
                l.y=y*2.5f;
                layoutLabel(l,640,480,true,false,0,true);
            }
        }
    }
    scriptQuads(sprites,textures,true);
    if (show && hud.titleBeforeFade) missionPrint(hud,true);
    if (fade.alpha) {
        glLoadIdentity();
        glDisable(GL_TEXTURE_2D);
        glColor4ub(fade.r,fade.g,fade.b,fade.alpha*255/31);
        glRectf(0,0,width,height);
        canvas();
    }
    scriptQuads(sprites,textures,false);
    if (caption && !fade.alpha) {
        if (const char* line=subtitleText(caption)) {
            mp::Session::Label l{};
            l.x=320; l.y=390; l.bottom=560; l.right=600;
            l.w=.46f; l.h=.95f; l.style=1; l.flags=8|16;
            l.colour=0xffffffff; l.background=0xff000000; l.outline=1;
            snprintf(l.text,sizeof l.text,"%s",line);
            layoutLabel(l,640,480,true,false,0,true);
        }
    } else if (values && !fade.alpha) {
        missionValues(hud);
        if (vm.conversation().visible()) conversationHud(vm.conversation());
        else missionPrint(hud,false);
    }
    if (show && !hud.titleBeforeFade) missionPrint(hud,true);
    glDisable(GL_TEXTURE_2D);
    for (int i=0;i<text.count;++i) scriptLine(text.lines[i],fade.alpha);
    glScalef(2.5f,2.5f,1);
    for (int slot=0;slot<2;++slot) if (const auto* panel=vm.panel(slot)) scriptPanel(*panel);
    glPopMatrix();
}
}

namespace {
// MPF1 records are byte arrays, independent of target endianness and alignment.
struct MaterialFont {
    uint8_t advance[256],mask[256][24][24];
};
const MaterialFont* materialFont(mem::Scratch& scratch,const char* name,bool& bold) {
    FILE* f=files::open("game:/data/mpfonts.bin","rb");
    if (!f) return nullptr;
    uint8_t header[5];
    long offset=-1;
    bool exactBold=false;
    if (fread(header,1,5,f)==5 && !memcmp(header,"MPF1",4) && header[4]<=32) {
        for (unsigned i=0;i<header[4];++i) {
            char face[65];
            if (fread(face,1,sizeof face,f)!=sizeof face || face[63]) break;
            if (!strcasecmp(face,name) && (bold || !face[64])) {
                offset=ftell(f);
                exactBold=face[64]!=0;
                if (exactBold==bold) break;
            }
            if (fseek(f,sizeof(MaterialFont),SEEK_CUR)) break;
        }
    }
    MaterialFont* result=nullptr;
    if (offset>=0 && !fseek(f,offset,SEEK_SET)) {
        result=static_cast<MaterialFont*>(scratch.alloc(sizeof(MaterialFont)));
        if (result && fread(result,1,sizeof *result,f)!=sizeof *result) result=nullptr;
    }
    fclose(f);
    if (result && exactBold) bold=false;
    return result;
}
}

// Rasterize from the same atlas on GL, VitaGL and PICA. No platform font paths.
unsigned mp_text_texture(const mp_material* m) {
    if (!font) return 0;
    ++signAge;
    Sign* slot=signs;
    for (auto& s:signs) {
        if (s.id && !memcmp(&s.style,m,sizeof *m)) { s.age=signAge; return s.id; }
        if (s.age<slot->age) slot=&s;
    }
    static uint32_t pixels[256*256];
    static const int sizes[][2]={{64,32},{64,32},{64,64},{128,32},{128,64},{128,128},
        {256,32},{256,64},{256,128},{256,256},{512,64},{512,128},{512,256},{512,512},{1024,512}};
    int index=m->size/10;
    if (index<1 || index>14) index=8;
    int scale=(sizes[index][0]+255)/256;
    int w=sizes[index][0]/scale,h=sizes[index][1]/scale;
    for (int i=0;i<w*h;i++) pixels[i]=swapRB(m->background);
    int height=(m->fontSize+scale-1)/scale;
    if (height<5) height=5;
    // Resolve font names locally. Never open a path supplied by a server.
    // Prefer an installed face, then a metric-compatible local alias.
    const char* name=m->texture;
    mem::Scratch scratch;
    bool syntheticBold=m->bold;
    auto native=materialFont(scratch,name,syntheticBold);
    if (!native) {
        static constexpr struct { const char *alias,*face; } fonts[]={
            {"Helvetica","Arial"},{"Arial Black","Arial"},{"sans-serif","Arial"},
            {"Microsoft Sans Serif","Tahoma"},{"MS Sans Serif","Tahoma"},
            {"Times","Times New Roman"},{"serif","Times New Roman"},
            {"Courier","Courier New"},{"monospace","Courier New"},{"Consolas","Courier New"}
        };
        for (auto f:fonts) if (!strcasecmp(name,f.alias)) {
            if (!strcasecmp(name,"Arial Black")) syntheticBold=true;
            name=f.face;
            native=materialFont(scratch,name,syntheticBold);
            break;
        }
    }
    bool fixed=!strncasecmp(name,"Courier",7) || !strcasecmp(name,"monospace") || !strcasecmp(name,"Consolas");
    unsigned style=1;
    if (!strcasecmp(name,"Gothic") || !strncasecmp(name,"Old English",11)) style=0;
    if (!strcasecmp(name,"Menu") || !strcasecmp(name,"Impact")) style=2;
    if (!strncasecmp(name,"Pricedown",9)) style=3;
    unsigned face=(style==0 || style==2) && alternateFont ? 0 : 1;
    float aspect=!strcasecmp(name,"Arial Narrow") ? .63f : fixed ? .88f : 1.f;
    float unit=height*aspect/28.f;
    unsigned colour=m->color;
    int y=0;
    const char* p=m->text;
    while (*p && y<h) {
        const char* start=p;
        unsigned scan=colour;
        float width=0;
        auto glyph=[&](unsigned ch) {
            if (ch=='\t') ch=' ';
            return native ? int(ch) : letterIndex(ch,style);
        };
        auto advance=[&](unsigned ch) {
            float width=native ? native->advance[glyph(ch)]*height/24.f : unit*letterWidth(face,glyph(ch),!fixed);
            return width*(ch=='\t' ? 4 : 1);
        };
        while (*p) {
            unsigned ch=nextChar(p,scan,m->color);
            if (!ch || ch=='\n') break;
            width+=advance(ch);
        }
        float pen=m->align==1 ? (w-width)*.5f : m->align==2 ? w-width : 0;
        while (start<p) {
            unsigned ch=nextChar(start,colour,m->color);
            if (!ch || ch=='\n') break;
            int g=glyph(ch),left=g%16*16,top=g/16*20;
            int x=lroundf(pen),step=native ? height : int(fmaxf(1,32*unit));
            pen+=advance(ch);
            if (!g || x>=w || x+step<=0) continue;
            int rows=g>=192 ? 16 : 20;
            for (int j=0;j<height && j+y<h;j++) for (int i=0;i<step;i++) {
                if (x+i<0 || x+i>=w) continue;
                unsigned alpha=native ? native->mask[g][j*24/height][i*24/step] : fontMask[face][top+j*rows/height][left+i*16/step];
                if (alpha<32) continue;
                auto& pix=pixels[(y+j)*w+x+i];
                unsigned ink=swapRB(colour);
                // Blend coverage in straight-alpha space, including transparent signs.
                unsigned a=(ink>>24)*alpha/255,b=(pix>>24)*(255-a)/255;
                if (!a) continue;
                unsigned result=(a+b)<<24;
                for (int k=0;k<24;k+=8)
                    result|=((((ink>>k)&255)*a+((pix>>k)&255)*b)/(a+b))<<k;
                pix=result;
                if (syntheticBold && x+i+1<w) pixels[(y+j)*w+x+i+1]=result;
            }
        }
        y+=height;
    }
    slot->style=*m;
    slot->age=signAge;
    if (slot->id) glDeleteTextures(1,&slot->id);
    bindNew(slot->id);
#ifndef __3DS__
    // Many DFF faces use UVs in the second tile. PICA already uses GPU_REPEAT.
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
#endif
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels);
    return slot->id;
}

extern "C" void pc_hud_map(float x,float y,float size) {
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,map);
    glColor3ub(255,255,255);
    glBegin(GL_QUADS);
    glTexCoord2f(0,0); glVertex2f(x,y);
    glTexCoord2f(1,0); glVertex2f(x+size,y);
    glTexCoord2f(1,1); glVertex2f(x+size,y+size);
    glTexCoord2f(0,1); glVertex2f(x,y+size);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}
extern "C" void pc_hud_close() {
    for (auto& s:signs) { if (s.id) glDeleteTextures(1,&s.id); s={}; }
    zone={}; vehicle={};
    free(dictionary);
    dictionary=nullptr;
    textureIndex=0;
    glDeleteTextures(IconCount,icons);
    memset(icons,0,sizeof icons);
    glDeleteTextures(1,&map);
    glDeleteTextures(1,&font);
    glDeleteTextures(1,&alternateFont);
    glDeleteTextures(1,&chatFont);
    chatFont=0;
    alternateFont=map=font=job=missing=0;
    memset(tiles,0,sizeof tiles);
    range=180;
}
