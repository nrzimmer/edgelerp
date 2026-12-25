/* EdgeLerp: ao cruzar entre monitores lado a lado no X11, mantem a
 * altura relativa do cursor (50% de um vira 50% do outro) e atravessa trechos
 * da borda sem vizinho na mesma altura ("parede").
 * Fica inativo enquanto a janela em foco estiver em fullscreen.
 * Uso: edgelerp [-v] */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/Xrandr.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>

#define MAXMON 16
/* Travessia feita com a mao fica perto da borda; saltos maiores sao warps de
 * outros programas (ex.: i3 ao trocar o foco de monitor) e sao ignorados. */
#define PERTO 640

typedef struct { int x, y, w, h; } Mon;
static Mon mon[MAXMON];
static int nmon, verboso;
static Display *d;
static Window root;
static Atom a_ativa, a_estado, a_full;

static int ignora_erro(Display *dd, XErrorEvent *e) { (void)dd; (void)e; return 0; }

static void le_monitores(void) {
    int n = 0;
    XRRMonitorInfo *m = XRRGetMonitors(d, root, True, &n);
    nmon = 0;
    for (int i = 0; m && i < n && nmon < MAXMON; i++)
        if (m[i].width > 1 && m[i].height > 1)
            mon[nmon++] = (Mon){m[i].x, m[i].y, m[i].width, m[i].height};
    if (m) XRRFreeMonitors(m);
    if (verboso)
        for (int i = 0; i < nmon; i++)
            printf("monitor %d: %dx%d+%d+%d\n", i, mon[i].w, mon[i].h, mon[i].x, mon[i].y);
}

static int acha(int x, int y) {
    for (int i = 0; i < nmon; i++)
        if (x >= mon[i].x && x < mon[i].x + mon[i].w &&
            y >= mon[i].y && y < mon[i].y + mon[i].h) return i;
    return -1;
}

/* b encosta em a pelo lado dir (+1 direita, -1 esquerda)? */
static int vizinho(int a, int b, int dir) {
    if (dir > 0 ? mon[a].x + mon[a].w != mon[b].x : mon[b].x + mon[b].w != mon[a].x) return 0;
    return mon[a].y < mon[b].y + mon[b].h && mon[b].y < mon[a].y + mon[a].h;
}

static int fullscreen(void) {
    Atom t; int f, r = 0; unsigned long n, resto; unsigned char *p = NULL;
    Window w = None;
    if (XGetWindowProperty(d, root, a_ativa, 0, 1, False, XA_WINDOW, &t, &f, &n, &resto, &p) == Success && p) {
        if (n == 1 && f == 32) w = *(Window *)p;
        XFree(p);
    }
    if (!w) return 0;
    p = NULL;
    if (XGetWindowProperty(d, w, a_estado, 0, 64, False, XA_ATOM, &t, &f, &n, &resto, &p) == Success && p) {
        if (f == 32)
            for (unsigned long i = 0; i < n; i++) r |= ((Atom *)p)[i] == a_full;
        XFree(p);
    }
    return r;
}

static int altura(int y, int de, int para) {
    double f = (double)(y - mon[de].y) / (mon[de].h - 1);
    return mon[para].y + (int)(f * (mon[para].h - 1) + 0.5);
}

static void cursor(int *x, int *y) {
    Window a, b; int wx, wy; unsigned m;
    XQueryPointer(d, root, &a, &b, x, y, &wx, &wy, &m);
}

static void salta(int *x, int *y, int nx, int ny, const char *tipo) {
    if (fullscreen()) {
        if (verboso) { printf("%s ignorada (fullscreen)\n", tipo); fflush(stdout); }
        return;
    }
    if (verboso) { printf("%s: %d,%d -> %d,%d\n", tipo, *x, *y, nx, ny); fflush(stdout); }
    XWarpPointer(d, None, root, 0, 0, 0, 0, nx, ny);
    cursor(x, y);   /* a posicao real: um jogo pode estar prendendo o cursor */
}

