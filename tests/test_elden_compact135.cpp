#include "elden_compact135.h"
#include <array>
#include <cassert>
#include <random>
#include <cstdio>
struct Head {unsigned count{}; static constexpr unsigned MaxImages=16;};
using Sharp=std::array<unsigned,8>;
using Entry=std::array<unsigned long long,6>;
using Table=EldenCompact135::Table<Head,unsigned long long,Sharp,Entry,256>;
int main(){
 Table a(false),b(true);
 std::mt19937 gen(166);
 for(unsigned i=0;i<120000;i++){
   unsigned slot=gen()%a.size(),n=gen()%16+1;
   std::array<unsigned long long,16> hashes;
   std::array<Sharp,16> sharps;
   std::array<Entry,16> entries;
   for(unsigned j=0;j<n;j++){
     hashes[j]=gen();for(auto& x:sharps[j])x=gen();for(auto& x:entries[j])x=gen();
   }
   bool exact=gen()%2;auto s=exact?sharps.data():nullptr;
   a[slot].count=b[slot].count=n;
   a.Save(a[slot],n,hashes.data(),s,entries.data());
   b.Save(b[slot],n,hashes.data(),s,entries.data());
   assert(a.Equal(a[slot],n,hashes.data(),s)&&b.Equal(b[slot],n,hashes.data(),s));
   assert(std::equal(a.Data(a[slot],n),a.Data(a[slot],n)+n,b.Data(b[slot],n)));
   hashes[gen()%n]^=1;
   assert(!a.Equal(a[slot],n,hashes.data(),s)&&!b.Equal(b[slot],n,hashes.data(),s));
 }
 puts("PASS 120000 exact compact/legacy sets");
}
