/* Guest-side window and dialog adapters for the browser display driver. */
#define TRACE_ON(channel) 0
#define dump_winpos_flags(flags) ((void)0)
#define GET_LONG(p) (*(const LONG *)(p))
HWND WINAPI CreateDialogIndirectParamAorW(HINSTANCE,LPCVOID,HWND,DLGPROC,LPARAM,DWORD);
#include "wine-dialog.inc"

struct dialog_control { RECT rect; UINT id; BOOL button; HWND hwnd; DWORD style; };
typedef struct dialog_info {
    struct dialog_info *next;
    HWND hwnd;
    DLGPROC proc;
    INT_PTR idResult;
    unsigned flags,count,pressed,default_id,buttons;
    int xBaseUnit,yBaseUnit; HFONT hUserFont;
    struct dialog_control controls[];
} DIALOGINFO;
static DIALOGINFO *dialogs;
static DIALOGINFO *DIALOG_get_info(HWND hwnd,BOOL create)
{
    for(DIALOGINFO *d=dialogs;d;d=d->next) if(d->hwnd==hwnd)return d;
    return NULL;
}
__declspec(dllimport) BOOL DisplayResizeDC(HDC,int,int);
static BOOL set_window_pos(WINDOWPOS *pos,int parent_x,int parent_y)
{
    HWND hwnd=pos->hwnd;
    if(pos->flags&SWP_HIDEWINDOW) return GuiRequest(hwnd,GUI_HIDE,0,NULL);
    if(pos->flags&SWP_NOSIZE) return TRUE;
    WNDPROC proc=window_procedure(hwnd);
    if(!proc)return FALSE;
    if(!(pos->flags&SWP_NOSENDCHANGING))proc(hwnd,WM_WINDOWPOSCHANGING,0,(LPARAM)pos);
    int w=pos->cx,h=pos->cy;
    int dx,dy;frame_size(hwnd,&dx,&dy);w-=dx;h-=dy;
    if(w<1||h<1||w>4096||h>4096)return FALSE;
    if(!DisplayResizeDC(DisplayWindowDC(hwnd),w,h))return FALSE;
    if(!GuiRequest(hwnd,GUI_RESIZE,MAKELONG(w,h),NULL))return FALSE;
    if(pos->flags&SWP_NOMOVE)pos->flags|=0x1000; /* SWP_NOCLIENTMOVE */
    proc(hwnd,WM_WINDOWPOSCHANGED,0,(LPARAM)pos);
    if(!(pos->flags&SWP_NOREDRAW))InvalidateRect(hwnd,NULL,TRUE);
    return TRUE;
}
#define is_broadcast(h) ((h)==HWND_BROADCAST)
#define RtlSetLastWin32Error(e) __asm__ volatile("movl %0,%%fs:0x34" :: "r" ((DWORD)(e)))
#define get_full_window_handle(h) (h)
#define map_dpi_winpos(pos) ((void)0) /* single 96 DPI display */
#define is_current_thread_window(h) (window_procedure(h)!=NULL)
#define NtUserMessageCall(...) FALSE
#define send_message(...) FALSE
#define NtUserSetWindowPos SetWindowPos
#define NtUserMoveWindow MoveWindow
#include "wine-window-pos.inc"

#define GetWindowLongW(hwnd,index) window_style(hwnd)
#include "wine-is-zoomed.inc"
#undef send_message
#define send_message SendMessageA
#define is_iconic(h) (window_style(h)&WS_MINIMIZE)
#define is_zoomed IsZoomed
#define SWP_NOCLIENTMOVE 0x1000
#define SWP_NOCLIENTSIZE 0x0800
#define SWP_STATECHANGED 0x8000
#define get_client_rect_rel(h,coords,r,dpi) GetClientRect(h,r)
#include "wine-pos-changed.inc"
HCURSOR WINAPI SetCursor(HCURSOR value){HCURSOR old=cursor;cursor=value;return old;}

#define DF_END 1
#undef GetWindowLongPtrA
static HWND window_owner(HWND hwnd) {
    unsigned reply[4];return GuiRequest(hwnd,GUI_GET_OWNER,0,reply)?(HWND)reply[0]:NULL;
}
#define GetWindowLongPtrA(h,i) ((LONG_PTR)window_owner(h))
#define NtUserEnableWindow(h,on) ((void)0) /* modeless owner remains enabled */
#define IsChild(parent,h) FALSE /* controls share their dialog's surface */
static void activate(HWND h){WNDPROC p=window_procedure(h);if(p)focus_window(h,p);}
#define NtUserSetFocus activate
#define GetActiveWindow GetFocus
#define NtUserSetForegroundWindow activate
#define NtUserActivateOtherWindow(h) ((void)0)
#define PostMessageA(h,m,w,l) GuiRequest(h,GUI_POST_NULL,0,NULL)
#include "wine-end-dialog.inc"

