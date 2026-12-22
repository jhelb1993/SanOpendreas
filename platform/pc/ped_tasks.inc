// CTaskComplexFollowNodeRoute. Search a bounded neighbourhood of the
// current waypoint. Only the next edge survives until the following step.
Node* closestPath(const State& s) {
    Node* best=nullptr;
    float limit=35;
    for (auto& a:areas) {
        if (!a.count || s.x+limit<a.left || s.x-limit>a.right || s.y+limit<a.bottom || s.y-limit>a.top) continue;
        for (unsigned i=0;i<a.count;i++) {
            auto& n=a.nodes[i];
            float d=hypotf(n.x-s.x,n.y-s.y);
            if (d<limit && fabsf(n.z-s.z)<3 && n.count && openPath(n)) { limit=d; best=&n; }
        }
    }
    return best;
}
Node* routeEdge(Node* start,Node* previous,float x,float y) {
    struct Step { Node *node,*first; };
    Step queue[64]={{start,nullptr}};
    float best=squared(start->x-x,start->y-y);
    Node* chosen=nullptr;
    unsigned count=1;
    for (unsigned j=0;j<count && count<64;j++) {
        const auto& n=*queue[j].node;
        for (unsigned i=0;i<n.count && count<64;i++) {
            auto link=areas[n.area].links[n.first+i];
            if (link.area>=64) continue;
            auto& a=areas[link.area];
            unsigned index=link.node-a.base;
            if (index>=a.count) continue;
            auto* b=a.nodes+index;
            if ((!j && previous==b) || !openPath(*b)) continue;
            unsigned k=0;
            while (k<count && queue[k].node!=b) ++k;
            if (k<count) continue;
            Node* first=j ? queue[j].first : b;
            queue[count++]={b,first};
            float d=squared(b->x-x,b->y-y);
            if (d<best) { best=d; chosen=first; }
        }
    }
    return chosen;
}
bool clearStep(const State& s,float x,float y) {
    float a[]={s.x,s.y,s.z+.8f},b[]={x,y,s.z+.8f};
    col::Hit hit;
    return !col::castCamera(a,b,hit);
}

bool stepFootGoal(Ped& p) {
    auto& s=p.state;
    auto& q=p.aim;
    auto& g=p.goal;
    const int op=p.command;
    const bool trail=op==0x0850, beside=op==0x0859, wander=op==0x05DE;
    const bool escape=op==0x05DA || op==0x05DB || op==0x05DC || op==0x0751;
    const bool smart=op==0x05DC || op==0x0751;
    if (s.car) return false;
    float x=q.point[0],y=q.point[1],z=q.point[2],radius=g.radius;
    int mode=q.mode;
    if (q.actor) {
        const auto* a=q.actor==1 ? nullptr : lookup(q.actor);
        if (q.actor!=1 && (!a || !a->health || !world::shareArea(s.area,a->area))) return false;
        const auto& cj=player::g;
        if (!a && !cj.health) return false;
        x=a ? a->x : cj.x; y=a ? a->y : cj.y; z=a ? a->z : cj.z;
        const float heading=a ? a->heading : cj.heading;
        auto& f=g.follow;
        if (trail) {
            f.next(s.x,s.y,s.z,false,x,y,z);
            if (f.count>1) radius=.45f;
        } else if (beside) {
            const float rx=cosf(heading)*1.1f,ry=sinf(heading)*1.1f;
            if (!f.sideMs) {
                int side=f.side ? f.side : ((s.x-x)*rx+(s.y-y)*ry<0 ? -1 : 1);
                auto open=[&](int sign) { return clearStep(s,x+rx*sign,y+ry*sign); };
                f.side=open(side) ? side : open(-side) ? -side : 0;
                f.sideMs=21;
            } else --f.sideMs;
            x+=f.side ? rx*f.side : ry; y+=f.side ? ry*f.side : -rx;
            radius=s.speed ? .34f : .55f;
        } else if (op==0x06A8) {
            const float angle=heading+g.angle*.017453293f;
            x-=sinf(angle)*radius; y+=cosf(angle)*radius;
            radius=fabsf(radius)<.75f ? .75f : .35f;
        }
        if (!escape) {
            mode=f.speed(squared(x-s.x,y-s.y),a ? a->speed : cj.speed,beside);
            f.pace=mode;
        }
    }
    if (q.car) {
        if (q.car<1 || q.car>pc_car::Capacity) return false;
        const auto& c=pc_car::cars[q.car-1];
        if (!c.exists || !c.health || !c.inArea(s.area)) return false;
        const auto& b=pc_car::modelFor(c.type).body;
        float cs=cosf(c.heading),sn=sinf(c.heading);
        float u=(s.x-c.x)*cs+(s.y-c.y)*sn,v=(s.y-c.y)*cs-(s.x-c.x)*sn;
        if (hypotf(u,v)<=radius && fabsf(s.z-c.z)<2.5f) return false;
        float lo[]={float(b.lower[0]),float(b.lower[1])},hi[]={float(b.upper[0]),float(b.upper[1])};
        scm::carApproach(u,v,lo,hi);
        x=c.x+u*cs-v*sn; y=c.y+u*sn+v*cs; z=c.z; radius=.42f;
    }
    float d=hypotf(x-s.x,y-s.y);
    if (escape) {
        if (d>=radius) return false;
        float dx=d>.01f ? (s.x-x)/d : -sinf(s.heading);
        float dy=d>.01f ? (s.y-y)/d : cosf(s.heading);
        if (smart && !clearStep(s,s.x+dx*1.6f,s.y+dy*1.6f)) {
            float side=clearStep(s,s.x-dy*1.6f,s.y+dx*1.6f) ? 1.f : -1.f;
            float a=dx; dx=-side*dy; dy=side*a;
        }
        x=s.x+dx*3; y=s.y+dy*3;
    } else if (!wander && d<=radius && (z< -100 || fabsf(s.z-z)<(q.car ? 2.5f : 1.5f))) {
        if (!trail && !beside) return false;
        animate(p.type,Idle,p.player,s.motion!=Idle);
        s.motion=Idle; s.speed=0;
        return true;
    }
    if (wander || op==0x05F5 || op==0x0A2E || op==0x05CF || op==0x06E2 ||
        op==0x074C || op==0x0823 || op==0x0603) {
        if (!g.planned) {
            g.planned=true;
            g.node=closestPath(s);
        }
        if (g.node && (wander ? !mayWander(*g.node) : (!openPath(*g.node) || d<2))) g.node=nullptr;
        if (g.node && squared(s.x-g.node->x,s.y-g.node->y)<.25f) {
            auto* next=wander ? nextNode(*g.node,g.previous) : routeEdge(g.node,g.previous,x,y);
            g.previous=g.node; g.node=next;
        }
        if (g.node) { x=g.node->x; y=g.node->y; }
        else if (wander) return false;
    }
    const Motion before=s.motion;
    moveTo(s,x,y,mode<=4 ? 1.3f : mode>=7 ? 5.6f : 4.25f,.04f);
    s.motion=mode<=4 ? Walk : Run;
    animate(p.type,s.motion,p.player,before!=s.motion);
    return true;
}
