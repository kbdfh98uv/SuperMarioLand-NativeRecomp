/* The menu exits after a successful launch, so only the game remains resident. */
#include "windows.h"
#include "api.h"
#include "ediciones.h"

enum { FIRST_GAME = 100, MAX_PATH_CHARS = 260 };
static const U count = sizeof editions / sizeof editions[0];
static const char title[] = "Super Mario Land Native Collection";
static char folder[MAX_PATH_CHARS], path[MAX_PATH_CHARS];
static unsigned folder_length;
static H buttons[sizeof editions / sizeof editions[0]], label;
static const char ready_text[] = "Elegi una edicion para jugar.";
static const char empty_text[] = "Compila un juego y coloca su EXE junto al selector.";

typedef struct {
    D size; char *reserved, *desktop, *title;
    D x, y, width, height, chars_x, chars_y, fill, flags;
    uint16_t show, reserved_size; void *reserved_data;
    H input, output, error;
} StartupInfo;
typedef struct { H process, thread; D process_id, thread_id; } ProcessInfo;

static int locate_folder(void) {
    unsigned n = GetModuleFileNameA(0, folder, sizeof folder);
    if (!n || n >= sizeof folder) return 0;
    while (n && folder[n-1] != '\\') --n;
    if (!n) return 0;
    folder[n] = 0;
    for (unsigned i = 0; i < n; ++i) path[i] = folder[i];
    folder_length = n;
    return 1;
}

static int available(unsigned index) {
    const char *name = editions[index].exe;
    unsigned p = folder_length;
    while (*name && p < sizeof path-1) path[p++] = *name++;
    if (*name) return 0;
    path[p] = 0;
    D attributes = GetFileAttributesA(path);
    return attributes != 0xffffffffu && !(attributes & 0x10);
}

static void play(H window, unsigned index) {
    StartupInfo startup = {0};
    ProcessInfo child;
    startup.size = sizeof startup;
    if (available(index) && CreateProcessA(path, 0, 0, 0, 0, 0, 0, folder, &startup, &child)) {
        CloseHandle(child.thread);
        CloseHandle(child.process);
        DestroyWindow(window);
        return;
    }
    MessageBoxA(window, "No se pudo abrir el juego. Revisa el ejecutable en esta carpeta.", title, 0x10);
}

static H refresh(void) {
    H first = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (!buttons[i]) continue;
        int ready = available(i);
        EnableWindow(buttons[i], ready);
        if (ready && !first) first = buttons[i];
    }
    if (label) SetWindowTextA(label, first ? ready_text : empty_text);
    return first;
}

static L WINAPI menu_proc(H window, U msg, U wp, L lp) {
    if (msg == 0x0111) { /* WM_COMMAND */
        unsigned id = wp & 0xffff;
        if (id >= FIRST_GAME && id < FIRST_GAME+count && (wp >> 16) == 0)
            play(window, id-FIRST_GAME);
        return 0;
    }
    if (msg == 0x0006 && (wp & 0xffff)) { /* WM_ACTIVATE */
        refresh();
    }
    if (msg == 0x0002) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(window, msg, wp, lp);
}

static int run(void) {
    if (!locate_folder()) return 1;
    H instance = GetModuleHandleA(0);
    WC wc = {0};
    wc.proc = menu_proc;
    wc.instance = instance;
    wc.cursor = LoadCursorA(0, (const char*)32512);
    wc.brush = (H)16; /* COLOR_BTNFACE + 1 */
    wc.name = "SMLNativeCollection";
    if (!RegisterClassA(&wc)) return 1;
    const D style = 0x00ca0000; /* caption, system menu, minimize */
    RECT bounds = {0, 0, 460, 218};
    if (!AdjustWindowRect(&bounds, style, 0)) return 1;
    int width = bounds.right-bounds.left, height = bounds.bottom-bounds.top;
    H window = CreateWindowExA(0, wc.name, title, style, (GetSystemMetrics(0)-width)/2,
        (GetSystemMetrics(1)-height)/2, width, height, 0, 0, instance, 0);
    if (!window) return 1;
    H font = GetStockObject(17); /* DEFAULT_GUI_FONT */
    H first = 0;
    for (unsigned i = 0; i < count; ++i) {
        buttons[i] = CreateWindowExA(0, "BUTTON", editions[i].label, 0x50010000,
            16+(int)(i%2)*218, 62+(int)(i/2)*60, 210, 50, window, (H)(uintptr_t)(FIRST_GAME+i), instance, 0);
        if (!buttons[i]) return 1;
        SendMessageA(buttons[i], 0x0030, (U)font, 1);
        int ready = available(i);
        EnableWindow(buttons[i], ready);
        if (ready && !first) first = buttons[i];
    }
    H heading = CreateWindowExA(0, "STATIC", "NATIVE COLLECTION  /  0.2.0", 0x50000000,
        16, 12, 428, 20, window, 0, instance, 0);
    if (!heading) return 1;
    SendMessageA(heading, 0x0030, (U)font, 1);
    label = CreateWindowExA(0, "STATIC", first ? ready_text : empty_text, 0x50000000,
        16, 34, 428, 20, window, 0, instance, 0);
    if (!label) return 1;
    SendMessageA(label, 0x0030, (U)font, 1);
    H footer = CreateWindowExA(0, "STATIC", "Win32 x86  |  160 x 144  |  AOT hibrida", 0x50000000,
        16, 188, 428, 20, window, 0, instance, 0);
    if (footer) SendMessageA(footer, 0x0030, (U)font, 1);
    ShowWindow(window, 1);
    if (first) SetFocus(first);
    MSG msg;
    int status;
    while ((status = GetMessageA(&msg, 0, 0, 0)) > 0) {
        if (msg.message == 0x0100 && msg.wp == 13) {
            for (unsigned i = 0; i < count; ++i)
                if (msg.hwnd == buttons[i]) { play(window, i); break; }
        } else if (!IsDialogMessageA(window, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
    }
    return status < 0;
}

void entry(void) { ExitProcess(run()); }
