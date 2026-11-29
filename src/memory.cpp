// LL 加载器的硬性校验：mod 必须导出 ll_memory_operator_overrided 符号，
// 也就是把 new/delete 统一交给 LL 的默认分配器。整份工程只允许一个 TU 包含它。
#include "ll/api/memory/MemoryOperators.h"
