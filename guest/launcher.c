/* A transparent Wine desktop surface. Explorer owns the desktop and focus;
 * this bottom window presents the imported executables and starts them. */
#ifndef UNICODE
#define UNICODE
#endif
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

enum { CELL_W = 120, CELL_H = 80 };
static SIZE surface;
static int columns, rows, capacity;
static void set_layout(int width, int height)
{
    surface.cx = width;
    surface.cy = height;
    columns = max(1, (width-8)/CELL_W);
    rows = max(1, (height-48)/CELL_H);
    capacity = columns*rows;
}
static const WCHAR index_path[] = L"C:\\preview-index.txt";
static WCHAR desktop[MAX_PATH];
struct app { WCHAR path[MAX_PATH]; HICON icon; };
static struct app *apps;
static int count, page, selected = -1;
static HWND icon_window;
static HHOOK mouse_hook;
static FILETIME clear_time;
static FILETIME last_write;
static HFONT font;
static const WCHAR ui_face[] = L"Noto Sans CJK KR";

static void label(HDC dc, const WCHAR *text, RECT box)
{
    SetTextColor(dc, RGB(0,0,0));
    OffsetRect(&box, 1, 1);
    DrawTextW(dc, text, -1, &box, DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
    OffsetRect(&box, -1, -1);
    SetTextColor(dc, RGB(255,255,255));
    DrawTextW(dc, text, -1, &box, DT_CENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
}

static void paint_items(HDC dc)
{
    SelectObject(dc, font);
    SetBkMode(dc, TRANSPARENT);
    for (int slot = 0; slot < capacity && page * capacity + slot < count; slot++) {
        struct app *a = apps + page * capacity + slot;
        int x = 8 + (slot % columns) * CELL_W, y = 8 + (slot / columns) * CELL_H;
        RECT r = {x, y+40, x+CELL_W, y+67};
        DrawIconEx(dc, x+(CELL_W-32)/2, y+4, a->icon, 32, 32, 0, NULL, DI_NORMAL);
        label(dc, wcsrchr(a->path, L'\\') + 1, r);
    }
    if (count > capacity) {
        RECT r = {8,surface.cy-42,128,surface.cy-11};
        if (page) label(dc,L"< Previous",r);
        OffsetRect(&r,128,0);
        if ((page+1)*capacity<count) label(dc,L"Next >",r);
    }
}

static int slot_at(int x, int y)
{
    x -= 8; y -= 8;
    if (x < 0 || y < 0 || x >= columns*CELL_W || y >= rows*CELL_H ||
        x % CELL_W < 3 || x % CELL_W >= CELL_W-3 || y % CELL_H >= 68) return -1;
    int slot = page*capacity + (y/CELL_H)*columns + x/CELL_W;
    return slot < count ? slot : -1;
}

static void render(HWND hwnd)
{
    /* Render against black and white to recover coverage from GDI text and
     * both alpha and masked HICONs. UpdateLayeredWindow takes premultiplied BGRA. */
    SIZE size = surface;
    POINT at = {0,0};
    BITMAPINFO bi = {0};
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = size.cx; bi.bmiHeader.biHeight = -size.cy;
    bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    HDC dc[2]; HBITMAP bmp[2], old[2]; DWORD *px[2];
    for (int i=0; i<2; i++) {
        dc[i]=CreateCompatibleDC(NULL);
        bmp[i]=CreateDIBSection(dc[i],&bi,DIB_RGB_COLORS,(void **)&px[i],NULL,0);
        old[i]=SelectObject(dc[i],bmp[i]);
        PatBlt(dc[i],0,0,size.cx,size.cy,i ? WHITENESS : BLACKNESS);
        paint_items(dc[i]);
    }
    GdiFlush();
    for (int i=0;i<size.cx*size.cy;i++) {
        DWORD rgb=px[0][i]&0xffffff;
        int coverage=255-(int)(px[1][i]&255)+(int)(rgb&255);
        unsigned alpha = max(0,min(255,coverage));
        int x=i%size.cx, y=i/size.cx;
        int slot=slot_at(x,y);
        if (slot>=0 && slot==selected) {
            /* Composite the icon and label over a translucent selection. */
            int dx=(x-8)%CELL_W, dy=(y-8)%CELL_H;
            int edge=dx==3 || dx==CELL_W-4 || dy==0 || dy==67;
            unsigned behind=((255-alpha)*(edge ? 220 : 118)+127)/255;
            rgb += (((edge ? 155 : 54)*behind/255)<<16) |
                   (((edge ? 201 : 129)*behind/255)<<8) | (245*behind/255);
            alpha+=behind;
        } else if (slot>=0 && !alpha) {
            /* Layered windows pass zero-alpha pixels through during hit testing.
             * Keep padding inside an icon's tile clickable. */
            alpha=1;
        }
        px[0][i]=rgb|((DWORD)alpha<<24);
    }
    BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd,NULL,&at,&size,dc[0],&at,0,&blend,ULW_ALPHA);
    for(int i=0;i<2;i++){ SelectObject(dc[i],old[i]);DeleteObject(bmp[i]);DeleteDC(dc[i]); }
}

static void publish_selection(void)
{
    const WCHAR *path=L"C:\\preview-selected";
    if(selected<0){ DeleteFileW(path); return; }
    const WCHAR *relative=apps[selected].path+wcslen(desktop)+1;
    char text[MAX_PATH*4];
    int length=WideCharToMultiByte(CP_UTF8,0,relative,-1,text,sizeof(text),NULL,NULL);
    if(!length)return;
    FILE *out=_wfopen(L"C:\\preview-selected.tmp",L"wb");
    if(!out)return;
    size_t written=fwrite(text,1,length-1,out);
    if(fclose(out)==0 && written==(size_t)(length-1))
        MoveFileExW(L"C:\\preview-selected.tmp",path,MOVEFILE_REPLACE_EXISTING);
}

static void refresh(HWND hwnd)
{
    WIN32_FILE_ATTRIBUTE_DATA attr;
    if (!GetFileAttributesExW(index_path,GetFileExInfoStandard,&attr) ||
        !CompareFileTime(&last_write,&attr.ftLastWriteTime)) return;
    FILE *f=_wfopen(index_path,L"rb");
    if(!f) return;
    char line[2048];
    WCHAR old_selection[MAX_PATH]=L"";
    if(selected>=0) wcscpy(old_selection,apps[selected].path);
    for(int i=0;i<count;i++) DestroyIcon(apps[i].icon);
    free(apps); apps=NULL; count=0; selected=-1;
    while(fgets(line,sizeof(line),f)){
        line[strcspn(line,"\r\n")]=0;
        if(!line[0]) continue;
        WCHAR rel[MAX_PATH];
        if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,line,-1,rel,MAX_PATH) ||
           wcslen(desktop)+wcslen(rel)+2>MAX_PATH) continue;
        struct app *next=realloc(apps,(count+1)*sizeof(*apps));
        if(!next) break;
        apps=next;
        struct app *a=apps+count++;
        swprintf(a->path,MAX_PATH,L"%ls\\%ls",desktop,rel);
        if(!wcscmp(old_selection,a->path)) selected=count-1;
        a->icon=NULL;
        if (ExtractIconExW(a->path,0,&a->icon,NULL,1)==1 && a->icon) continue;
        SHFILEINFOW info={0};
        SHGetFileInfoW(a->path,0,&info,sizeof(info),SHGFI_ICON|SHGFI_LARGEICON);
        a->icon=info.hIcon ? info.hIcon : CopyIcon(LoadIconW(NULL,IDI_APPLICATION));
    }
    fclose(f);
    page=min(page,(count?count-1:0)/capacity);
    publish_selection();
    last_write=attr.ftLastWriteTime;
    render(hwnd);
}

