#include <windows.h>
#include <shellapi.h>

static LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_CREATE) {
        static NOTIFYICONDATAW icon={.cbSize=sizeof(icon),.uID=7,
            .uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP,.uCallbackMessage=WM_APP,.szTip=L"Tray fixture"};
        icon.hWnd=hwnd;
        icon.hIcon=LoadIconW((HINSTANCE)0x140000000ULL,MAKEINTRESOURCEW(101));
        if(!Shell_NotifyIconW(NIM_ADD,&icon)) return -1;
    }
    if(msg==WM_APP && lp==WM_RBUTTONUP) {
        HMENU menu=CreatePopupMenu();
        AppendMenuW(menu,MF_STRING,42,L"Exit fixture");
        POINT pt;
        if (!GetCursorPos(&pt))return 0;
        UINT command=TrackPopupMenu(menu,TPM_RETURNCMD,pt.x,pt.y,0,hwnd,NULL);
        DestroyMenu(menu);
        if(command==42) DestroyWindow(hwnd);
    }
    if(msg==WM_DESTROY) PostQuitMessage(42);
    return DefWindowProcW(hwnd,msg,wp,lp);
}
void start(void)
{
    static WNDCLASSW cls={.lpfnWndProc=procedure,.lpszClassName=L"Tray"};
    RegisterClassW(&cls);
    CreateWindowExW(0,L"Tray",L"Tray fixture",0,
        0,0,0,0,HWND_MESSAGE,NULL,NULL,NULL);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0) DispatchMessageW(&msg);
    ExitProcess((UINT)msg.wParam);
}
