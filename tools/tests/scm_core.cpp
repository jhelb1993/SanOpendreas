// Exercise stock bytecode in the production VM without a Host. Only emit IDs
// after every assertion succeeds so a failed run cannot update the inventory.
#include "game/scm_vm.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <set>

namespace {
scm::Vm vm;
std::set<unsigned> covered;
unsigned current, checks;
#define CHECK(expr) do { if (!(expr)) { \
    std::fprintf(stderr,"SCM %04X line %d failed: %s\n",current,__LINE__,#expr); \
    std::exit(1); } } while (0)

enum Place { Global, Local, Literal };
struct Pair { Place a,b; };
constexpr Pair vars[]={{Global,Global},{Local,Local},{Global,Local},{Local,Global}};
constexpr Pair operands[]={{Global,Literal},{Local,Literal},{Literal,Global},{Literal,Local},
                           vars[0],vars[1],vars[2],vars[3]};
uint32_t bits(float x) {
    uint32_t u;
    std::memcpy(&u,&x,sizeof u);
    return u;
}

struct Script {
    uint8_t data[128]{};
    unsigned size=0;
    const scm::Thread* t;
    explicit Script(unsigned op) {
        current=op;
        CHECK(vm.openBuffer(data,sizeof data,128));
        int id=vm.startThread(0,0,"TEST");
        CHECK(id>=0);
        t=vm.thread(id);
        word(op);
    }
    void byte(unsigned v) { CHECK(size<sizeof data); data[size++]=uint8_t(v); }
    void word(unsigned v) { byte(v); byte(v>>8); }
    void literal(uint32_t v,bool fp=false) {
        byte(fp ? scm::PARAM_FLOAT : scm::PARAM_INT32);
        word(v); word(v>>16);
    }
    void operand(Place p,unsigned slot,uint32_t v,bool fp=false) {
        if (p==Literal) literal(v,fp);
        else if (p==Local) {
            byte(scm::PARAM_LOCAL_VAR); word(slot);
            t->locals[slot].u=v;
        } else {
            byte(scm::PARAM_GLOBAL_VAR); word(slot*4);
            vm.setGlobalInt(slot*4,int32_t(v));
        }
    }
    uint32_t value(Place p,unsigned slot) const {
        return p==Local ? t->locals[slot].u : uint32_t(vm.globalInt(slot*4));
    }
    void run(unsigned dt=20) {
        vm.update(dt,1);
        CHECK(t->active && !t->faulted && t->ip==size);
        CHECK(vm.stats().commandsExecuted==1 && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
        covered.insert(current&0x7fff);
        ++checks;
    }
};

void assignment(unsigned op,Pair pair,uint32_t src,uint32_t expected,bool fp=false) {
    Script s(op);
    s.operand(pair.a,2,123);
    s.operand(pair.b,3,src,fp);
    s.run();
    CHECK(s.value(pair.a,2)==expected);
    if (pair.b!=Literal) CHECK(s.value(pair.b,3)==src);
}

void arithmetic(unsigned op,Pair pair,uint32_t a,uint32_t b,uint32_t expected,bool fp=false,unsigned dt=20) {
    Script s(op);
    s.operand(pair.a,2,a);
    s.operand(pair.b,3,b,fp);
    s.run(dt);
    CHECK(s.value(pair.a,2)==expected);
    if (pair.b!=Literal) CHECK(s.value(pair.b,3)==b);
}

void numbers() {
    for (unsigned i=0;i<2;i++) {
        auto p=operands[i];
        assignment(4+2*i,p,-57,-57);
        assignment(5+2*i,p,bits(-2.75f),bits(-2.75f),true);
        assignment(0x4ae + i,p,31,31);
        for (bool fp:{false,true}) {
            for (int v:{-37,0,42,INT32_MIN}) {
                Script s(0x94+2*fp+i);
                s.operand(p.a,2,fp ? bits(float(v)) : uint32_t(v));
                s.run();
                CHECK(s.value(p.a,2)==(fp ? bits(std::fabs(float(v))) : v<0 ? 0u-uint32_t(v) : uint32_t(v)));
            }
        }
    }
    constexpr unsigned intCopies[]={0x84,0x85,0x8a,0x8b};
    constexpr unsigned floatCopies[]={0x86,0x87,0x88,0x89};
    constexpr unsigned toInt[]={0x8c,0x92,0x90,0x8e};
    for (unsigned i=0;i<4;++i) {
        assignment(intCopies[i],vars[i],-9,-9);
        assignment(floatCopies[i],vars[i],bits(-2.75f),bits(-2.75f));
        assignment(toInt[i],vars[i],bits(-2.75f),-2);
        assignment(toInt[i]+1,vars[i],-9,bits(-9.f));
    }
    // Known answers for -13 and 2, or -13.5 and 2. Include integer wrap
    // and division by zero without relying on signed overflow in the oracle.
    constexpr int result[]={-11,-15,-26,-6};
    constexpr float fraction[]={-11.5f,-15.5f,-27.f,-6.75f};
    constexpr uint32_t edge[]={0x80000000u,0x7fffffffu,0xfffffffeu,0x80000000u};
    for (unsigned k=0;k<4;k++) for (unsigned i=0;i<6;i++) {
        unsigned op=i<2 ? 8+k*4+i*2 : 0x58+k*8+(i-2)*2;
        Pair p=i<2 ? operands[i] : vars[i-2];
        if (k<2 && i>=4) p=vars[7-i];
        arithmetic(op,p,-13,2,result[k]);
        arithmetic(op+1,p,bits(-13.5f),bits(2),bits(fraction[k]),true);
        arithmetic(op,p,k%2 ? INT32_MIN : INT32_MAX,k==2 ? 2 : k==3 ? -1 : 1,edge[k]);
        if (k==3) {
            arithmetic(op,p,-7,0,-7);
            arithmetic(op+1,p,bits(9.f),0,bits(9.f),true);
        }
    }
    constexpr Pair timed[]={operands[0],operands[1],vars[0],vars[1],vars[3],vars[2]};
    for (unsigned i=0;i<12;++i) for (unsigned ms:{0,10,20,40,150}) {
        float delta=(ms>100 ? 100 : ms)/10.f;
        arithmetic(0x78+i,timed[i%6],bits(5),bits(2),bits(i<6 ? 5+delta : 5-delta),true,ms);
    }
}

enum Compare { Greater, AtLeast, Equal };
void compare(unsigned op,Pair p,Compare cmp,bool fp=false) {
    for (int a:{-3,-2,1}) for (bool negate:{false,true}) {
        Script s(op|(negate ? 0x8000 : 0));
        s.operand(p.a,2,fp ? bits(a+.25f) : uint32_t(a),fp);
        s.operand(p.b,3,fp ? bits(-1.75f) : uint32_t(-2),fp);
        s.run();
        bool expected=cmp==Greater ? a>-2 : cmp==AtLeast ? a>=-2 : a==-2;
        CHECK(s.t->condResult==(expected!=negate));
    }
}
void conditions() {
    for (unsigned i=0;i<8;i++) {
        compare(0x18+i,operands[i],Greater);
        compare(0x20+i,operands[i],Greater,true);
        compare(0x28+i,operands[i],AtLeast);
        compare(0x30+i,operands[i],AtLeast,true);
        compare(0x4b0+i,operands[i%4],i<4 ? Greater : AtLeast);
    }
    for (unsigned i=0;i<5;i++) {
        Pair p=i<2 ? operands[i] : vars[i-2];
        compare(0x38+i,p,Equal);
        compare(0x42+i,p,Equal,true);
        if (i<2) compare(0x4a3+i,p,Equal);
    }
    for (unsigned i=0;i<6;++i) for (int bit:{-1,0,11,31,32}) {
        Place dst=i<3 ? Global : Local;
        Place src=i%3==0 ? Literal : i%3==1 ? Global : Local;
        uint32_t mask=bit<0 || bit>31 ? 0u : 1u<<bit;
        for (uint32_t value:{0x5a5a5a5au,0xa5a5a5a5u}) {
            Script s(0x8b4+i);
            s.operand(dst,2,value); s.operand(src,3,bit);
            s.run();
            CHECK(s.t->condResult==bool(value&mask));
            arithmetic(0x8ba+i,{dst,src},value,bit,value|mask);
            arithmetic(0x8c0+i,{dst,src},value,bit,value&~mask);
        }
    }
}

void mathResult(unsigned op,std::initializer_list<float> input,float answer) {
    Script s(op);
    for (float x:input) s.literal(bits(x),true);
    s.operand(Global,2,bits(-123.f));
    s.run();
    CHECK(std::fabs(vm.globalFloat(8)-answer)<.0001f);
}
void maths() {
    mathResult(0x1fb,{6.25f},2.5f);
    mathResult(0x2f6,{-90},-1);
    mathResult(0x2f7,{180},-1);
    mathResult(0x425,{3.048f},10);
    mathResult(0x509,{-1,1,2,5},5);
    mathResult(0x50a,{1,2,3,3,5,9},7);
    mathResult(0x5a4,{3,0,0,-4},90);
    mathResult(0x5a4,{1,1,-1,-1},180);
    mathResult(0x604,{1,0},270);
    mathResult(0x604,{0,1},0);
    mathResult(0x656,{-720},0);
    mathResult(0x656,{-370},350);
    mathResult(0x656,{735},15);
    Script feet(0x42d);
    feet.literal(-10); feet.operand(Local,2,0);
    feet.run();
    CHECK(feet.t->locals[2].i==-32);

    // The width exceeds INT32_MAX. The first draw still lies within the
    // first 32768 values because the VM generates 15 random bits per draw.
    Script span(0x209);
    span.literal(INT32_MIN); span.literal(INT32_MAX);
    span.operand(Global,2,0);
    span.run();
    CHECK(vm.globalInt(8)<INT32_MIN+32768);
    for (unsigned op:{0x98,0x99,0x208,0x209}) {
        Script s(op);
        bool fp=op==0x98 || op==0x208;
        for (int i=0;i<6;++i) {
            if (i) s.word(op);
            if (op>=0x208) {
                s.literal(fp ? bits(-7.f) : uint32_t(-7),fp);
                s.literal(fp ? bits(5.f) : 5u,fp);
            }
            s.operand(Global,i,0xdeadbeefu);
        }
        vm.update(0,6);
        CHECK(!s.t->faulted && s.t->ip==s.size && vm.stats().commandsExecuted==6);
        CHECK(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
        bool different=false;
        for (int i=0;i<6;++i) {
            float v=fp ? vm.globalFloat(i*4) : float(vm.globalInt(i*4));
            if (op==0x98) CHECK(v>=0 && v<1);
            if (op==0x99) CHECK(v>=0 && v<=32767);
            if (op==0x208) CHECK(v>=-7 && v<=5);
            if (op==0x209) CHECK(v>=-7 && v<5);
            different|=vm.globalInt(4*i)!=vm.globalInt(0);
        }
        CHECK(different);
        covered.insert(op);
        checks+=6;
    }
}

void labels() {
    for (bool local:{false,true}) for (bool wide:{false,true}) {
        unsigned width=wide ? 16 : 8;
        unsigned tag=(wide ? scm::PARAM_GLOBAL_LONG_STR : scm::PARAM_GLOBAL_SHORT_STR)+local;
        auto ref=[&](Script& s) { s.byte(tag); s.word(local ? 2 : 8); };
        auto literal=[&](Script& s,const char* text) {
            s.byte(wide ? scm::PARAM_LONG_STR : scm::PARAM_SHORT_STR);
            for (unsigned i=0;i<width;++i) s.byte(i<std::strlen(text) ? text[i] : 0);
        };
        auto read=[&](Script& s,char* out) {
            for (unsigned i=0;i<width;i+=4) {
                auto value=s.value(local ? Local : Global,2+i/4);
                std::memcpy(out+i,&value,4);
            }
        };
        for (bool empty:{false,true}) {
            const char* text=empty ? "" : "ABC";
            Script s((wide ? 0x6d1 : 0x5a9)+local);
            ref(s); literal(s,text);
            s.run();
            char result[16]{};
            read(s,result);
            CHECK(!std::strcmp(result,text));
            s.word(0x844+wide*2+local); ref(s);
            s.word((wide ? 0x8f9 : 0x5ad)+local); ref(s); literal(s,"ABC");
            vm.update(0,1);
            CHECK(s.t->condResult==empty);
            vm.update(0,1);
            CHECK(!s.t->faulted && s.t->ip==s.size && s.t->condResult!=empty);
            CHECK(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
            covered.insert(0x844+wide*2+local);
            covered.insert((wide ? 0x8f9 : 0x5ad)+local);
            checks+=2;
        }
        Script concat(wide ? 0x98b : 0x98c);
        literal(concat,wide ? "0123456789" : "01234");
        literal(concat,"abcdefgh");
        ref(concat);
        concat.run();
        char result[16]{};
        read(concat,result);
        CHECK(!std::memcmp(result,wide ? "0123456789abcdef" : "01234abc",width));
    }
    Script hash(0x9a9);
    hash.byte(scm::PARAM_PASCAL_STR); hash.byte(4);
    for (char c:{'T','e','S','t'}) hash.byte(c);
    hash.operand(Local,2,0);
    hash.run();
    CHECK(hash.t->locals[2].u==0x11156c47u);
}

void multiStep() {
    // Exercise the first block, continuation and default (ignore padding).
    for (int key:{3,8,-1}) {
        Script s(0x871);
        auto arg=[&](int n) { s.byte(scm::PARAM_INT8); s.byte(n); };
        arg(key); arg(9); arg(1); arg(120);
        for (int i=0;i<16;++i) {
            if (i==7) s.word(0x872);
            arg(i<9 ? i : -1); arg(80+i*2);
        }
        vm.update(0,key==3 ? 1 : 2);
        CHECK(!s.t->faulted && s.t->ip==unsigned(key<0 ? 120 : 80+key*2));
        CHECK(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
        covered.insert(0x871);
        if (key!=3) covered.insert(0x872);
        checks+=vm.stats().commandsExecuted;
    }
    for (int decks:{1,2}) {
        Script cards(0x59d);
        cards.literal(decks);
        cards.word(0x59e); cards.operand(Global,2,0);
        cards.word(2); cards.literal(7);
        vm.update(0,1);
        int count[53]{};
        for (int i=0;i<decks*52;i++) {
            vm.update(0,2);
            int card=vm.globalInt(8);
            CHECK(!cards.t->faulted && cards.t->ip==7 && card>=1 && card<=52);
            CHECK(++count[card]<=decks);
        }
        CHECK(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
        covered.insert({0x59d,0x59e});
        checks+=vm.stats().commandsExecuted;
    }
    Script mini(0x9bd);
    mini.literal(1); mini.word(0x9be);
    mini.word(0x9bd); mini.literal(0); mini.word(0x9be);
    for (bool expected:{true,false}) {
        vm.update(0,2);
        CHECK(!mini.t->faulted && mini.t->condResult==expected);
    }
    CHECK(mini.t->ip==mini.size && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
    covered.insert({0x9bd,0x9be});
    checks+=4;
}

void flow() {
    Script nop(0);
    nop.run();
    Script timer(0x1bd);
    timer.operand(Global,3,0);
    timer.word(1);
    timer.literal(50);
    timer.word(0x1bd); timer.operand(Global,2,0);
    timer.word(0x4e);
    vm.update(10);
    CHECK(timer.t->active && timer.t->ip==12);
    // A network timer correction must not wake the script early.
    vm.setGameTimerOffset(100000);
    vm.update(49);
    CHECK(timer.t->ip==12 && !vm.globalInt(8));
    vm.update(1);
    CHECK(!timer.t->active && !timer.t->faulted && vm.globalInt(8)-vm.globalInt(12)==100050);
    vm.setGameTimerOffset(0);
    CHECK(vm.stats().commandsExecuted==4);
    covered.insert({1,0x1bd,0x4e});
    checks+=4;

    Script jump(2);
    jump.literal(16);
    jump.data[16]=0x50; jump.data[18]=scm::PARAM_INT8; jump.data[19]=24;
    jump.data[24]=0x51;
    vm.update(0,1);
    CHECK(jump.t->ip==16);
    vm.update(0,1);
    CHECK(jump.t->ip==24 && jump.t->stackDepth==1);
    vm.update(0,1);
    CHECK(jump.t->ip==20 && !jump.t->stackDepth && !jump.t->faulted);
    covered.insert({2,0x50,0x51});
    checks+=3;

    for (bool either:{false,true}) for (bool a:{false,true}) for (bool b:{false,true}) {
        Script s(0xd6);
        s.literal(either ? 21 : 1);
        for (bool v:{a,b}) {
            s.word(0x38); s.operand(Global,2,1); s.literal(v);
        }
        s.word(0x4d); s.literal(100);
        vm.update(0,4);
        bool expected=either ? a||b : a&&b;
        CHECK(!s.t->faulted && s.t->condResult==expected);
        CHECK(!s.t->andOrState && s.t->ip==(expected ? s.size : 100));
        covered.insert({0xd6,0x4d});
        checks+=4;
    }
    Script name(0x3a4);
    name.byte(scm::PARAM_SHORT_STR);
    for (char c:"TeSt123") name.byte(c);
    name.run();
    CHECK(!std::strcmp(name.t->name,"test123"));
    Script debug(0xa4e);
    debug.run();
    CHECK(vm.stats().debugCounter==1);
}
}

int main() {
    numbers();
    conditions();
    maths();
    labels();
    multiStep();
    flow();
    vm.shutdown();
    for (unsigned op:covered) std::printf("%04X\n",op);
    std::fprintf(stderr,"%u instructions checked across %zu stock opcodes\n",checks,covered.size());
}
