// Host test of the operator-signed manifest (signed_manifest.h) with the
// vendored Monocypher. The vector is signed by Graywolf's Go code
// (pkg/radioota/manifest_test.go writes testdata/signed_manifest_v1.txt).
#include "signed_manifest.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace labota;

static std::vector<uint8_t> hex(const std::string& s) {
    std::vector<uint8_t> out;
    for(size_t i=0;i+1<s.size();i+=2)out.push_back(uint8_t(std::stoul(s.substr(i,2),nullptr,16)));
    return out;
}

static void rfc8032() {
    // RFC 8032 section 7.1, test 1 (empty message).
    auto pub=hex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
    auto sig=hex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
    assert(crypto_ed25519_check(sig.data(),pub.data(),nullptr,0)==0);
    sig[0]^=1;
    assert(crypto_ed25519_check(sig.data(),pub.data(),nullptr,0)!=0);
}

int main(int argc,char** argv) {
    rfc8032();
    std::ifstream file(argc>1?argv[1]:"tools/lora_ota/testdata/signed_manifest_v1.txt");
    std::string label,value,publicText,manifestText;
    while(file>>label>>value) {
        if(label=="public_key")publicText=value;
        if(label=="manifest")manifestText=value;
    }
    auto pub=hex(publicText);
    auto m=hex(manifestText);
    assert(pub.size()==32 && m.size()==MANIFEST_BYTES);

    Keyring keys;
    assert(verifyManifest(m.data(),m.size(),keys)==KEY); // no key installed
    keys.slots[0].present=true;keys.slots[0].id=7;memcpy(keys.slots[0].publicKey,pub.data(),32);
    assert(verifyManifest(m.data(),m.size(),keys)==OK);

    // Rotation: the key may sit in either slot; a different key id is unknown.
    Keyring second;second.slots[1]=keys.slots[0];
    assert(verifyManifest(m.data(),m.size(),second)==OK);
    second.slots[1].id=8;
    assert(verifyManifest(m.data(),m.size(),second)==KEY);
    // Revocation: a removed key gives KEY immediately.
    Keyring removed=keys;removed.slots[0].present=false;
    assert(verifyManifest(m.data(),m.size(),removed)==KEY);
    // Same id, different public key: the signature fails.
    Keyring wrong=keys;wrong.slots[0].publicKey[5]^=0x40;
    assert(verifyManifest(m.data(),m.size(),wrong)==SIGNATURE);

    auto altered=[&](size_t at,uint8_t x) {auto c=m;c[at]^=x;return verifyManifest(c.data(),c.size(),keys);};
    assert(altered(12,1)==SIGNATURE);   // image SHA-256
    assert(altered(8,1)==SIGNATURE);    // image size
    assert(altered(76,1)==SIGNATURE);   // issue time
    assert(altered(80,1)==SIGNATURE);   // version text
    assert(altered(104,1)==SIGNATURE);  // signature
    assert(altered(167,1)==SIGNATURE);
    assert(altered(1,1)==KEY);          // key id 6, not installed
    assert(altered(0,3)==UNSUPPORTED);  // format 2
    assert(altered(2,1)==FORMAT);       // delta package without a base
    assert(altered(2,2)==FORMAT);       // unknown package type
    assert(altered(3,1)==FORMAT);       // flags
    assert(altered(44,1)==FORMAT);      // base hash on a complete image
    assert(altered(103,'X')==FORMAT);   // byte after the version NUL
    assert(altered(7,1)==FORMAT);       // unknown board
    assert(verifyManifest(m.data(),m.size()-1,keys)==FORMAT);

    // Version text rules: 24 bytes all used, or a NUL then NUL padding.
    uint8_t v[24]{};
    assert(!manifestVersionValid(v));
    memcpy(v,"4.0.2",5);assert(manifestVersionValid(v));
    v[10]='A';assert(!manifestVersionValid(v));
    memset(v,'A',24);assert(manifestVersionValid(v));
    v[3]=0x7f;assert(!manifestVersionValid(v));

    // The window manifest must describe the signed decoded image.
    WindowManifest w;w.board=0x484C5633;w.size=1806144;
    for(int i=0;i<32;++i)w.sha[i]=uint8_t(i);
    assert(manifestCovers(m.data(),w)==OK);
    w.coding=WindowManifest::DEFLATE_PAGES;w.size=900000;w.imageSize=1806144;
    assert(manifestCovers(m.data(),w)==OK); // compressed stream, same decoded image
    w.imageSize=1806145;assert(manifestCovers(m.data(),w)==MISMATCH);
    w.imageSize=1806144;w.sha[31]^=1;assert(manifestCovers(m.data(),w)==MISMATCH);
    w.sha[31]^=1;w.board=0x51524C50;assert(manifestCovers(m.data(),w)==WRONG_BOARD);

    // A delta manifest covers a patch only, a complete one never covers a patch.
    w.board=0x484C5633;assert(manifestCovers(m.data(),w)==OK);
    auto d=m;d[2]=PACKAGE_DELTA;d[60]=1;
    assert(manifestFields(d.data(),d.size())==OK && verifyManifest(d.data(),d.size(),keys)==SIGNATURE);
    assert(manifestCovers(d.data(),w)==MISMATCH);
    w.coding=WindowManifest::DELTA_PAGES;
    assert(manifestCovers(d.data(),w)==OK && manifestCovers(m.data(),w)==MISMATCH);

    uint8_t sha[32];for(int i=0;i<32;++i)sha[i]=uint8_t(i);
    assert(manifestNames(m.data(),0x484C5633,1806144,sha)==OK);
    assert(manifestNames(m.data(),0x54474732,1806144,sha)==WRONG_BOARD);
    assert(manifestNames(m.data(),0x484C5633,1806143,sha)==MISMATCH);
    std::puts("signed manifest: all checks passed");
}
