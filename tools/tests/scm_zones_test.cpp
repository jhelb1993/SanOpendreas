// Run from the repo root against the same info.zon used by the DS build.
#include "game/zones.h"
#include "mem/mem.h"
#include "platform/files.h"

#include <cassert>
#include <cstring>

CText TheText;
const GxtChar* CText::get(const char*) const { return nullptr; }

FILE* files::open(const char* path, const char* mode) {
	assert(!strncmp(path,"game:/",6));
	char file[128];
	snprintf(file,sizeof file,"nitrofs/%s",path+6);
	return fopen(file,mode);
}

void* mem::perm(size_t n, Tag tag, size_t align) {
	alignas(8) static unsigned char storage[32*1024];
	assert(n <= sizeof storage && tag == TAG_WORLD && align <= 8);
	return storage;
}

int main() {
	zones::preload();
	auto name = [](float x,float y,float z,bool info,const char* expected) {
		char out[8], padded[8]{};
		memset(out,0x55,8);
		memcpy(padded,expected,strlen(expected));
		zones::scriptName(x,y,z,info,out);
		assert(!memcmp(out,padded,8));
	};
	// Stacked Downtown boxes inside the larger LA box. Both use the same HUD key.
	name(1540,-1350,110.915f,true,"LDT5");
	name(1540,-1350,110.916f,true,"LDT8");
	name(1540,-1350,110.917f,false,"LDT");
	name(1540,-1350,336,true,"LA");
	name(9999,9999,9999,true,"");
	assert(!zones::contains("ldt8",1540,-1350,110.915f,false));
	assert(zones::contains("ldt8",1540,-1350,110.916f,false));
	assert(!zones::contains("LDT5",1540,-1350,110.917f,false));
	assert(zones::contains("gan",2400,-1700,14,true));
	assert(zones::contains("gan",2400,-1750,14,true));
	assert(!zones::contains("gan1",2400,-1750,14,false));
	assert(!zones::contains("gan",2400,-1700,111,true));
	assert(!zones::contains("GAN1",2222.55f,-1700,14,false));
	assert(zones::contains("GAN1",2222.56f,-1700,14,false));
}
