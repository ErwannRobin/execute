__declspec(dllimport) int _cputs(const char *);
static int attached;

#ifdef PARENT_DLL
__declspec(dllimport) int leaf_ready(void);
__declspec(dllexport) int runtime_ready(void) { return attached; }
#else
__declspec(dllexport) int leaf_ready(void) { return attached; }
#endif

int DllMain(void *base, unsigned reason, void *reserved) {
#ifdef PARENT_DLL
    if (reason == 1) {
        if (!leaf_ready()) return 0;
        attached = 42;
        _cputs("parent attach\n");
    } else if (!reason) {
        _cputs(leaf_ready() ? "parent detach\n" : "out of order\n");
    }
#else
    if (reason == 1) {
        attached = 1;
        _cputs("leaf attach\n");
    } else if (!reason) {
        attached = 0;
        _cputs("leaf detach\n");
    }
#endif
    return 1;
}