int main(int argc, char **argv) {
    verboso = argc > 1 && !strcmp(argv[1], "-v");

    char trava[512];
    const char *dir = getenv("XDG_RUNTIME_DIR");
    snprintf(trava, sizeof trava, "%s/edgelerp.lock", dir ? dir : "/tmp");
    int fd = open(trava, O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    if (fd < 0 || flock(fd, LOCK_EX | LOCK_NB)) { fprintf(stderr, "ja esta rodando\n"); return 1; }

    if (!(d = XOpenDisplay(NULL))) { fprintf(stderr, "sem display\n"); return 1; }
    root = DefaultRootWindow(d);
    XSetErrorHandler(ignora_erro);

    int xi, rr, ev, er, maj = 2, min = 2;
    if (!XQueryExtension(d, "XInputExtension", &xi, &ev, &er) ||
        XIQueryVersion(d, &maj, &min) != Success || !XRRQueryExtension(d, &rr, &er)) {
        fprintf(stderr, "XInput2/RandR indisponivel\n"); return 1;
    }
    a_ativa = XInternAtom(d, "_NET_ACTIVE_WINDOW", False);
    a_estado = XInternAtom(d, "_NET_WM_STATE", False);
    a_full = XInternAtom(d, "_NET_WM_STATE_FULLSCREEN", False);

    unsigned char bits[XIMaskLen(XI_RawMotion)] = {0};
    XISetMask(bits, XI_RawMotion);
    XIEventMask em = {XIAllMasterDevices, sizeof bits, bits};
    XISelectEvents(d, root, &em, 1);
    XRRSelectInput(d, root, RRScreenChangeNotifyMask | RRCrtcChangeNotifyMask);
    le_monitores();

    int ux, uy;
    cursor(&ux, &uy);
    int ult = acha(ux, uy);

    for (;;) {
        double dx = 0; int moveu = 0, mudou = 0;
        do {   /* junta tudo o que ja chegou */
            XEvent e;
            XNextEvent(d, &e);
            if (e.type == GenericEvent && e.xcookie.extension == xi && XGetEventData(d, &e.xcookie)) {
                if (e.xcookie.evtype == XI_RawMotion) {
                    XIRawEvent *r = e.xcookie.data;
                    if (r->valuators.mask_len > 0 && XIMaskIsSet(r->valuators.mask, 0))
                        dx += r->raw_values[0];
                    moveu = 1;
                }
                XFreeEventData(d, &e.xcookie);
            } else if (e.type == rr + RRScreenChangeNotify || e.type == rr + RRNotify) {
                XRRUpdateConfiguration(&e);
                mudou = 1;
            }
        } while (XPending(d));

        int x, y;
        if (mudou) {
            le_monitores();
            cursor(&ux, &uy);
            ult = acha(ux, uy);
            continue;
        }
        if (!moveu) continue;

        cursor(&x, &y);
        int m = acha(x, y);
        int lado = dx > 0 ? 1 : dx < 0 ? -1 : 0;
        if (m >= 0 && ult >= 0 && m != ult) {
            int s = x > ux ? 1 : -1;
            int borda = s > 0 ? mon[m].x : mon[ult].x;
            if (s == lado && vizinho(ult, m, s) && abs(x - borda) < PERTO && abs(ux - borda) < PERTO)
                salta(&x, &y, x, altura(y < mon[ult].y ? mon[ult].y :
                      y >= mon[ult].y + mon[ult].h ? mon[ult].y + mon[ult].h - 1 : y, ult, m), "travessia");
        } else if (m >= 0 && lado) {
            int borda = lado > 0 ? mon[m].x + mon[m].w - 1 : mon[m].x;
            if (x == borda && acha(x + lado, y) < 0)
                for (int i = 0; i < nmon; i++)
                    if (i != m && vizinho(m, i, lado)) {
                        salta(&x, &y, x + lado, altura(y, m, i), "parede");
                        break;
                    }
        }
        ux = x; uy = y;
        ult = acha(x, y);
    }
}
