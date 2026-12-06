#include "wine/exception.h"
/* The console runtime currently terminates the process on a guest fault. */
#undef __TRY
#undef __EXCEPT_ALL
#undef __EXCEPT_PAGE_FAULT
#undef __ENDTRY
#define __TRY if (1)
#define __EXCEPT_ALL else
#define __EXCEPT_PAGE_FAULT else
#define __ENDTRY
extern int enter_dll(void *, void *, UINT, void *);
#undef GetExceptionCode
#define GetExceptionCode() STATUS_ACCESS_VIOLATION
