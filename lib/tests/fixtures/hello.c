// Freestanding AMD64 console program. This crosses the ABI in both directions:
// strchr returns a guest address, which guest code checks and passes to _cputs.
__declspec(dllimport) char *__cdecl strchr(const char *, int);
__declspec(dllimport) int __cdecl _cputs(const char *);
__declspec(dllimport) __declspec(noreturn) void ExitProcess(unsigned);

__declspec(dllimport) void *RtlGetCurrentPeb(void);
__declspec(dllimport) unsigned short *GetCommandLineW(void);
__declspec(dllimport) int runtime_ready(void);

unsigned check_memory(void **peb, unsigned short mode);

static volatile unsigned char image_data[3 * 1024 * 1024];

void start(void) {
    if (image_data[sizeof(image_data)-1]) ExitProcess(8);
    image_data[sizeof(image_data)-1]=1;
    void **peb;
    __asm__("movq %%gs:0x60,%0" : "=r"(peb));
    if (peb != RtlGetCurrentPeb() || *(unsigned short *)peb[2] != 0x5a4d) ExitProcess(3);
    unsigned short *cmd = GetCommandLineW();
    if (cmd != *(unsigned short **)((char *)peb[4] + 0x78) || !cmd[0]) ExitProcess(4);
    /* KernelBase caches the startup command line, even if the PEB field changes. */
    unsigned short **field = (unsigned short **)((char *)peb[4] + 0x78);
    *field = cmd + 1;
    if (GetCommandLineW() != cmd) ExitProcess(6);
    *field = cmd;
    if (_cputs((void *)0) != -1) ExitProcess(7);
    if (runtime_ready() != 42) ExitProcess(5);
    unsigned error = check_memory(peb,cmd[0]);
    if (error) ExitProcess(error);
    char message[] = "console:Hello from process.wasm!\n";
    char *separator = strchr(message, ':');
    if (separator != message + 7) ExitProcess(1);
    if (_cputs(separator + 1)) ExitProcess(2);
    ExitProcess(42);
}
