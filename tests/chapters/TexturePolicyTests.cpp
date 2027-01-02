#include "TexturePolicy.h"
#include <cstdio>
#include <limits>

using namespace rnc::texture;
#define CHECK(request) do { if (!(request)) { \
    std::fprintf(stderr,"texture check failed on line %d: %s\n",__LINE__,#request); return 1; \
} } while (0)

static void samples(Filter& f, double ms, unsigned count) {
    for (unsigned i=0;i<count;++i) f.sample(ms);
}

int main() {
    Filter f;
    CHECK(!f.value() && !f.needsTiming());
    f.open(16,false,16,Filter::Large);
    CHECK(!f.value());
    f.open(16,true,1,Filter::Large);
    CHECK(!f.value());
    f.open(15,true,16,Filter::Large);
    CHECK(!f.value());
    f.open(0,true,16,Filter::Large);
    CHECK(!f.value());
    f.open(8,true,16,Filter::Virtual);
    CHECK(f.value()==2 && !f.needsTiming());
    f.open(16,true,8,Filter::Large);
    CHECK(f.value()==8 && f.needsTiming());
    samples(f,13.,63);
    CHECK(f.value()==8);
    f.sample(-1.);
    f.sample(std::numeric_limits<double>::quiet_NaN());
    f.sample(0.);
    CHECK(f.value()==8);
    f.sample(13.);
    CHECK(f.value()==4);
    samples(f,99.,200);
    CHECK(f.value()==4);
    samples(f,1.,200);
    CHECK(f.value()==8);
    samples(f,99.,1);
    CHECK(f.value()==8);
    f.open(16,true,16,Filter::Entry);
    samples(f,4.6,64);
    CHECK(f.value()==4);
    samples(f,9.,200);
    CHECK(f.value()==1);
    samples(f,5.8,200);
    CHECK(f.value()==4);
    samples(f,2.9,200);
    CHECK(f.value()==16);
    f.open(16,true,16,Filter::Small);
    samples(f,4.6,200);
    CHECK(f.value()==16);
    samples(f,11.,200);
    CHECK(f.value()==1);
    f.open(4,true,16,Filter::Integrated);
    samples(f,6.,64);
    CHECK(f.value()==1);
    samples(f,1.,200);
    CHECK(f.value()==4);
    f.open(2,true,16,Filter::Integrated);
    CHECK(f.value()==2);
    samples(f,6.,64);
    CHECK(f.value()==1);
    samples(f,3.,200);
    CHECK(f.value()==2);
    const uint32_t key=0x44126u;
    CHECK(directKey(key,true,0)==key);
    CHECK(directKey(key,false,16)==key);
    CHECK(directKey(key,true,16)==0x50126u);
    CHECK(directKey(key,true,1)==0x41126u);

    CHECK(!validImage(0,512,16384));
    CHECK(!validImage(1,1,0));
    CHECK(!validImage(32768,32768,32768));
    CHECK(validImage(16384,16384,16384));
    CHECK(!validImage(16385,1,16384));
    CHECK(validLevel(2048,1,11));
    CHECK(!validLevel(2048,1,12));
    CHECK(!validLevel(UINT32_MAX,1,32));
    CHECK(!validLevel(1,1,UINT32_MAX));
    CHECK(levelBytes(1,1,8)==8);
    CHECK(levelBytes(4,4,16)==16);
    CHECK(levelBytes(7,5,16)==64);
    CHECK(levelBytes(7,5,0)==140);
    CHECK(levelBytes(65536,65540,0)==0);
    CHECK(levelBytes(UINT32_MAX,32,8)==0);
    CHECK(levelBytes(4,4,4)==0);
    std::puts("adaptive sampler policy and mip bounds passed");
}
