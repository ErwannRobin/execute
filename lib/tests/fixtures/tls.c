// Static TLS template data and callbacks, with the TLS directory a C runtime
// would normally supply.
typedef void (*tls_callback_fn)(void *, unsigned long, void *);
__declspec(dllimport) int _cputs(const char *);
__declspec(dllimport) __declspec(noreturn) void ExitProcess(unsigned);

#pragma section(".tls", read, write)
#pragma section(".tls$ZZZ", read, write)
#pragma section(".CRT$XLA", read)
#pragma section(".CRT$XLZ", read)
#pragma section(".CRT$XLM", read)
__declspec(allocate(".tls")) char _tls_start = 0;
__declspec(allocate(".tls$ZZZ")) char _tls_end = 0;
unsigned _tls_index;

__declspec(thread) int seeded = 40;
__declspec(thread) int zeroed[64];
static unsigned callbacks;

static void on_tls(void *module, unsigned long reason, void *reserved)
{
    if (reason == 1 /* DLL_PROCESS_ATTACH */ && seeded == 40) {
        ++seeded;
        ++callbacks;
    }
}
__declspec(allocate(".CRT$XLA")) const tls_callback_fn __xl_a = 0;
__declspec(allocate(".CRT$XLM")) const tls_callback_fn tls_callback = on_tls;
__declspec(allocate(".CRT$XLZ")) const tls_callback_fn __xl_z = 0;

const struct {
    const void *start, *end, *index, *callbacks;
    unsigned zero_fill, characteristics;
} _tls_used = { &_tls_start, &_tls_end, &_tls_index, &__xl_a + 1, 0, 0 };

void start(void)
{
    if (callbacks != 1 || seeded != 41) ExitProcess(1);
    for (int i = 0; i < 64; ++i) if (zeroed[i]) ExitProcess(2);
    zeroed[63] = 1;
    _cputs("tls ok\n");
    ExitProcess(42);
}
