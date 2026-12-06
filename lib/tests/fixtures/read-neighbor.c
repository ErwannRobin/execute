#include <windows.h>

static BYTE contents[65540];
static BOOL read_neighbor(void)
{
    HANDLE file = CreateFileW(L".\\unused\\..\\NEIGHBOR.dat", GENERIC_READ, FILE_SHARE_READ,
                              NULL, OPEN_EXISTING, 0, NULL);
    DWORD read;
    if (file == INVALID_HANDLE_VALUE || !ReadFile(file, contents, sizeof(contents), &read, NULL)
        || read != sizeof(contents) || contents[0] != 'A' || contents[65539] != 'Z') return FALSE;
    if (!ReadFile(file, contents, 1, &read, NULL) || read || !CloseHandle(file)) return FALSE;
    file = CreateFileA("neighbor.dat", GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (file == INVALID_HANDLE_VALUE || !ReadFile(file, contents, 1, &read, NULL)
        || read != 1 || contents[0] != 'A' || !CloseHandle(file)) return FALSE;
    return CreateFileW(L"absent.dat", GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL)
           == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND;
}
static LRESULT CALLBACK procedure(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_DESTROY) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(hwnd, msg, wp, lp);
}
void start(void)
{
    BOOL ok = read_neighbor();
    WNDCLASSA cls = {.lpfnWndProc=procedure, .lpszClassName="Reader"};
    RegisterClassA(&cls);
    CreateWindowExA(0, cls.lpszClassName, ok ? "Read sibling file" : "File read failed",
                    WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 320, 180, NULL, NULL, NULL, NULL);
    MSG msg;
    while (GetMessageW(&msg,NULL,0,0)>0) DispatchMessageW(&msg);
    ExitProcess(!ok);
}
