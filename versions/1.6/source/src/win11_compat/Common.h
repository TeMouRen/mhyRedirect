#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <Windows.h>
#include <cstdarg>
#include <cstdio>
#include <string>

#define LODWORD(x) (*((uint32_t*)&(x)))

#define BLK ""
#define RED ""
#define GRN ""
#define YEL ""
#define BLU ""
#define MAG ""
#define CYN ""
#define WHT ""

namespace Common
{
void Log(const char* format, ...);
void Hexdump(const void* data, size_t size);
std::wstring PIDToProcessName(DWORD pid);
}

#define printf(...) Common::Log(__VA_ARGS__)
