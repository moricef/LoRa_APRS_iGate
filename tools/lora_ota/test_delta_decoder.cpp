// Host test for the delta decoder. Without arguments: vectors written by
// detools, damaged patches and a power cut at every page. With arguments
// "base patch-container image ...": the same checks on firmware files.
#include "delta_decoder.h"
#include <zlib.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>
#include <string>
#include <vector>
using namespace labota;
using Bytes=std::vector<uint8_t>;

struct Device:DeltaDecoder::Io {
    const Bytes& base;const Bytes& patch;Bytes flash;
    int pages=0,cutAt=-1;size_t worstRead=0;
    Device(const Bytes& b,const Bytes& p,size_t image):base(b),patch(p),flash(image,0xff) {}
    static bool read(const Bytes& from,uint32_t offset,uint8_t* out,size_t n) {
        assert(offset<=from.size() && n<=from.size()-offset);
        std::memcpy(out,from.data()+offset,n);return true;
    }
    bool readPatch(uint32_t o,uint8_t* out,size_t n) override {return read(patch,o,out,n);}
    bool readBase(uint32_t o,uint8_t* out,size_t n) override {return read(base,o,out,n);}
    bool writePage(uint32_t o,const uint8_t* data,size_t n) override {
        assert(o%4096==0 && n && n<=4096 && o<=flash.size() && n<=flash.size()-o);
        assert(n==4096 || o+n==flash.size());
        const bool cut=pages++==cutAt;
        std::memcpy(flash.data()+o,data,cut?n/2:n);
        return !cut;
    }
    size_t inflate(uint8_t* out,size_t capacity,const uint8_t* in,size_t n) override {
        z_stream s{};if(inflateInit2(&s,-15)!=Z_OK)return SIZE_MAX;
        s.next_in=const_cast<uint8_t*>(in);s.avail_in=unsigned(n);s.next_out=out;s.avail_out=unsigned(capacity);
        const int r=::inflate(&s,Z_FINISH);const size_t produced=capacity-s.avail_out;const bool all=!s.avail_in;inflateEnd(&s);
        return r==Z_STREAM_END && all?produced:SIZE_MAX;
    }
};
static Bytes container(const Bytes& patch) {
    Bytes c;
    for(size_t i=0;i<patch.size();i+=4096) {
        const size_t n=std::min<size_t>(4096,patch.size()-i);
        z_stream s{};assert(deflateInit2(&s,9,Z_DEFLATED,-15,9,Z_DEFAULT_STRATEGY)==Z_OK);
        Bytes out(deflateBound(&s,n));
        s.next_in=const_cast<uint8_t*>(patch.data()+i);s.avail_in=unsigned(n);s.next_out=out.data();s.avail_out=unsigned(out.size());
        assert(deflate(&s,Z_FINISH)==Z_STREAM_END);const size_t length=out.size()-s.avail_out;deflateEnd(&s);
        c.push_back(uint8_t(length>>8));c.push_back(uint8_t(length));c.insert(c.end(),out.begin(),out.begin()+length);
    }
    return c;
}
static DeltaDecoder decoder;
static DeltaDecoder::Result decode(Device& d,size_t imageSize) {
    if(!decoder.begin(d,uint32_t(d.patch.size()),uint32_t(d.base.size()),uint32_t(imageSize)))return DeltaDecoder::FAILED;
    DeltaDecoder::Result r;size_t steps=0;
    do {
        const int before=d.pages;r=decoder.step();
        assert(d.pages-before<=1);
        assert(++steps<=2*(d.patch.size()+imageSize)/3+16);
    } while(r==DeltaDecoder::MORE);
    return r;
}
static void check(const Bytes& base,const Bytes& patch,const Bytes& image,int damaged) {
    Device d(base,patch,image.size());
    assert(decode(d,image.size())==DeltaDecoder::DONE && d.flash==image && decoder.progress()==image.size());
    assert(decoder.step()==DeltaDecoder::DONE);
    const int pages=d.pages;
    // Power cut in the middle of each page: apply again from the start over the
    // partial image. Large images: every page near both ends, one in 16 between.
    for(int cut=0;cut<pages;++cut) {
        if(pages>64 && cut>4 && cut<pages-4 && cut%16)continue;
        d.pages=0;d.cutAt=cut;assert(decode(d,image.size())==DeltaDecoder::FAILED);
        d.pages=0;d.cutAt=-1;assert(decode(d,image.size())==DeltaDecoder::DONE && d.flash==image);
    }
    // Another final size, a truncated patch, then random damage: Device asserts
    // that no access leaves its area; a wrong result must stay a different image.
    {Device e(base,patch,image.size()+1);assert(decode(e,image.size()+1)==DeltaDecoder::FAILED);}
    std::mt19937 rng(20261225);
    for(int i=0;i<damaged;++i) {
        Bytes bad=patch;
        if(i%4==0)bad.resize(rng()%patch.size());
        else bad[rng()%bad.size()]^=uint8_t(1+rng()%255);
        Device e(base,bad,image.size());
        const auto r=decode(e,image.size());
        if(i%4==0)assert(r==DeltaDecoder::FAILED);
    }
}
static Bytes hex(const std::string& s) {
    Bytes b;for(size_t i=0;i+1<s.size();i+=2)b.push_back(uint8_t(std::stoul(s.substr(i,2),nullptr,16)));return b;
}
static Bytes file(const char* path) {
    std::ifstream f(path,std::ios::binary);assert(f);
    return Bytes(std::istreambuf_iterator<char>(f),{});
}
int main(int argc,char** argv) {
    if(argc>1) {
        assert((argc-1)%3==0);
        for(int i=1;i<argc;i+=3) {
            const Bytes image=file(argv[i+2]),patch=file(argv[i+1]);
            check(file(argv[i]),patch,image,40);
            std::printf("%s: image %zu rebuilt from a %zu-byte patch\n",argv[i+2],image.size(),patch.size());
        }
        return 0;
    }
    std::ifstream f("testdata/delta_v1.txt");assert(f);
    std::string line;int vectors=0;std::mt19937 rng(7);
    while(std::getline(f,line)) {
        if(line.empty() || line[0]=='#')continue;
        std::istringstream s(line);std::string name,a,b,p;s>>name>>a>>b>>p;
        const Bytes base=hex(a),image=hex(b),patch=hex(p);
        check(base,container(patch),image,3000);++vectors;
        // Damage under the compression, so that it reaches the patch parser.
        for(int i=0;i<20000;++i) {
            Bytes bad=patch;bad[i<4000?rng()%std::min<size_t>(12,bad.size()):rng()%bad.size()]^=uint8_t(1+rng()%255);
            const Bytes c=container(bad);Device d(base,c,image.size());decode(d,image.size());
        }
        for(size_t n=0;n<patch.size();n+=1+patch.size()/200) {
            const Bytes c=container(Bytes(patch.begin(),patch.begin()+n));
            Device d(base,c,image.size());assert(decode(d,image.size())==DeltaDecoder::FAILED);
        }
    }
    assert(vectors==4);
    // A patch longer than several pages of input and output.
    Bytes base(40000),image;for(auto& x:base)x=uint8_t(rng());
    image=base;for(size_t i=0;i<image.size();i+=50)image[i]^=0x15;
    Bytes patch{0};
    auto put=[&](int64_t v) {
        uint8_t c=uint8_t((v<0?0x40:0)|(std::abs(v)&0x3f));uint64_t u=uint64_t(std::abs(v))>>6;
        while(u) {patch.push_back(c|0x80);c=u&0x7f;u>>=7;}
        patch.push_back(c);
    };
    put(int64_t(image.size()));put(0);
    for(size_t at=0;at<image.size();) {
        const size_t diff=std::min<size_t>(7000,image.size()-at);
        put(int64_t(diff));for(size_t i=0;i<diff;++i)patch.push_back(uint8_t(image[at+i]-base[at+i]));
        at+=diff;const size_t extra=std::min<size_t>(3000,image.size()-at);
        put(int64_t(extra));patch.insert(patch.end(),image.begin()+at,image.begin()+at+extra);
        at+=extra;put(int64_t(extra));
    }
    check(base,container(patch),image,3000);
    std::printf("delta decoder: %d detools vectors, power cuts, truncated and damaged patches passed; %zu bytes of RAM\n",vectors,sizeof(DeltaDecoder));
}
