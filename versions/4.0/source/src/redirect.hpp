#pragma once

#include "config.hpp"

namespace redirect
{
bool Install(const config::Settings& settings);
bool InstallNativeFallback(const config::Settings& settings);
}