#include "pack.h"
#include "src/game/world_area.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <zlib.h>

static vw_header h;
static vw_record source[VW_LIMIT];
static Record records[VW_LIMIT];
static vw_place places[VW_PLACES+1];
static vw_catalog catalog;
static bool needed[VW_LIMIT];
alignas(16) static unsigned char raw[VW_MAX],packed[VW_MAX+65536],dest[VW_MAX];

static void check(bool ok) {
    if (!ok) { std::fprintf(stderr,"PSP conversion failed (bad data or I/O)\n"); std::exit(1); }
}

// world.vw stores R in the high nibble. GU_PSM_4444 expects R in the
// low nibble, in blocks of eight 16-byte rows. Average RGB by coverage.
static void texture(Record& r,unsigned w,unsigned hgt) {
    r.width=std::min(w,64u);
    r.height=std::min(hgt,64u);
    check(dimension(r.width) && dimension(r.height) && !(w%r.width) && !(hgt%r.height));
    unsigned dx=w/r.width,dy=hgt/r.height,n=dx*dy;
    auto pixels=reinterpret_cast<const uint16_t*>(raw);
    auto out=reinterpret_cast<uint16_t*>(dest);
    for (unsigned y=0;y<r.height;++y) for (unsigned x=0;x<r.width;++x) {
        unsigned sum[3]{},a=0;
        for (unsigned j=0;j<dy;j++) for (unsigned i=0;i<dx;i++) {
            unsigned p=pixels[(y*dy+j)*w+x*dx+i];
            a+=p&15;
            for (unsigned k=0;k<3;k++) sum[k]+=((p>>(12-4*k))&15)*(p&15);
        }
        unsigned value=((a+n/2)/n)<<12;
        if (a) for (unsigned k=0;k<3;k++) value|=((sum[k]+a/2)/a)<<(4*k);
        out[((y/8)*(r.width/8)+x/8)*64+(y%8)*8+x%8]=value;
    }
    r.size=2*r.width*r.height;
}

static void mesh(Record& r,unsigned size) {
    unsigned at=0;
    auto copy=[&](const void* p,unsigned bytes) {
        check(bytes<=sizeof dest-r.size);
        memcpy(dest+r.size,p,bytes);
        r.size+=bytes;
    };
    while (at<size) {
        pc_geometry g;
        check(sizeof g<=size-at);
        memcpy(&g,raw+at,sizeof g);
        at+=sizeof g;
        copy(&g,sizeof g);
        check(g.vertices && g.vertices<65536 && g.vertices<=(size-at)/sizeof(pc_vertex));
        for (unsigned i=0;i<g.vertices;i++) {
            pc_vertex v;
            memcpy(&v,raw+at,sizeof v);
            at+=sizeof v;
            Vertex p{v.uv[0],v.uv[1],v.xyz[0],v.xyz[1],v.xyz[2]};
            check(std::isfinite(p.u+p.v+p.x+p.y+p.z));
            r.radius=std::max(r.radius,std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z));
            copy(&p,sizeof p);
        }
        for (unsigned i=0;i<g.batches;i++) {
            pc_batch b;
            check(sizeof b<=size-at);
            memcpy(&b,raw+at,sizeof b);
            at+=sizeof b;
            unsigned t=vw_texture(&b);
            check(t<=h.records && (!t || source[t].width));
            needed[t]=true;
            Batch out{b.count,t,0xff000000u | unsigned(b.color[2])<<16 | unsigned(b.color[1])<<8 | b.color[0]};
            copy(&out,sizeof out);
            check(b.count && !(b.count%3) && b.count<65536);
            unsigned bytes=(b.count*2+3)&~3u;
            check(bytes<=size-at);
            for (unsigned j=0;j<b.count;j++) check(reinterpret_cast<uint16_t*>(raw+at)[j]<g.vertices);
            copy(raw+at,bytes);
            at+=bytes;
        }
    }
}

int main(int argc,char** argv) {
    if (argc!=3) return 2;
    FILE* in=fopen(argv[1],"rb");
    check(in && fread(&h,sizeof h,1,in)==1 && h.magic==VW_MAGIC && h.records && h.records<VW_LIMIT && h.places && h.places<=VW_PLACES);
    unsigned a=h.records*sizeof(vw_record),b=h.places*sizeof(vw_place);
    check(!fseek(in,h.directory,SEEK_SET) && fread(source+1,1,a,in)==a && fread(places+1,1,b,in)==b && fread(&catalog,sizeof catalog,1,in)==1);
    uLong crc=crc32(0,(Bytef*)(source+1),a);
    crc=crc32(crc,(Bytef*)(places+1),b);
    check(crc32(crc,(Bytef*)&catalog,sizeof catalog)==h.checksum);
    for (unsigned i=1;i<=h.places;i++) {
        auto& p=places[i];
        check(p.mesh && p.mesh<=h.records && !source[p.mesh].width && p.parent<=h.places);
        if (world::visibleInArea(p.area,0) && (p.on==p.off || (p.on<p.off ? p.on<=12 && p.off>12 : p.on<=12 || p.off>12)))
            needed[p.mesh]=true;
        else p.mesh=0;
    }
    FILE* out=fopen(argv[2],"wb");
    check(out && !fseek(out,sizeof h,SEEK_SET));
    unsigned count[2]{};
    // Discover texture references while emitting exterior meshes.
    for (int pass=0;pass<2;pass++) for (unsigned i=1;i<=h.records;i++) {
        const auto& s=source[i];
        if (!needed[i] || bool(s.width)!=bool(pass)) continue;
        check(s.compressed && s.compressed<=sizeof packed && s.size && s.size<=sizeof raw);
        uLongf n=s.size;
        check(!fseek(in,s.offset,SEEK_SET) && fread(packed,1,s.compressed,in)==s.compressed &&
              uncompress(raw,&n,packed,s.compressed)==Z_OK && n==s.size);
        auto& r=records[i];
        if (pass) {
            check(s.width<=VW_SIDE && s.height<=VW_SIDE && s.size==2u*s.width*s.height);
            texture(r,s.width,s.height);
        } else mesh(r,s.size);
        long offset=ftell(out);
        check(offset>=0);
        r.offset=(offset+15)&~15u;
        check(!fseek(out,r.offset,SEEK_SET) && fwrite(dest,1,r.size,out)==r.size);
        ++count[pass];
    }
    h.directory=ftell(out);
    h.magic=Magic;
    h.checksum=crc32(crc32(0,(Bytef*)(records+1),a),(Bytef*)(places+1),b);
    check(fwrite(records+1,1,a,out)==a && fwrite(places+1,1,b,out)==b &&
          !fseek(out,0,SEEK_SET) && fwrite(&h,sizeof h,1,out)==1 && !fclose(out));
    fclose(in);
    printf("PSP exterior: %u meshes, %u swizzled textures, %u bytes\n",count[0],count[1],h.directory+a+b);
}