static LRESULT CALLBACK dialog_proc(HWND h,UINT msg,WPARAM w,LPARAM l)
{
    DIALOGINFO *d=DIALOG_get_info(h,FALSE);
    if(!d)return DefWindowProcW(h,msg,w,l);
    if(msg==WM_PAINT){unsigned reply[4];GuiRequest(h,GUI_BEGIN_PAINT,0,reply);return 0;}
    if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONUP){
        UINT hit=0;
        for(UINT i=0;i<d->count;i++){
            RECT r=d->controls[i].rect;
            int x=(short)LOWORD(l),y=(short)HIWORD(l);
            if(d->controls[i].button && x>=r.left && x<r.right && y>=r.top && y<r.bottom) hit=i+1;
        }
        if(msg==WM_LBUTTONDOWN)d->pressed=hit;
        else if(hit && hit==d->pressed){d->pressed=0;return dialog_proc(h,WM_COMMAND,d->controls[hit-1].id,(LPARAM)d->controls[hit-1].hwnd);}
        return 0;
    }
    if(msg==WM_KEYDOWN && (w==VK_ESCAPE || w==VK_RETURN))
        return dialog_proc(h,WM_COMMAND,w==VK_ESCAPE?IDCANCEL:(d->default_id?d->default_id:IDOK),0);
    if(msg==WM_CLOSE)return dialog_proc(h,WM_COMMAND,IDCANCEL,0);
    if(msg==WM_COMMAND && w==IDCANCEL && d->default_id && d->default_id!=IDCANCEL) {
        BOOL has_cancel=FALSE;
        for(UINT i=0;i<d->count;i++)if(d->controls[i].id==IDCANCEL)has_cancel=TRUE;
        /* A single dismiss button may use an application-defined command ID. */
        if(!has_cancel && d->buttons==1 && d->default_id!=IDOK) w=d->default_id;
    }
    if(msg==WM_NCDESTROY) {
        DIALOGINFO **link=&dialogs;
        while(*link && *link!=d)link=&(*link)->next;
        if(*link)*link=d->next;
        INT_PTR result=d->proc?d->proc(h,msg,w,l):0;
        HeapFree(GetProcessHeap(),0,d);
        return result;
    }
    INT_PTR result=d->proc?d->proc(h,msg,w,l):0;
    if(!result && msg==WM_COMMAND && (w==IDCANCEL || w==IDOK) && !(d->flags&DF_END))
        return EndDialog(h,w);
    return result;
}

