#pragma once

#include <cstdio>
#include <fcntl.h>
#include <io.h>

inline void useBinaryPipes()
{
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
}
