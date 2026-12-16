// Run the actual device verifier against the built release and mutated headers.
#include "ota.h"
#include <cassert>
#include <cstdio>
#include <vector>
int main(int argc,char **argv) {
  assert(argc==2);
  FILE *f=fopen(argv[1],"rb"); assert(f);
  assert(!fseek(f,0,SEEK_END));
  auto n=ftell(f);
  assert(n>132 && n<=0x480000+132);
  rewind(f);
  std::vector<uint8_t> v(n);
  assert(fread(v.data(),1,n,f)==size_t(n));
  fclose(f);
  using namespace Mica::Update;
  assert(authenticate(v.data(),n));
  assert(!authenticate(v.data(),n-1));
  assert(!authenticate(v.data(),n+1));
  uint8_t hash[32];
  assert(!mbedtls_sha256(v.data()+headerLength,n-headerLength,hash,0));
  assert(!memcmp(v.data()+16,hash,sizeof(hash)));
  for (size_t i=0;i<headerLength;i++) {
    v[i]^=1;
    assert(!authenticate(v.data(),n));
    v[i]^=1;
  }
  v[n-1]^=1;
  assert(!mbedtls_sha256(v.data()+headerLength,n-headerLength,hash,0));
  assert(memcmp(v.data()+16,hash,sizeof(hash)));
  puts("OTA target, size, version, ECDSA, all 132 header byte mutations and firmware digest OK");
}
