#include "wine/debug.h"
/* The freestanding port has no Wine debug-output backend. */
#undef __WINE_GET_DEBUGGING_ERR
#define __WINE_GET_DEBUGGING_ERR(dbch) 0
#undef FAR
#define FAR
int _vsnprintf(char *, size_t, const char *, va_list);
int _snwprintf_s(WCHAR *, size_t, size_t, const WCHAR *, ...);
