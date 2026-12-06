#define _SHELL32_
#include <stddef.h>
#include <windows.h>
#include <shellapi.h>
#include "../../process/process-services.h"

__declspec(dllimport) unsigned GuiRequest(HWND,unsigned,unsigned,unsigned *);
struct notification {
    unsigned id, flags, callback, version, iconLow, iconHigh;
    WCHAR tip[128];
};
BOOL WINAPI Shell_NotifyIconW(DWORD action, NOTIFYICONDATAW *data)
{
    if (!data || data->cbSize < offsetof(NOTIFYICONDATAW,szTip)) return FALSE;
    struct notification note;
    note.id=data->uID;
    note.flags=data->uFlags;
    note.callback=data->uCallbackMessage;
    note.iconLow=(unsigned)(UINT_PTR)data->hIcon;
    note.iconHigh=(unsigned)((UINT64)(UINT_PTR)data->hIcon>>32);
    note.version=data->cbSize >= offsetof(NOTIFYICONDATAW,uVersion)+4 ? data->uVersion : 0;
    unsigned count=(data->cbSize - offsetof(NOTIFYICONDATAW,szTip))/sizeof(WCHAR);
    unsigned i=0;
    if (note.flags & NIF_TIP)
        while (i<127 && i<count && data->szTip[i]) {note.tip[i]=data->szTip[i]; ++i;}
    note.tip[i]=0;
    return GuiRequest(data->hWnd,GUI_TRAY_NOTIFY,action,(unsigned *)&note);
}
BOOL WINAPI Shell_NotifyIconA(DWORD action, NOTIFYICONDATAA *data)
{
    if (!data || data->cbSize < offsetof(NOTIFYICONDATAA,szTip)) return FALSE;
    NOTIFYICONDATAW wide;
    wide.cbSize=sizeof(wide);
    wide.hIcon=data->hIcon;
    wide.hWnd=data->hWnd;
    wide.uID=data->uID;
    wide.uFlags=data->uFlags;
    wide.uCallbackMessage=data->uCallbackMessage;
    wide.uVersion=data->cbSize >= offsetof(NOTIFYICONDATAA,uVersion)+4 ? data->uVersion : 0;
    unsigned n=0, limit=data->cbSize - offsetof(NOTIFYICONDATAA,szTip);
    while ((wide.uFlags & NIF_TIP) && n<127 && n<limit && data->szTip[n]) ++n;
    int len=n ? MultiByteToWideChar(CP_ACP,0,data->szTip,n,wide.szTip,127) : 0;
    wide.szTip[len]=0;
    return Shell_NotifyIconW(action,&wide);
}