static void select_slot(HWND hwnd, int slot)
{
    if (selected == slot) return;
    selected = slot;
    publish_selection();
    render(hwnd);
}

/* Background pixels pass through to Wine Explorer. Observe button presses
 * there and in other windows without taking focus or consuming their input. */
static LRESULT CALLBACK mouse_event_hook(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION && selected >= 0 &&
        (message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN)) {
        const MSLLHOOKSTRUCT *ev = (const MSLLHOOKSTRUCT *)data;
        if (WindowFromPoint(ev->pt) != icon_window) PostMessageW(icon_window,WM_APP,0,0);
    }
    return CallNextHookEx(mouse_hook,code,message,data);
}

static void show_icon_menu(HWND hwnd, int slot, POINT pt)
{
    WCHAR relative[MAX_PATH];
    wcscpy(relative, apps[slot].path + wcslen(desktop) + 1);
    select_slot(hwnd, slot);
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, L"&Delete");
    ClientToScreen(hwnd, &pt);
    UINT command = TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    pt.x, pt.y, hwnd, NULL);
    DestroyMenu(menu);
    if (command != 1) return;

    char bytes[MAX_PATH * 4];
    int n = WideCharToMultiByte(CP_UTF8, 0, relative, -1, bytes, sizeof(bytes), NULL, NULL);
    if (!n) return;
    bytes[n-1] = '\n';
    FILE *out = _wfopen(L"Z:\\tmp\\preview-deletions", L"ab");
    if (out) {
        BOOL ok = fwrite(bytes, 1, n, out) == (size_t)n;
        if (fclose(out) == 0 && ok) return;
    }
    MessageBoxW(hwnd, L"Could not send the delete request.", L"Delete", MB_ICONERROR);
}

