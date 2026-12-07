#pragma once
// windows.h for a shared header, in the order Winsock needs: a source that has not included windows.h yet gets
// winsock2.h first (which includes windows.h); one that has keeps the windows.h it chose.
#ifdef _WIN32
#ifndef _WINDOWS_
#include <winsock2.h>
#endif
#include <windows.h>
// The 16-bit pointer words windows.h still defines as empty macros: a variable named `near` or `far` (the server's
// world.cpp has one) would not compile.
#undef near
#undef far
#endif
