#include <stddef.h>
#include <stdarg.h>
#include "windef.h"
#include "winternl.h"
int swprintf(WCHAR *, size_t, const WCHAR *, ...);
int _stricmp(const char *,const char *);
size_t wcslen(const WCHAR *);
WCHAR *wcscpy(WCHAR *,const WCHAR *), *wcscat(WCHAR *,const WCHAR *), *wcschr(const WCHAR *,WCHAR), *wcsrchr(const WCHAR *,WCHAR);
int wcsnicmp(const WCHAR *,const WCHAR *,size_t),wcsncmp(const WCHAR *,const WCHAR *,size_t);
int wcsicmp(const WCHAR *, const WCHAR *), wcscmp(const WCHAR *, const WCHAR *);
unsigned long wcstoul(const WCHAR *, WCHAR **, int);
