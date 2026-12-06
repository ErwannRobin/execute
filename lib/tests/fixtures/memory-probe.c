// AMD64 guest regression checks. A nonzero result identifies the failed operation.
typedef unsigned long long Size;
typedef unsigned Status;
#define IMPORT __declspec(dllimport)
#define SELF ((void *)-1)
IMPORT Status NtAllocateVirtualMemory(void *, void **, Size, Size *, unsigned, unsigned);
IMPORT Status NtFreeVirtualMemory(void *, void **, Size *, unsigned);
IMPORT Status NtProtectVirtualMemory(void *, void **, Size *, unsigned, unsigned *);
IMPORT unsigned RtlNtStatusToDosErrorNoTeb(unsigned);
IMPORT void *GetProcessHeap(void);
IMPORT void *RtlAllocateHeap(void *, unsigned, Size);
IMPORT unsigned char RtlFreeHeap(void *, unsigned, void *);
IMPORT void *HeapAlloc(void *, unsigned, Size);
IMPORT int HeapFree(void *, unsigned, void *);

IMPORT Size HeapSize(void *, unsigned, void *);
IMPORT Size RtlSizeHeap(void *, unsigned, void *);

static unsigned check_wine_heap(void *heap, unsigned short mode) {
    unsigned char *blocks[80];
    for (unsigned i = 0; i < 80; ++i) {
        blocks[i] = HeapAlloc(heap, 8, 48);
        if (!blocks[i] || blocks[i][47] || HeapSize(heap, 0, blocks[i]) != 48) return 30;
        blocks[i][47] = (unsigned char)i;
    }
    for (unsigned i = 80; i-- > 0;) {
        if (blocks[i][47] != i || !RtlFreeHeap(heap, 0, blocks[i])) return 31;
    }
    // Grow within the initial reservation beyond its 64 KiB commit.
    const Size medium_size = 120 * 1024;
    unsigned char *medium = HeapAlloc(heap, 8, medium_size);
    if (!medium || HeapSize(heap, 0, medium) != medium_size) return 37;
    for (Size offset = 0; offset < medium_size; offset += 4096) {
        if (medium[offset]) return 38;
        medium[offset] = 1;
    }
    if (!HeapFree(heap, 0, medium)) return 39;
    // Exceeds Wine's AMD64 large-block threshold. A second allocation needs the released region.
    const Size large_size = 8 * 1024 * 1024;
    for (unsigned i = 0; i < 2; ++i) {
        unsigned char *large = RtlAllocateHeap(heap, 8, large_size);
        if (!large || RtlSizeHeap(heap, 0, large) != large_size || large[large_size-1]) return 32;
        large[large_size-1] = 99;
        if (!HeapFree(heap, 0, large)) return 33;
    }

    if (mode == '#') {
        void *page = heap;
        Size size = 4096;
        unsigned old;
        if (NtProtectVirtualMemory(SELF, &page, &size, 1, &old)) return 35;
        HeapAlloc(heap, 0, 32); // Wine itself must fault while reading heap metadata.
        return 36;
    }
    return 0;
}

