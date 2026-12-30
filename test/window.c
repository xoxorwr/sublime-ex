// Host window for Xephyr: opens on workspace 2 and never takes focus.
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdio.h>
#include <unistd.h>
int main(void) {
    Display *d = XOpenDisplay(NULL);
    if (!d) return 1;
    Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, 1000, 700, 0, 0, 0);
    long desktop = 1, user_time = 0; // desktops count from 0
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_DESKTOP", 0), XA_CARDINAL, 32, 0, (void *)&desktop, 1);
    XChangeProperty(d, w, XInternAtom(d, "_NET_WM_USER_TIME", 0), XA_CARDINAL, 32, 0, (void *)&user_time, 1);
    XWMHints h = { .flags = InputHint, .input = False };
    XSetWMHints(d, w, &h);
    XStoreName(d, w, "stmod test");
    XMapWindow(d, w);
    XSync(d, 0);
    printf("%lu\n", w);
    fflush(stdout);
    for (;;) pause(); // the caller kills us
}
