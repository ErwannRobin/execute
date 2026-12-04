/* Composite the Wine desktop's X11 window surfaces into a straight-ARGB kwfb. */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xrender.h>
#include <X11/extensions/Xrandr.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shape.h>
#include <X11/extensions/XShm.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>

static Display *display;
static Atom opacity_atom;
static Picture target;
static Window root, desktop;

/* A popup can disappear between querying the stacking order and naming its pixmap. */
static int xerror(Display *d, XErrorEvent *e)
{
    static unsigned int reports;
    if (reports++ < 5)
        fprintf(stderr, "composer: X error %d, request %u/%u, resource %#lx\n",
                e->error_code, e->request_code, e->minor_code, e->resourceid);
    return 0;
}

static Picture opacity_mask(Window window)
{
    Atom type;
    int bits;
    unsigned long n, left;
    unsigned char *value = NULL;
    unsigned long opacity = 0xffffffff;
    if (XGetWindowProperty(display, window, opacity_atom, 0, 1, False, XA_CARDINAL,
                           &type, &bits, &n, &left, &value) == Success &&
        type == XA_CARDINAL && bits == 32 && n == 1)
        opacity = *(unsigned long *)value;
    if (value) XFree(value);
    if (opacity == 0xffffffff) return None;
    XRenderColor color = {0, 0, 0, opacity >> 16};
    return XRenderCreateSolidFill(display, &color);
}

static void composite_children(Window parent, int origin_x, int origin_y)
{
    Window dummy_root, dummy_parent, *children = NULL;
    unsigned int count;
    if (!XQueryTree(display, parent, &dummy_root, &dummy_parent, &children, &count)) return;
    for (unsigned int i = 0; i < count; i++) {
        Window w = children[i];
        XWindowAttributes a;
        if (!XGetWindowAttributes(display, w, &a) || a.map_state != IsViewable ||
            a.class == InputOnly) continue;
        int x = origin_x + a.x, y = origin_y + a.y;
        if (w == desktop) {
            /* Wine's virtual desktop is our scene root. Its child windows carry
             * their own visuals; the scene's background has no surface. */
            composite_children(w, x + a.border_width, y + a.border_width);
            continue;
        }
        XRenderPictFormat *format = XRenderFindVisualFormat(display, a.visual);
        if (!format) continue;
        Pixmap pixmap = XCompositeNameWindowPixmap(display, w);
        Picture src = XRenderCreatePicture(display, pixmap, format, 0, NULL);
        Picture mask = opacity_mask(w);
        XserverRegion shape = XFixesCreateRegionFromWindow(display, w, ShapeBounding);
        XFixesSetPictureClipRegion(display, target, x + a.border_width, y + a.border_width, shape);
        XRenderComposite(display, PictOpOver, src, mask, target, 0, 0, 0, 0,
                         x, y, a.width + 2*a.border_width, a.height + 2*a.border_width);
        XFixesDestroyRegion(display, shape);
        if (mask) XRenderFreePicture(display, mask);
        XRenderFreePicture(display, src);
        XFreePixmap(display, pixmap);
    }
    if (children) XFree(children);
}

/* XRender can draw straight into shared guest memory when Xorg supports
 * shared pixmaps. XSync fences its writes before the framebuffer copy. */
static Pixmap shared_scene(int width, int height, XShmSegmentInfo *shm)
{
    int major, minor;
    Bool pixmaps;
    if (!XShmQueryVersion(display, &major, &minor, &pixmaps) || !pixmaps ||
        XShmPixmapFormat(display) != ZPixmap) return None;
    shm->shmid = shmget(IPC_PRIVATE, (size_t)width * height * 4, IPC_CREAT | 0600);
    if (shm->shmid < 0) return None;
    shm->shmaddr = shmat(shm->shmid, NULL, 0);
    if (shm->shmaddr == (void *)-1) {
        shmctl(shm->shmid, IPC_RMID, NULL);
        return None;
    }
    shm->readOnly = False;
    Bool attached = XShmAttach(display, shm);
    XSync(display, False);
    shmctl(shm->shmid, IPC_RMID, NULL);
    if (!attached) {
        shmdt(shm->shmaddr);
        return None;
    }
    return XShmCreatePixmap(display, root, shm->shmaddr, shm, width, height, 32);
}

