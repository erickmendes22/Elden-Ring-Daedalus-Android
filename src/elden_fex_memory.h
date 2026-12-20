#pragma once
#include <FEXCore/Config/Config.h>

// Apply after loading all layers and before creating the FEX context.
inline void elden_fex_memory() {
  using namespace FEXCore::Config;
  Set(CONFIG_TSOENABLED, "0");
  Set(CONFIG_VECTORTSOENABLED, "0");
  Set(CONFIG_MEMCPYSETTSOENABLED, "0");
  Set(CONFIG_HALFBARRIERTSOENABLED, "0");
}
