#include <windows.h>

static HBRUSH colors[2][2];
static LRESULT CALLBACK window_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    if (msg==WM_COMMAND && LOWORD(w)==1001) { DestroyWindow(hwnd); return 0; }
    if (msg==WM_DESTROY) { PostQuitMessage(0); return 0; }
    if (msg==WM_PAINT) {
        PAINTSTRUCT paint;
        HDC dc=BeginPaint(hwnd,&paint);
        for (int y=0;y<2;++y) for (int x=0;x<2;++x) {
            RECT rect={x*96,y*64,(x+1)*96,(y+1)*64};
            FillRect(dc,&rect,colors[y][x]);
        }
        EndPaint(hwnd,&paint);
        return 0;
    }
    return DefWindowProcA(hwnd,msg,w,l);
}
void start(void)
{
    HRSRC res=FindResourceA(NULL,MAKEINTRESOURCEA(101),MAKEINTRESOURCEA(2));
    if (!res || SizeofResource(NULL,res)!=56) ExitProcess(1);
    BITMAPINFOHEADER *header=LockResource(LoadResource(NULL,res));
    if (!header || header->biSize!=40 || header->biWidth!=2 ||
        header->biHeight!=2 || header->biBitCount!=24) ExitProcess(2);
    if (FindResourceA(NULL,MAKEINTRESOURCEA(999),MAKEINTRESOURCEA(2)) ||
        GetLastError()!=ERROR_RESOURCE_NAME_NOT_FOUND || GetACP()!=932) ExitProcess(6);
    const BYTE *bits=(const BYTE *)(header+1);
    for (int y=0;y<2;++y) for (int x=0;x<2;++x) {
        RGBTRIPLE c=((const RGBTRIPLE *)(bits+(1-y)*8))[x];
        colors[y][x]=CreateSolidBrush(RGB(c.rgbtRed,c.rgbtGreen,c.rgbtBlue));
    }
    HMENU menu=LoadMenuA(NULL,"mainmenu");
    if (!menu) ExitProcess(3);
    WNDCLASSA cls={.lpfnWndProc=window_proc,.lpszClassName="ResourceView"};
    if (!RegisterClassA(&cls)) ExitProcess(4);
    /* CP932 bytes for the Japanese window title. */
    if (!CreateWindowExA(0,cls.lpszClassName,"\x89\xe6\x91\x9c\x83\x72\x83\x85\x81\x5b\x83\x41",WS_VISIBLE|WS_POPUP,0,0,192,128,
                         NULL,menu,NULL,NULL)) ExitProcess(5);
    MSG msg;
    while (GetMessageW(&msg,NULL,0,0)>0) DispatchMessageW(&msg);
    ExitProcess(0);
}
