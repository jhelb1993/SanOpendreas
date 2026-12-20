#pragma once
#include "session.h"
#include <cmath>

namespace mp {
// Same right/forward axes as unoccupied sync. A mode-1 hit is expressed
// in the victim's frame. Mode 2 carries a translation in world axes.
struct HitFrame {
    float right[3],forward[3],up[3];
    explicit HitFrame(const Spawn& pos) {
        float h=pos.angle*.01745329252f,c=cosf(h),s=sinf(h);
        float p=sinf(pos.pitch),q=cosf(pos.pitch),r=sinf(pos.roll),t=cosf(pos.roll);
        right[0]=c*t-s*p*r; right[1]=s*t+c*p*r; right[2]=-q*r;
        forward[0]=-s*q; forward[1]=c*q; forward[2]=p;
        up[0]=c*r+s*p*t; up[1]=s*r-c*p*t; up[2]=q*t;
    }
    // Angular velocity on the wire is a world-space vector in radians
    // per simulation tick. The renderer uses Z-X-Y Euler angles.
    // The road solver stores horizontal components relative to heading.
    // Aircraft and finite differences of network poses use Euler rates.
    static void worldRates(const Spawn& p,float* rates,bool euler=true) {
        float h=p.angle*.01745329252f,c=cosf(h),s=sinf(h);
        float x=rates[0],y=rates[1];
        if (euler) { rates[2]+=y*sinf(p.pitch); y*=cosf(p.pitch); }
        rates[0]=c*x-s*y; rates[1]=s*x+c*y;
    }
    static void localRates(const Spawn& p,const float* omega,float& pitch,float& roll,float& yaw,bool euler=true) {
        float h=p.angle*.01745329252f,c=cosf(h),s=sinf(h),q=cosf(p.pitch);
        pitch=c*omega[0]+s*omega[1];
        roll=c*omega[1]-s*omega[0];
        yaw=omega[2];
        if (euler) {
            roll=fabsf(q)>.01f ? roll/q : 0;
            yaw-=roll*sinf(p.pitch);
        }
    }
    void advance(Spawn& out,const float* omega,float dt) const {
        float speed=sqrtf(omega[0]*omega[0]+omega[1]*omega[1]+omega[2]*omega[2]);
        if (speed*dt<.000001f) return;
        float c=cosf(speed*dt),s=sinf(speed*dt)/speed,k=(1-c)/(speed*speed);
        auto rotate=[&](const float* v,int i) {
            int j=(i+1)%3,l=(i+2)%3;
            float dot=v[0]*omega[0]+v[1]*omega[1]+v[2]*omega[2];
            return c*v[i]+s*(omega[j]*v[l]-omega[l]*v[j])+k*dot*omega[i];
        };
        float x=rotate(forward,0),y=rotate(forward,1);
        out.pitch=atan2f(rotate(forward,2),hypotf(x,y));
        if (x*x+y*y>1e-10f) {
            out.angle=atan2f(-x,y)*57.29578f;
            out.roll=atan2f(-rotate(right,2),rotate(up,2));
        } else {
            out.angle=atan2f(rotate(right,1),rotate(right,0))*57.29578f;
            out.roll=0;
        }
    }
    void local(float* v) const {
        auto dot=[&](const float* axis) { return axis[0]*v[0]+axis[1]*v[1]+axis[2]*v[2]; };
        float x=dot(right),y=dot(forward),z=dot(up);
        v[0]=x; v[1]=y; v[2]=z;
    }
    void world(float* v) const {
        float x=v[0],y=v[1],z=v[2];
        for (int i=0;i<3;i++) v[i]=right[i]*x+forward[i]*y+up[i]*z;
    }
};
// HAnim joints in the same local coordinate frame as a mode-1 impact.
// Compare distance to the surface of each limb, including bent elbows/knees.
struct HitPose {
    static constexpr int tags[]={1,2,3,4,5,32,33,34,22,23,24,41,42,43,51,52,53};
    float joint[17][3]{};
    unsigned mask{},stamp{};
    void set(int tag,float x,float y,float z) {
        for (unsigned i=0;i<17;i++) if (tags[i]==tag) {
            joint[i][0]=x; joint[i][1]=y; joint[i][2]=z;
            mask|=1u<<i;
            return;
        }
    }
    struct Segment { unsigned char a,b,part; float radius; };
    static constexpr Segment segments[]={
        {0,1,4,.16f},{1,2,3,.19f},{2,3,3,.15f},{4,4,9,.135f},
        {5,6,5,.085f},{6,7,5,.075f},{8,9,6,.085f},{9,10,6,.075f},
        {11,12,7,.11f},{12,13,7,.085f},{14,15,8,.11f},{15,16,8,.085f}
    };
    // Ray versus finite cylinders capped with spheres. The direction is
    // unit length and range already includes walls and earlier intersections.
    unsigned trace(const float* origin,const float* dir,float& range) const {
        // Move the ray origin just before the nearest joint. Squaring
        // long ranges in the discriminant otherwise loses grazing hits.
        float advance=range;
        for (unsigned j=0;j<17;j++) if (mask&(1u<<j)) {
            float along=0;
            for (unsigned k=0;k<3;k++) along+=(joint[j][k]-origin[k])*dir[k];
            advance=fminf(advance,along);
        }
        advance=fmaxf(0,advance-.25f); // All capsule radii are below .25 m.
        float point[3];
        for (unsigned k=0;k<3;k++) point[k]=origin[k]+advance*dir[k];
        float remaining=range-advance;
        unsigned result=traceNear(point,dir,remaining);
        if (result) range=advance+remaining;
        return result;
    }
private:
    unsigned traceNear(const float* origin,const float* dir,float& range) const {
        unsigned result=0;
        for (auto s:segments) {
            if (!(mask&(1u<<s.a)) || !(mask&(1u<<s.b))) continue;
            float ll=0,ld=0,lo=0,od=0,oo=0;
            for (int i=0;i<3;i++) {
                float l=joint[s.b][i]-joint[s.a][i],o=origin[i]-joint[s.a][i];
                ll+=l*l; ld+=l*dir[i]; lo+=l*o; od+=o*dir[i]; oo+=o*o;
            }
            const float before=range;
            float rr=s.radius*s.radius;
            auto cap=[&](float dot,float sq) {
                float disc=dot*dot-sq+rr;
                if (sq<=rr) range=0;
                else if (disc>=0 && dot<=0) range=fminf(range,fmaxf(0,-dot-sqrtf(disc)));
            };
            cap(od,oo);
            if (range<before) result=s.part;
            if (ll<1e-8f) continue;
            cap(od-ld,oo-2*lo+ll);
            if (range<before) result=s.part;
            float a=ll-ld*ld,b=ll*od-ld*lo,c=ll*(oo-rr)-lo*lo;
            if (c<=0 && lo>=0 && lo<=ll) { if (before>0) result=s.part; range=0; return result; }
            float disc=b*b-a*c;
            if (a<=1e-8f || disc<0) continue;
            float t=(-b-sqrtf(disc))/a,along=lo+t*ld;
            if (t>=0 && t<range && along>=0 && along<=ll) { range=t; result=s.part; }
        }
        return result;
    }
public:
    unsigned part(const float* hit,unsigned now,float* surface=nullptr) const {
        if (now-stamp>150 || (mask&31)!=31) return 0;
        float best=.12f;
        unsigned result=0;
        for (auto s:segments) {
            if (!(mask&(1u<<s.a)) || !(mask&(1u<<s.b))) continue;
            float length=0,dot=0,distance=0;
            for (int i=0;i<3;i++) {
                float d=joint[s.b][i]-joint[s.a][i],v=hit[i]-joint[s.a][i];
                length+=d*d; dot+=v*d; distance+=v*v;
            }
            float t=length>0 ? fminf(1,fmaxf(0,dot/length)) : 0;
            float gap=sqrtf(fmaxf(0,distance+t*(t*length-2*dot)))-s.radius;
            if (gap<best) { best=gap; result=s.part; }
        }
        if (surface) *surface=fabsf(best);
        return result;
    }
};
// Compare plausible times against the closest match. A stationary target
// or a return to the same point cannot date a moving obstruction.
struct ImpactMatch {
    float best=.55f*.55f;
    uint32_t stamp{},first{},last{};
    bool found{};
    bool consider(float error,uint32_t t) {
        if (!(error<.55f*.55f)) return false;
        // Samples arrive newest first. Keep the span of near ties.
        if (!found || error+.0025f<best) first=last=t;
        else if (error<=best+.0025f) first=t;
        if (error>=best) return false;
        best=error;
        stamp=t;
        found=true;
        return true;
    }
    ImpactTime time() const { return {stamp,found && last-first<=50}; }
};
// Project the reported impact onto a short, continuous interval. Offsets
// follow the target axes in mode 1 and stay in world space in mode 2.
inline bool betweenHits(const Spawn& a,const Spawn& b,unsigned span,const float* point,
                        const float* offset,unsigned mode,float& t,Spawn& pose,float& error,
                        float minTravel=.1f) {
    if (!span || span>75) return false;
    const float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
    const float yaw=remainderf(b.angle-a.angle,360.f);
    const float pitch=b.pitch-a.pitch,roll=remainderf(b.roll-a.roll,6.2831853f);
    const float limit=.15f+.09f*span;
    if (dx*dx+dy*dy+dz*dz>limit*limit || fabsf(yaw)>30 || fabsf(pitch)>.5f || fabsf(roll)>.5f) return false;
    float u[]={offset[0],offset[1],offset[2]},v[]={offset[0],offset[1],offset[2]};
    if (mode==1) { HitFrame(a).world(u); HitFrame(b).world(v); }
    float x=dx+v[0]-u[0],y=dy+v[1]-u[1],z=dz+v[2]-u[2];
    float length=x*x+y*y+z*z;
    if (length<minTravel*minTravel) return false;
    t=((point[0]-a.x-u[0])*x+(point[1]-a.y-u[1])*y+(point[2]-a.z-u[2])*z)/length;
    if (!(t>0 && t<1)) return false;
    pose={a.x+t*dx,a.y+t*dy,a.z+t*dz,a.angle+t*yaw,a.skin,a.pitch+t*pitch,a.roll+t*roll};
    float delta[]={offset[0],offset[1],offset[2]};
    if (mode==1) HitFrame(pose).world(delta);
    x=point[0]-pose.x-delta[0]; y=point[1]-pose.y-delta[1]; z=point[2]-pose.z-delta[2];
    error=x*x+y*y+z*z;
    return true;
}
// BulletSync has no shot timestamp. Match the reported impact to the
// closest recent local frame. Never move a player or re-run world physics.
struct HitHistory {
    struct Sample {
        Spawn centre;
        HitPose pose;
    };
    static constexpr unsigned Capacity=16, Window=400;
    Sample frames[Capacity]{};
    unsigned next{},count{},vehicle{},seat{};
    void context(unsigned car,unsigned place) {
        if (car!=vehicle || place!=seat) clear();
        vehicle=car;
        seat=place;
    }
    void clear() { next=count=0; }
    void record(const Spawn& centre,const HitPose& pose) {
        if ((pose.mask&31)!=31) return;
        if (count && pose.stamp-frames[(next+Capacity-1)%Capacity].pose.stamp<25) return;
        frames[next]={centre,pose};
        next=(next+1)%Capacity;
        if (count<Capacity) ++count;
    }
    unsigned part(const float* point,const float* offset,unsigned mode,unsigned now,ImpactTime* time=nullptr) const {
        if (time) *time={};
        if (mode!=1 && mode!=2) return 0;
        unsigned result=0;
        ImpactMatch match,surfaceMatch;
        unsigned surfacePart=0;
        // The root can stay fixed through a crouch or arm raise. BulletSync
        // reports the first contact, so prefer a matching capsule surface
        // over empty space or a point deep inside a different pose.
        auto sample=[&](const HitPose& pose,const float* relative,float error,unsigned stamp,bool closest) {
            if (!closest && !(error<=.05f*.05f)) return;
            float gap=0;
            const unsigned part=pose.part(relative,pose.stamp,&gap);
            if (closest) result=part;
            if (part && error<=.05f*.05f && gap<=.035f &&
                surfaceMatch.consider(error+gap*gap,stamp)) surfacePart=part;
        };
        for (unsigned i=0;i<count;++i) {
            const auto& f=frames[(next+Capacity-1-i)%Capacity];
            if (now-f.pose.stamp>Window) break;
            float world[]={offset[0],offset[1],offset[2]};
            float local[]={offset[0],offset[1],offset[2]};
            const HitFrame axes(f.centre);
            if (mode==1) axes.world(world);
            else axes.local(local);
            float dx=point[0]-f.centre.x-world[0],dy=point[1]-f.centre.y-world[1],dz=point[2]-f.centre.z-world[2];
            float error=dx*dx+dy*dy+dz*dz;
            if (i) {
                const auto& b=frames[(next+Capacity-i)%Capacity];
                const unsigned span=b.pose.stamp-f.pose.stamp;
                Spawn centre;
                float t,residual;
                if (betweenHits(f.centre,b.centre,span,point,offset,mode,t,centre,residual,.01f)) {
                    HitPose blended=f.pose;
                    blended.mask&=b.pose.mask;
                    for (unsigned j=0;j<17;j++) for (unsigned k=0;k<3;k++)
                        blended.joint[j][k]+=t*(b.pose.joint[j][k]-blended.joint[j][k]);
                    float rel[]={offset[0],offset[1],offset[2]};
                    if (mode==2) HitFrame(centre).local(rel);
                    const unsigned stamp=f.pose.stamp+unsigned(t*span+.5f);
                    sample(blended,rel,residual,stamp,match.consider(residual,stamp));
                }
            }
            sample(f.pose,local,error,f.pose.stamp,match.consider(error,f.pose.stamp));
        }
        // Repeated surface contacts can identify a limb without dating
        // the shot. Keep the timestamp ambiguous for moving cover.
        if (!match.time().valid && surfaceMatch.found) {
            if (time) *time=surfaceMatch.time();
            return surfacePart;
        }
        if (time) *time=match.time();
        return result ? result : surfacePart;
    }
};
// Date cover from the target's inferred impact time. Prefer bracketing
// observations. For sparse data retain the nearest sample within 25 ms.
template<class Sample,class Pose,class Blend>
bool coverAt(const Sample* frames,unsigned next,unsigned count,uint32_t now,ImpactTime time,
             Pose& out,Blend blend) {
    const unsigned age=now-time.stamp;
    if (!time.valid || age>HitHistory::Window) return false;
    const Sample *nearest=nullptr,*newer=nullptr;
    unsigned distance=26;
    for (unsigned i=0;i<count;++i) {
        const auto& f=frames[(next+HitHistory::Capacity-1-i)%HitHistory::Capacity];
        const unsigned elapsed=now-f.stamp;
        if (elapsed>HitHistory::Window) break;
        const unsigned gap=age>elapsed ? age-elapsed : elapsed-age;
        if (gap<distance) { distance=gap; nearest=&f; }
        if (elapsed>=age) {
            if (gap && newer) {
                const unsigned span=newer->stamp-f.stamp;
                if (span<=75 && blend(f.pose,newer->pose,float(gap)/span,span,out)) return true;
            }
            break;
        }
        newer=&f;
    }
    if (!nearest) return false;
    out=nearest->pose;
    return true;
}

inline bool continuousCover(float dx,float dy,float dz,unsigned span) {
    const float limit=.15f+.09f*span;
    return dx*dx+dy*dy+dz*dz<=limit*limit;
}

// ObjectPose stores local axes as rows. Blend unit quaternions on the
// short arc so rotating doors retain a rigid collision basis.
template<class Pose>
bool blendProp(const Pose& a,const Pose& b,float t,unsigned span,Pose& out) {
    if (!continuousCover(b.pos[0]-a.pos[0],b.pos[1]-a.pos[1],b.pos[2]-a.pos[2],span)) return false;
    float q[4],r[4],dot=0;
    a.quaternion(q);
    b.quaternion(r);
    for (int i=0;i<4;i++) dot+=q[i]*r[i];
    if (!(fabsf(dot)>=.9659258f)) return false; // cos(30 degrees / 2)
    for (int i=0;i<4;i++) q[i]+=t*((dot<0 ? -r[i] : r[i])-q[i]);
    if (!out.setQuaternion(q[0],q[1],q[2],q[3])) return false;
    for (int i=0;i<3;i++) out.pos[i]=a.pos[i]+t*(b.pos[i]-a.pos[i]);
    return true;
}
struct VehicleHistory {
    struct Sample { Spawn pose; uint32_t stamp; };
    Sample frames[HitHistory::Capacity]{};
    unsigned next{},count{};
    Sample anchor{};
    void clear() { next=count=0; }
    void record(const Spawn& p,uint32_t now) {
        const auto& a=anchor.pose;
        if (!count || fabsf(p.x-a.x)>.02f || fabsf(p.y-a.y)>.02f || fabsf(p.z-a.z)>.02f ||
            fabsf(p.angle-a.angle)>.5f || fabsf(p.pitch-a.pitch)>.01f || fabsf(p.roll-a.roll)>.01f)
            anchor={p,now};
        if (count && now-frames[(next+HitHistory::Capacity-1)%HitHistory::Capacity].stamp<25) return;
        frames[next]={p,now};
        next=(next+1)%HitHistory::Capacity;
        if (count<HitHistory::Capacity) ++count;
    }
    bool cover(uint32_t now,ImpactTime time,Spawn& out) const {
        return coverAt(frames,next,count,now,time,out,
            [](const Spawn& a,const Spawn& b,float t,unsigned span,Spawn& p) {
                const float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
                const float yaw=remainderf(b.angle-a.angle,360.f),pitch=b.pitch-a.pitch;
                const float roll=remainderf(b.roll-a.roll,6.2831853f);
                if (!continuousCover(dx,dy,dz,span) || fabsf(yaw)>30 ||
                    fabsf(pitch)>.5f || fabsf(roll)>.5f) return false;
                p={a.x+t*dx,a.y+t*dy,a.z+t*dz,a.angle+t*yaw,a.skin,a.pitch+t*pitch,a.roll+t*roll};
                return true;
            });
    }
    bool stationary(uint32_t now) const {
        return count && now-anchor.stamp>=HitHistory::Window &&
            now-frames[(next+HitHistory::Capacity-1)%HitHistory::Capacity].stamp<=150;
    }
    bool local(const float* point,float* offset,uint32_t now,unsigned mode=2,ImpactTime* time=nullptr) const {
        Spawn interpolated{};
        const Spawn* centre=nullptr;
        ImpactMatch match;
        for (unsigned i=0;i<count;++i) {
            const auto& f=frames[(next+HitHistory::Capacity-1-i)%HitHistory::Capacity];
            if (now-f.stamp>HitHistory::Window) break;
            float delta[]={offset[0],offset[1],offset[2]};
            if (mode==1) HitFrame(f.pose).world(delta);
            const float x=point[0]-delta[0]-f.pose.x,y=point[1]-delta[1]-f.pose.y,z=point[2]-delta[2]-f.pose.z;
            if (i) {
                const auto& b=frames[(next+HitHistory::Capacity-i)%HitHistory::Capacity];
                const unsigned span=b.stamp-f.stamp;
                Spawn pose;
                float t,error;
                if (betweenHits(f.pose,b.pose,span,point,offset,mode,t,pose,error) &&
                    match.consider(error,f.stamp+unsigned(t*span+.5f))) {
                    interpolated=pose;
                    centre=&interpolated;
                }
            }
            if (match.consider(x*x+y*y+z*z,f.stamp)) centre=&f.pose;
        }
        if (time) *time=match.time();
        if (!centre) return false;
        if (mode==2) HitFrame(*centre).local(offset);
        return true;
    }
};
inline unsigned hitPart(float side,float height,bool crouched) {
    if (crouched) height+=.46f;
    if (height>.54f) return 9;
    if (height<-.25f) return side>0 ? 8 : 7;
    if (height>.02f && fabsf(side)>.21f) return side>0 ? 6 : 5;
    return height<-.10f ? 4 : 3;
}
}