/* Wine bases its virtual mode list's orientation on this fallback.
 * A landscape reference lets RandR advertise portrait sizes verbatim.
 * The /desktop argument supplies the actual startup resolution. */
static void configure_virtual_modes(void)
{
    const WCHAR landscape[]=L"640x480";
    RegSetKeyValueW(HKEY_CURRENT_USER,L"Software\\Wine\\Explorer\\Desktops",L"Default",
                    REG_SZ,landscape,sizeof(landscape));
}

static void update_viewport(HWND hwnd)
{
    FILE *request=_wfopen(L"Z:\\tmp\\preview-size",L"rb");
    if(request){
        int w,h;
        int valid=fscanf(request,"%d %d",&w,&h)==2;
        fclose(request);
        if(valid && w>=64 && h>=64 && w<=4096 && h<=4096 &&
           (GetSystemMetrics(SM_CXSCREEN)!=w || GetSystemMetrics(SM_CYSCREEN)!=h)){
            DEVMODEW mode={0};
            mode.dmSize=sizeof(mode);
            mode.dmFields=DM_PELSWIDTH|DM_PELSHEIGHT;
            mode.dmPelsWidth=w; mode.dmPelsHeight=h;
            ChangeDisplaySettingsW(&mode,CDS_FULLSCREEN);
        }
    }
    int w=GetSystemMetrics(SM_CXSCREEN), h=GetSystemMetrics(SM_CYSCREEN);
    if(w!=surface.cx || h!=surface.cy){
        set_layout(w,h);
        page=min(page,(count?count-1:0)/capacity);
        render(hwnd);
    }
}

