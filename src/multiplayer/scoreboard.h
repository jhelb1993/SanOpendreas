#pragma once
#include "src/multiplayer/session.h"
#include <algorithm>
#include <cstring>

namespace mp {
// CScoreboard::UpdateList. Keep IDs, never pointers into the streamed player pool.
struct ScoreList {
    enum Order { Default, Name, Points };
    Order order=Default;
    uint16_t ids[1000]{};
    int count{},selected{},pressed=-1;
    unsigned revision{};
    unsigned identity{};
    bool confirmed=true;

    void refresh(const Session& g, Order next) {
        if (count && revision==g.scoreRevision && order==next) return;
        const unsigned keep=count ? ids[selected] : g.id;
        if (order!=next) pressed=-1;
        order=next;
        revision=g.scoreRevision;
        count=0;
        if (g.id<1000) ids[count++]=g.id;
        for (unsigned i=0;i<1000;i++) {
            if (i!=g.id && !g.scores[i].npc && *g.nickname(i)) ids[count++]=i;
        }
        if (order!=Default) std::sort(ids,ids+count,[&](unsigned a,unsigned b) {
            if (order==Name) {
                int cmp=std::strcmp(g.nickname(a),g.nickname(b));
                if (cmp) return cmp<0;
            } else if (g.scores[a].points!=g.scores[b].points) {
                return g.scores[a].points>g.scores[b].points;
            }
            // Equal keys retain the original local-first, ascending ID order.
            return a!=b && (a==g.id || (b!=g.id && a<b));
        });
        selected=int(std::find(ids,ids+count,keep)-ids);
        if (selected==count || g.scores[keep].joined!=identity) {
            selected=0;
            confirmed=false;
            pressed=-1;
        }
        if (count) identity=g.scores[ids[selected]].joined;
    }
    void select(const Session& g,int row) {
        selected=row;
        identity=g.scores[ids[row]].joined;
        confirmed=true;
    }
    bool click(const Session& g,int row,int clicks) {
        if (row<0 || row>=count || clicks<=0) return false;
        bool accept=clicks==2 && pressed==ids[row];
        select(g,row);
        pressed=clicks==1 ? ids[row] : -1;
        return accept;
    }
};
}