static struct dialog_control *lookup_control(HWND hwnd)
{
    for(DIALOGINFO *d=dialogs;d;d=d->next)
        for(UINT i=0;i<d->count;i++)if(d->controls[i].hwnd==hwnd)return d->controls+i;
    return NULL;
}
static LRESULT CALLBACK control_proc(HWND hwnd,UINT msg,WPARAM w,LPARAM l)
{
    struct dialog_control *c=lookup_control(hwnd);
    if(!c)return 0;
    if(msg==WM_GETDLGCODE && c->button)
        return DLGC_BUTTON|((c->style&BS_TYPEMASK)==BS_DEFPUSHBUTTON?DLGC_DEFPUSHBUTTON:DLGC_UNDEFPUSHBUTTON);
    if(msg==BM_SETSTYLE)c->style=(c->style&~BS_TYPEMASK)|(w&BS_TYPEMASK);
    return 0;
}
static HWND create_control_w(DWORD ex,LPCWSTR cls,LPCWSTR label,DWORD style,int x,int y,int w,int height,
                             HWND parent,HMENU id,HINSTANCE inst,void *data)
{
    DIALOGINFO *d=DIALOG_get_info(parent,FALSE);
    if(!d || IS_INTRESOURCE(cls))return NULL;
    static ATOM button_atom,static_atom;
    BOOL button=cls[0]=='B' && lstrlenW(cls)==6;
    if(!button && !(cls[0]=='S' && lstrlenW(cls)==6))return NULL;
    ATOM *atom=button?&button_atom:&static_atom;
    if(!*atom)*atom=RegisterDisplayClass(cls,control_proc);
    unsigned reply[4];
    if(!*atom || !GuiRequest(parent,GUI_CREATE_CHILD,MAKELONG(*atom,(UINT_PTR)id),reply))return NULL;
    HWND child=(HWND)reply[0];
    d->controls[d->count++]=(struct dialog_control){{x,y,x+w,y+height},(UINT)id,button,child,style};
    if(button){
        d->buttons++;
        if(!d->default_id || (style&BS_TYPEMASK)==BS_DEFPUSHBUTTON)d->default_id=(UINT)id;
    }
    int fields[]={x,y,w,height,button,(int)id,IS_INTRESOURCE(label)?0:(int)label};
    GuiRequest(parent,GUI_DIALOG_CONTROL,(UINT)fields,NULL);
    return child;
}
static HWND create_control_a(DWORD ex,LPCSTR cls,LPCSTR label,DWORD style,int x,int y,int w,int height,
                             HWND parent,HMENU id,HINSTANCE inst,void *data)
{
    WCHAR name[32];WCHAR *text=NULL;
    if(IS_INTRESOURCE(cls) || !MultiByteToWideChar(CP_ACP,0,cls,-1,name,32))return NULL;
    if(!IS_INTRESOURCE(label) && (BYTE)label[0]!=0xff){
        int n=MultiByteToWideChar(CP_ACP,0,label,-1,NULL,0);
        if(!n || !(text=HeapAlloc(GetProcessHeap(),0,n*sizeof(*text))))return NULL;
        MultiByteToWideChar(CP_ACP,0,label,-1,text,n);
    }
    HWND child=create_control_w(ex,name,text,style,x,y,w,height,parent,id,inst,data);
    if(text)HeapFree(GetProcessHeap(),0,text);
    return child;
}
#define CreateWindowExW create_control_w
#define CreateWindowExA create_control_a
#define SendMessageW control_proc
#define MulDiv(a,b,c) (((a)*(b))/(c))
#define SetLastError RtlSetLastWin32Error
#undef GetWindowLongPtrA
#define GetWindowLongPtrA(h,index) (lookup_control(h)->id)
#include "wine-dialog-controls.inc"
#undef CreateWindowExW
#undef CreateWindowExA
#undef SendMessageW
HWND WINAPI CreateDialogIndirectParamAorW(HINSTANCE inst,LPCVOID resource,HWND owner,DLGPROC proc,LPARAM param,DWORD flags)
{
    DLG_TEMPLATE tpl;
    const WORD *p=(const WORD *)DIALOG_ParseTemplate32(resource,&tpl);
    static const WCHAR cls[]=L"#32770";
    static ATOM atom;
    if(!atom)atom=RegisterDisplayClass(cls,dialog_proc);
    DIALOGINFO *d=HeapAlloc(GetProcessHeap(),HEAP_ZERO_MEMORY,sizeof(*d)+tpl.nbItems*sizeof(*d->controls));
    if(!d)return NULL;
    if(!atom){HeapFree(GetProcessHeap(),0,d);return NULL;}
    BOOL center=(tpl.style&DS_CENTER) || tpl.x==(SHORT)0x8000;
    HWND h=(HWND)SurfaceOpen(tpl.caption,2*tpl.cx,2*tpl.cy,cls,NULL,tpl.style,tpl.exStyle,owner,
                             center ? CW_USEDEFAULT : 2*tpl.x,center ? CW_USEDEFAULT : 2*tpl.y);
    if(!h || !DisplayDC(h,2*tpl.cx,2*tpl.cy,NULL)){
        if(h)GuiRequest(h,GUI_RELEASE_WINDOW,0,NULL);
        HeapFree(GetProcessHeap(),0,d);return NULL;
    }
    GuiRequest(h,GUI_WINDOW_STYLE,tpl.style,NULL);
    d->hwnd=h;d->proc=proc;d->next=dialogs;dialogs=d;
    d->xBaseUnit=8;d->yBaseUnit=16;
    if(!DIALOG_CreateControls32(h,(LPCSTR)p,&tpl,inst,!flags)){
        dialogs=d->next;DestroyWindow(h);HeapFree(GetProcessHeap(),0,d);return NULL;
    }
    if(proc)proc(h,WM_INITDIALOG,0,param);
    GuiRequest(h,GUI_SHOW,0,NULL);
    focus_window(h,dialog_proc);
    return h;
}