static LRESULT CALLBACK proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    if(msg==WM_RBUTTONUP){
        POINT pt={(short)LOWORD(l),(short)HIWORD(l)};
        int slot=slot_at(pt.x,pt.y);
        if(slot>=0) show_icon_menu(hwnd,slot,pt);
        return 0;
    }
    if(msg==WM_APP){select_slot(hwnd,-1);return 0;}
    if(msg==WM_TIMER){
        update_viewport(hwnd);
        refresh(hwnd);
        WIN32_FILE_ATTRIBUTE_DATA attr;
        if(GetFileAttributesExW(L"C:\\preview-clear",GetFileExInfoStandard,&attr) &&
           CompareFileTime(&clear_time,&attr.ftLastWriteTime)){
            clear_time=attr.ftLastWriteTime; select_slot(hwnd,-1);
        }
        return 0;
    }
    if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK){
        int x=LOWORD(l)-8,y=HIWORD(l)-8;
        int choice=slot_at(LOWORD(l),HIWORD(l));
        select_slot(hwnd,choice);
        if(x<0 || y<0) return 0;
        if(y>=surface.cy-50 && msg==WM_LBUTTONDOWN && count>capacity){
            if(x<CELL_W && page) page--;
            else if(x>=128 && x<248 && (page+1)*capacity<count) page++;
            render(hwnd);return 0;
        }
        int slot=choice;
        if(msg==WM_LBUTTONDBLCLK && y<rows*CELL_H && x<columns*CELL_W && slot>=0 && slot<count){
            WCHAR dir[MAX_PATH];
            wcscpy(dir,apps[slot].path); *wcsrchr(dir,L'\\')=0;
            STARTUPINFOW si={sizeof(si)}; PROCESS_INFORMATION pi;
            if(CreateProcessW(apps[slot].path,NULL,NULL,NULL,FALSE,0,NULL,dir,&si,&pi)){
                CloseHandle(pi.hThread);CloseHandle(pi.hProcess);
            } else {
                WCHAR error[140]; swprintf(error,140,L"The application could not start (Windows error %lu).",GetLastError());
                MessageBoxW(hwnd,error,apps[slot].path,MB_ICONERROR);
            }
        }
        return 0;
    }
    if(msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
    return DefWindowProcW(hwnd,msg,w,l);
}

/* Configure the stock Wine window decorations through Win32. Install this
 * default once so later user changes survive a restart. */
static void configure_ui_font(void)
{
    HKEY key;
    const DWORD current_version=2;
    DWORD version=0, size=sizeof(version);
    if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Execute",0,NULL,0,
                       KEY_QUERY_VALUE|KEY_SET_VALUE,NULL,&key,NULL)!=ERROR_SUCCESS) return;
    if(RegQueryValueExW(key,L"CJKUIFont",NULL,NULL,(BYTE*)&version,&size)!=ERROR_SUCCESS || version<current_version){
        NONCLIENTMETRICSW metrics={.cbSize=sizeof(metrics)};
        if(SystemParametersInfoW(SPI_GETNONCLIENTMETRICS,sizeof(metrics),&metrics,0)){
            LOGFONTW *fonts[]={&metrics.lfCaptionFont,&metrics.lfSmCaptionFont,
                              &metrics.lfMenuFont,&metrics.lfStatusFont,&metrics.lfMessageFont};
            for(size_t i=0;i<sizeof(fonts)/sizeof(fonts[0]);i++){
                wcscpy(fonts[i]->lfFaceName,ui_face);
                fonts[i]->lfCharSet=DEFAULT_CHARSET;
            }
            if(SystemParametersInfoW(SPI_SETNONCLIENTMETRICS,sizeof(metrics),&metrics,SPIF_UPDATEINIFILE|SPIF_SENDCHANGE)){
                RegSetValueExW(key,L"CJKUIFont",0,REG_DWORD,(const BYTE*)&current_version,sizeof(current_version));
            }
        }
    }
    RegCloseKey(key);
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,WCHAR *args,int show)
{
    if(FAILED(SHGetFolderPathW(NULL,CSIDL_DESKTOPDIRECTORY,NULL,0,desktop))) return 1;
    WNDCLASSW wc={0};wc.style=CS_DBLCLKS;wc.lpfnWndProc=proc;wc.hInstance=instance;
    wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.lpszClassName=L"PreviewDesktopIcons";
    RegisterClassW(&wc);
    configure_virtual_modes();
    configure_ui_font();
    set_layout(GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN));
    HWND hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE,wc.lpszClassName,
        L"Preview Desktop Icons",WS_POPUP,0,0,surface.cx,surface.cy,NULL,NULL,instance,NULL);
    if(!hwnd) return 2;
    font=CreateFontW(-14,0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,ui_face);
    render(hwnd);
    SetWindowPos(hwnd,HWND_BOTTOM,0,0,surface.cx,surface.cy,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    icon_window=hwnd;
    mouse_hook=SetWindowsHookExW(WH_MOUSE_LL,mouse_event_hook,instance,0);
    SetTimer(hwnd,1,700,NULL);
    MSG msg;
    while(GetMessageW(&msg,NULL,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
    if(mouse_hook) UnhookWindowsHookEx(mouse_hook);
    return 0;
}
