#pragma once

#include <cstddef>

namespace early_guard
{
void AcquireReportModuleLocks();
size_t LockedModuleCount();
}
