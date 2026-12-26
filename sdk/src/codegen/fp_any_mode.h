// ac1-nx (2026-12-26): fp_any_mode_functions = [addr, ...] in the codegen toml: in these functions every scalar float instruction is
// written in its any-mode form (rex/ppc/diet_ops.h and fp_any_mode.h: the same bits in either flush mode) and none of them asks for
// FPU mode. For functions whose scalar operations come in short stretches between VMX code, where each stretch cost two writes of
// the host's control register; a long scalar stretch is cheaper behind one switch (docs/ac1-any-mode.md has the choice and the list).
// The vector instructions ask for VMX mode as before.
#pragma once

#include <cstdint>
#include <unordered_set>

namespace rex::codegen {

/// The functions the config files name (filled by RecompilerConfig's loader, config.cpp).
std::unordered_set<uint32_t>& FpAnyModeFunctions();

}  // namespace rex::codegen