static unsigned check_wine_vm(unsigned short mode) {
    void *low = 0, *high = 0, *page;
    Size size = 3*4096;
    unsigned old = 0;
    void *sparse = (void *)0x24000000000ull;
    Size sparse_size = 8ull << 30;
    if (NtAllocateVirtualMemory(SELF,&sparse,0,&sparse_size,0x2000,4)) return 54;
    void *far = (char *)sparse+sparse_size-4096;
    Size single = 4096;
    if (NtAllocateVirtualMemory(SELF,&far,0,&single,0x1000,4)) return 55;
    *(volatile unsigned *)far = 0x12345678;
    if (*(volatile unsigned *)far != 0x12345678) return 56;
    // Commit adjacent virtual pages separately, with an intervening frame.
    void *left = sparse, *other = (char *)sparse+0x200000, *right = (char *)sparse+4096;
    if (NtAllocateVirtualMemory(SELF,&left,0,&single,0x1000,4) ||
        NtAllocateVirtualMemory(SELF,&other,0,&single,0x1000,4) ||
        NtAllocateVirtualMemory(SELF,&right,0,&single,0x1000,4)) return 59;
    // The syscall reads and writes this SIZE_T across the two pages.
    Size *split = (Size *)((char *)right-4);
    *split = 1;
    unsigned old_prot;
    if (NtProtectVirtualMemory(SELF,&far,split,2,&old_prot) ||
        old_prot != 4 || *split != 4096) return 60;
    if (mode == '+' || mode == '-') {
        void *large = (char *)sparse + (1ull << 30);
        Size bytes = 384ull << 20;
        Status status = NtAllocateVirtualMemory(SELF,&large,0,&bytes,0x1000,4);
        if (mode == '-') {
            if (status != 0xc0000017 || *(volatile unsigned *)far != 0x12345678) return 58;
        } else {
            if (status) return 61;
            volatile unsigned char *data = large;
            for (Size offset=0; offset<bytes; offset+=4096) data[offset]=42;
            if (data[bytes-4096] != 42) return 62;
        }
    }
    single=0;
    if (NtFreeVirtualMemory(SELF,&sparse,&single,0x8000)) return 57;
    if (NtAllocateVirtualMemory(SELF,&low,22,&size,0x3000,4) != 0xc00000f1) return 41;
    if (NtAllocateVirtualMemory(SELF,&low,0,&size,0x3000,8) != 0xc0000045) return 52;
    if (NtAllocateVirtualMemory(SELF,&low,0,&size,0x3000,4)) return 43;
    if (NtAllocateVirtualMemory(SELF,&high,0,&size,0x103000,4) || (Size)high <= (Size)low) return 44;
    size = 0;
    if (NtFreeVirtualMemory(SELF,&high,&size,0x8000)) return 45;
    page = (char *)low+4096;
    size = 0;
    if (NtFreeVirtualMemory(SELF,&page,&size,0x8000) != 0xc000009f) return 46;
    size = 1;
    if (NtFreeVirtualMemory(SELF,&page,&size,0x4000) || size != 4096) return 47;
    size = 8192;
    if (NtProtectVirtualMemory(SELF,&low,&size,2,&old) != 0xc000002d || old != 1) return 48;
    *(volatile unsigned char *)low = 99;
    size = 1;
    if (NtFreeVirtualMemory(SELF,&page,&size,0x8000) || size != 4096) return 49;
    if (NtAllocateVirtualMemory(SELF,&page,0,&size,0x1000,4) != 0xc0000019) return 50;
    page = (char *)low+8192;
    size = 0;
    if (NtFreeVirtualMemory(SELF,&page,&size,0x8000) || size != 4096) return 51;
    size = 0;
    if (NtFreeVirtualMemory(SELF,&low,&size,0x8000) || size != 4096) return 53;
    return 0;
}

unsigned check_memory(void **peb, unsigned short mode) {
    if (RtlNtStatusToDosErrorNoTeb(0xc0000034) != 2 ||
        RtlNtStatusToDosErrorNoTeb(0xc0000022) != 5) return 40;
    unsigned vm_error=check_wine_vm(mode);
    if (vm_error) return vm_error;
    void *heap=GetProcessHeap();
    if (!heap || heap!=peb[6]) return 10;
    unsigned error = check_wine_heap(heap, mode);
    if (error) return error;
    void *a=RtlAllocateHeap(heap,0,33);
    unsigned char *b=HeapAlloc(heap,8,8500);
    if (!a || !b || ((Size)b&15) || b[8499]) return 11;
    b[8499]=42;
    if (!HeapFree(heap,0,a) || !RtlFreeHeap(heap,0,b)) return 12;
    b=RtlAllocateHeap(heap,8,8500);
    if (!b || b[8499] || !HeapFree(heap,0,b)) return 13;
    void *region=0;
    Size size=12288;
    if (NtAllocateVirtualMemory(SELF,&region,0,&size,0x2000,4) || ((Size)region&65535)) return 14;
    void *page=(char *)region+4099;
    size=1;
    if (NtAllocateVirtualMemory(SELF,&page,0,&size,0x1000,4) || page!=(char *)region+4096 || size!=4096) return 15;
    volatile unsigned char *bytes=page;
    bytes[0]=99;
    unsigned old=0;
    size=8192;
    if (NtProtectVirtualMemory(SELF,&page,&size,2,&old)!=0xc000002d) return 16;
    bytes[0]=63;
    size=1;
    if (NtProtectVirtualMemory(SELF,&page,&size,2,&old) || old!=4 || bytes[0]!=63) return 17;
    if (mode=='!') bytes[0]=77;
    if (mode=='?') {
        extern int __cdecl _cputs(const char *);
        if (NtProtectVirtualMemory(SELF,&page,&size,1,&old)) return 23;
        _cputs((const char *)page);
    }
    if (NtProtectVirtualMemory(SELF,&page,&size,4,&old) || old!=2) return 18;
    bytes[0]=54;
    if (NtFreeVirtualMemory(SELF,&page,&size,0x4000)) return 19;
    if (NtAllocateVirtualMemory(SELF,&page,0,&size,0x1000,4) || bytes[0]) return 20;
    size=0;
    if (NtFreeVirtualMemory(SELF,&region,&size,0x8000)) return 21;
    if (NtAllocateVirtualMemory(SELF,&region,0,&size,0x3000,4)) return 22;
    size=0;
    if (NtFreeVirtualMemory(SELF,&region,&size,0x8000)) return 24;
    return 0;
}
