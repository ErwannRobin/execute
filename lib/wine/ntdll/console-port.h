/* Device bindings for the console process. */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include "winbase.h"
#include "winioctl.h"
#include "wine/condrv.h"
#include "mtdll.h"
WINE_DEFAULT_DEBUG_CHANNEL(msvcrt);

#define InitializeCriticalSectionEx RtlInitializeCriticalSectionEx
#define EnterCriticalSection RtlEnterCriticalSection
#define LeaveCriticalSection RtlLeaveCriticalSection
#define DeleteCriticalSection RtlDeleteCriticalSection

/* The console profile exposes no invalid-parameter handler registration. */
static void (*invalid_parameter_handler)(const WCHAR *, const WCHAR *, const WCHAR *, unsigned, uintptr_t);
int *_errno(void);

#define OUTPUT_HANDLE ((HANDLE)1)
static HANDLE open_console(const char *name, DWORD access, DWORD share, void *sa, DWORD creation,
                           DWORD flags, HANDLE template)
{
    return !strcmp(name, "CONOUT$") && access == GENERIC_WRITE && creation == OPEN_EXISTING ?
        OUTPUT_HANDLE : INVALID_HANDLE_VALUE;
}
#define CreateFileA open_console

extern BOOL guest_console_write(const void *, DWORD);
static BOOL console_ioctl(HANDLE handle, DWORD code, void *in, DWORD length, void *out,
                          DWORD capacity, DWORD *read)
{
    return handle == OUTPUT_HANDLE && code == IOCTL_CONDRV_WRITE_FILE && guest_console_write(in, length);
}
