#include "Common/Config.h"
#include "elden_fex_memory.h"
#include <cstdio>
#include <cstdlib>
extern char** environ;

static int flags() {
  using namespace FEXCore::Config;
  return int(Get_TSOENABLED()()) | (int(Get_VECTORTSOENABLED()()) << 1) |
         (int(Get_MEMCPYSETTSOENABLED()()) << 2) | (int(Get_HALFBARRIERTSOENABLED()()) << 3);
}

int main() {
  for (auto name : {"FEX_TSOENABLED","FEX_VECTORTSOENABLED","FEX_MEMCPYSETTSOENABLED","FEX_HALFBARRIERTSOENABLED"})
    setenv(name, "1", 1);
  FEXCore::Config::Initialize();
  FEXCore::Config::AddLayer(FEX::Config::CreateEnvironmentLayer(environ));
  FEXCore::Config::Load();
  const auto before = flags();
  elden_fex_memory();
  std::printf("TSO mask %d -> %d\n", before, flags());
  return before != 15 || flags() != 0;
}
