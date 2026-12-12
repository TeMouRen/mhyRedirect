#pragma once

#include <Windows.h>

#include <vector>

namespace detour_threads
{
class UpdateScope
{
public:
    UpdateScope() = default;
    UpdateScope(const UpdateScope&) = delete;
    UpdateScope& operator=(const UpdateScope&) = delete;
    ~UpdateScope();

    LONG EnlistAll();

private:
    std::vector<HANDLE> handles_;
};
}