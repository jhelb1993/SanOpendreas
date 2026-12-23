#pragma once
#include "hit.h"
#include <cstring>

namespace mp::world_text {
// CLabelPool::Draw tests the owner's range before applying its offset.
inline float distance2(const Spawn& a,const Spawn& b) {
    const float x=a.x-b.x,y=a.y-b.y,z=a.z-b.z;
    return x*x+y*y+z*z;
}
inline bool visible(const Spawn& observer,const Spawn& owner,float range) {
    return distance2(observer,owner)<=range*range;
}
inline Spawn transform(const Spawn& pose,float x,float y,float z) {
    float v[]={x,y,z};
    HitFrame(pose).world(v);
    return {pose.x+v[0],pose.y+v[1],pose.z+v[2]};
}
inline Spawn head(const Spawn& pose,const HitPose& bones,bool sampled,bool seated,bool duck) {
    // CPed::GetBonePosition(8) maps to HAnim BONE_HEAD (tag 5).
    constexpr int index=4;
    static_assert(HitPose::tags[index]==5);
    if (sampled && (bones.mask&(1u<<index))) {
        const auto* v=bones.joint[index];
        return transform(pose,v[0],v[1],v[2]);
    }
    return transform(pose,0,0,seated ? .65f : duck ? .22f : .8f);
}
inline float bubbleLift(float distance,unsigned rows) {
    const float extra=rows ? float(rows-1) : 0.f;
    return .2f+.02f*extra+distance*(.065f+.0125f*extra);
}
// CChatBubble::Add / FormatChatBubbleText. Wrap at 36 bytes, backing
// up at most 12 bytes to a space. Keep colour escapes intact.
inline void wrap(char (&out)[256],const uint8_t* input,unsigned length) {
    out[0]=0;
    if (length>144) return;
    memcpy(out,input,length);
    out[length]=0;
    char* line=out;
    while (*line) {
        const size_t n=strcspn(line,"\n");
        if (n<=36) {
            line+=n;
            if (*line) ++line;
            continue;
        }
        unsigned cut=36;
        while (cut>24 && line[cut]!=' ') --cut;
        if (line[cut]!=' ') {
            cut=36;
            for (unsigned j=29;j<36;++j)
                if (line[j]=='{' && strspn(line+j+1,"0123456789abcdefABCDEF")==6 && line[j+7]=='}')
                    cut=j;
            memmove(line+cut+1,line+cut,strlen(line+cut)+1);
        }
        line[cut]='\n';
        line+=cut+1;
    }
}
}