static uint32_t straight_argb(uint32_t p)
{
    unsigned int a = p >> 24;
    if (!a || a == 255) return p;
    unsigned int r = (((p >> 16) & 255) * 255 + a/2) / a;
    unsigned int g = (((p >> 8) & 255) * 255 + a/2) / a;
    unsigned int b = ((p & 255) * 255 + a/2) / a;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

/* XComposite window pixmaps omit the X server cursor. XFixes supplies
 * premultiplied ARGB pixels and the hotspot in root coordinates. */
static uint32_t cursor_over(uint32_t cursor, uint32_t background)
{
    unsigned int inverse = 255 - (cursor >> 24);
    if (!inverse) return cursor;
    if (inverse == 255) return background;
    uint32_t result = cursor;
    for (unsigned int shift = 0; shift < 32; shift += 8)
        result += ((((background >> shift) & 255u) * inverse + 127u) / 255u) << shift;
    return result;
}

/* The dummy output accepts a browser viewport as a custom RandR mode.
 * Grow the root before changing the CRTC, then shrink it to the exact mode. */
static int resize_output(int width, int height, Window wine_desktop)
{
    if (width < 64 || height < 64 || width > 4096 || height > 4096) return 2;
    XRRScreenResources *res = XRRGetScreenResourcesCurrent(display, root);
    if (!res || !res->noutput) return 1;
    RROutput output = res->outputs[0];
    XRROutputInfo *out = XRRGetOutputInfo(display, res, output);
    if (!out || !out->ncrtc) return 1;
    RRCrtc crtc = out->crtc ? out->crtc : out->crtcs[0];
    XRRCrtcInfo *current = XRRGetCrtcInfo(display, res, crtc);
    RRMode old = current->mode, mode = None;
    char name[40];
    snprintf(name, sizeof(name), "viewport-%dx%d", width, height);
    int remove_old = 0;
    for (int i = 0; i < res->nmode; ++i) {
        XRRModeInfo *m = &res->modes[i];
        if (!strcmp(m->name, name)) mode = m->id;
        if (m->id == old && !strncmp(m->name, "viewport-", 9)) remove_old = 1;
    }
    if (!mode) {
        XRRModeInfo m = {.name=name, .nameLength=strlen(name), .width=width, .height=height,
            .hSyncStart=width+8, .hSyncEnd=width+16, .hTotal=width+32,
            .vSyncStart=height+1, .vSyncEnd=height+4, .vTotal=height+8};
        m.dotClock = (unsigned long)m.hTotal * m.vTotal * 60;
        mode = XRRCreateMode(display, root, &m);
        XRRAddOutputMode(display, output, mode);
    }
    int screen = DefaultScreen(display);
    int w = DisplayWidth(display, screen), h = DisplayHeight(display, screen);
    if (width > w || height > h) {
        w = width > w ? width : w; h = height > h ? height : h;
        XRRSetScreenSize(display, root, w, h, w*254/960, h*254/960);
    }
    XRRFreeScreenResources(res);
    res = XRRGetScreenResourcesCurrent(display, root);
    if (XRRSetCrtcConfig(display, res, crtc, CurrentTime, 0, 0, mode, RR_Rotate_0,
                         &output, 1) != Success) return 1;
    XRRSetScreenSize(display, root, width, height, width*254/960, height*254/960);
    if (wine_desktop) XResizeWindow(display, wine_desktop, width, height);
    if (remove_old && old != mode) {
        XRRDeleteOutputMode(display, output, old);
        XRRDestroyMode(display, old);
    }
    XSync(display, False);
    return 0;
}

int main(int argc, char **argv)
{
    display = XOpenDisplay(NULL);
    if (!display) return 1;
    root = DefaultRootWindow(display);
    if ((argc == 4 || argc == 5) && !strcmp(argv[1], "--resize"))
        return resize_output(atoi(argv[2]), atoi(argv[3]), argc == 5 ? strtoul(argv[4], NULL, 0) : None);
    if (argc != 2 || !(desktop = strtoul(argv[1], NULL, 0))) return 2;
    int event, error, major = 0, minor = 2;
    if (!XCompositeQueryVersion(display, &major, &minor) || (!major && minor < 2) ||
        !XRenderQueryExtension(display, &event, &error) ||
        !XFixesQueryExtension(display, &event, &error)) return 1;
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &var) || ioctl(fd, FBIOGET_FSCREENINFO, &fix) ||
        var.bits_per_pixel != 32 || var.transp.offset != 24 || var.transp.length != 8) {
        fprintf(stderr, "composer: ARGB8888 framebuffer required\n");
        return 1;
    }
    XWindowAttributes bounds;
    XSelectInput(display, desktop, StructureNotifyMask);
    if (!XGetWindowAttributes(display, desktop, &bounds)) return 1;
    var.xres = bounds.width; var.yres = bounds.height;
    if (ioctl(fd, FBIOPUT_VSCREENINFO, &var) || ioctl(fd, FBIOGET_FSCREENINFO, &fix) ||
        var.xres != bounds.width || var.yres != bounds.height) {
        fprintf(stderr, "composer: cannot set framebuffer to %dx%d\n", bounds.width, bounds.height);
        return 1;
    }
    int width = var.xres, height = var.yres;
    uint8_t *fb = mmap(NULL, fix.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) return 1;
    XCompositeRedirectSubwindows(display, root, CompositeRedirectAutomatic);
    if (desktop != root) XCompositeRedirectSubwindows(display, desktop, CompositeRedirectAutomatic);
    opacity_atom = XInternAtom(display, "_NET_WM_WINDOW_OPACITY", False);
    XRenderPictFormat *argb = XRenderFindStandardFormat(display, PictStandardARGB32);
    if (!argb) return 1;
    XShmSegmentInfo shm = {0};
    Pixmap shared = shared_scene(width, height, &shm);
    Pixmap scene = shared ? shared : XCreatePixmap(display, root, width, height, 32);
    target = XRenderCreatePicture(display, scene, argb, 0, NULL);
    XSync(display, False);
    XSetErrorHandler(xerror);
    XRenderColor clear = {0};
    fprintf(stderr, "composer: %dx%d ARGB desktop=%#lx shared=%d\n", width, height, desktop, !!shared);
    struct timespec delay = {0, 16000000};
    for (;;) {
        XEvent event;
        while (XCheckTypedWindowEvent(display, desktop, ConfigureNotify, &event)) {
            bounds.width = event.xconfigure.width;
            bounds.height = event.xconfigure.height;
        }
        if (bounds.width != width || bounds.height != height) {
            munmap(fb, fix.smem_len);
            close(fd);
            XCloseDisplay(display);
            execv(argv[0], argv);
            return 1;
        }
        XFixesSetPictureClipRegion(display, target, 0, 0, None);
        XRenderFillRectangle(display, PictOpSrc, target, &clear, 0, 0, width, height);
        composite_children(root, 0, 0);
        XImage *image = NULL;
        const char *pixels;
        int stride;
        if (shared) {
            XSync(display, False);
            pixels = shm.shmaddr;
            stride = width * 4;
        } else {
            image = XGetImage(display, scene, 0, 0, width, height, AllPlanes, ZPixmap);
            if (!image || image->bits_per_pixel != 32 || image->byte_order != LSBFirst) return 1;
            pixels = image->data;
            stride = image->bytes_per_line;
        }
        XFixesCursorImage *cursor = XFixesGetCursorImage(display);
        for (int y = 0; y < height; y++) {
            const uint32_t *src = (const uint32_t *)(pixels + stride * y);
            uint32_t *dst = (uint32_t *)(fb + fix.line_length * y);
            for (int x = 0; x < width; x++) dst[x] = straight_argb(src[x]);
        }
        if (cursor) {
            int left = cursor->x - cursor->xhot, top = cursor->y - cursor->yhot;
            for (int cy = 0; cy < cursor->height; cy++) {
                int y = top + cy;
                if (y < 0 || y >= height) continue;
                const uint32_t *src = (const uint32_t *)(pixels + stride * y);
                uint32_t *dst = (uint32_t *)(fb + fix.line_length * y);
                for (int cx = 0; cx < cursor->width; cx++) {
                    int x = left + cx;
                    if (x < 0 || x >= width) continue;
                    uint32_t pixel = cursor->pixels[cy * cursor->width + cx];
                    if (pixel >> 24) dst[x] = straight_argb(cursor_over(pixel, src[x]));
                }
            }
            XFree(cursor);
        }
        if (image) XDestroyImage(image);
        nanosleep(&delay, NULL);
    }
}
