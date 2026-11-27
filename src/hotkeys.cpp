#include "common.hpp"
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/XKBlib.h>
#include <linux/input.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/ioctl.h>
#include <cstring>
#include <cstdio>
#include <vector>
#include <thread>
#include <chrono>
#include <atomic>

static std::atomic<int64_t> g_last_hotkey_ms{0};

static int64_t now_ms() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

static bool pass_hotkey_debounce() {
    int64_t cur = now_ms();
    int64_t prev = g_last_hotkey_ms.load();
    if (cur - prev < 220) return false;
    return g_last_hotkey_ms.compare_exchange_strong(prev, cur);
}

std::string key_name(int code) {
    if (code <= 0) return "";
    switch (code) {
        case KEY_F1: return "F1"; case KEY_F2: return "F2"; case KEY_F3: return "F3"; case KEY_F4: return "F4";
        case KEY_F5: return "F5"; case KEY_F6: return "F6"; case KEY_F7: return "F7"; case KEY_F8: return "F8";
        case KEY_F9: return "F9"; case KEY_F10: return "F10"; case KEY_F11: return "F11"; case KEY_F12: return "F12";
        case KEY_KP0: return "Num 0"; case KEY_KP1: return "Num 1"; case KEY_KP2: return "Num 2";
        case KEY_KP3: return "Num 3"; case KEY_KP4: return "Num 4"; case KEY_KP5: return "Num 5";
        case KEY_KP6: return "Num 6"; case KEY_KP7: return "Num 7"; case KEY_KP8: return "Num 8";
        case KEY_KP9: return "Num 9"; case KEY_KPASTERISK: return "Num *"; case KEY_KPPLUS: return "Num +";
        case KEY_KPMINUS: return "Num -"; case KEY_KPDOT: return "Num ."; case KEY_KPSLASH: return "Num /";
        case KEY_SPACE: return "Space"; case KEY_TAB: return "Tab"; case KEY_CAPSLOCK: return "CapsLock";
        case KEY_GRAVE: return "~"; case KEY_MINUS: return "-"; case KEY_EQUAL: return "=";
        case KEY_LEFTBRACE: return "["; case KEY_RIGHTBRACE: return "]"; case KEY_BACKSLASH: return "\\";
        case KEY_SEMICOLON: return ";"; case KEY_APOSTROPHE: return "'"; case KEY_COMMA: return ",";
        case KEY_DOT: return "."; case KEY_SLASH: return "/";
        case KEY_INSERT: return "Insert"; case KEY_DELETE: return "Delete"; case KEY_HOME: return "Home";
        case KEY_END: return "End"; case KEY_PAGEUP: return "PageUp"; case KEY_PAGEDOWN: return "PageDown";
        case KEY_UP: return "Up"; case KEY_DOWN: return "Down"; case KEY_LEFT: return "Left"; case KEY_RIGHT: return "Right";
        case KEY_1: return "1"; case KEY_2: return "2"; case KEY_3: return "3"; case KEY_4: return "4"; case KEY_5: return "5";
        case KEY_6: return "6"; case KEY_7: return "7"; case KEY_8: return "8"; case KEY_9: return "9"; case KEY_0: return "0";
        case KEY_Q: return "Q"; case KEY_W: return "W"; case KEY_E: return "E"; case KEY_R: return "R"; case KEY_T: return "T";
        case KEY_Y: return "Y"; case KEY_U: return "U"; case KEY_I: return "I"; case KEY_O: return "O"; case KEY_P: return "P";
        case KEY_A: return "A"; case KEY_S: return "S"; case KEY_D: return "D"; case KEY_F: return "F"; case KEY_G: return "G";
        case KEY_H: return "H"; case KEY_J: return "J"; case KEY_K: return "K"; case KEY_L: return "L";
        case KEY_Z: return "Z"; case KEY_X: return "X"; case KEY_C: return "C"; case KEY_V: return "V"; case KEY_B: return "B";
        case KEY_N: return "N"; case KEY_M: return "M";
        default: {
            char buf[32];
            std::snprintf(buf, sizeof(buf), "Key %d", code);
            return std::string(buf);
        }
    }
}

void hotkey_listener_evdev() {
    std::vector<int> fds;
    DIR* dir = opendir("/dev/input");
    if (dir) {
        struct dirent* ent;
        while ((ent = readdir(dir)) != nullptr) {
            if (std::strncmp(ent->d_name, "event", 5) == 0) {
                std::string path = std::string("/dev/input/") + ent->d_name;
                int fd = open(path.c_str(), O_RDONLY | O_NONBLOCK);
                if (fd >= 0) {
                    unsigned long evbit = 0;
                    if (ioctl(fd, EVIOCGBIT(0, sizeof(evbit)), &evbit) >= 0 && (evbit & (1 << EV_KEY))) {
                        fds.push_back(fd);
                    } else {
                        close(fd);
                    }
                }
            }
        }
        closedir(dir);
    }

    if (fds.empty()) return;

    struct input_event ev{};
    while (g_running.load()) {
        bool any_event = false;
        for (int fd : fds) {
            while (read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
                any_event = true;
                if (ev.type != EV_KEY || ev.value != 1) continue; // Только нажатие (1), игнорируем удержание (2) и отпускание (0)

                int code = (int)ev.code;
                if (code == KEY_LEFTSHIFT || code == KEY_RIGHTSHIFT ||
                    code == KEY_LEFTCTRL || code == KEY_RIGHTCTRL ||
                    code == KEY_LEFTALT || code == KEY_RIGHTALT ||
                    code == KEY_LEFTMETA || code == KEY_RIGHTMETA) {
                    continue;
                }

                int bind_idx = g_binding_index.load();
                if (bind_idx >= 0) {
                    if (!pass_hotkey_debounce()) continue;
                    g_binding_index.store(-1);
                    std::string sname;
                    {
                        MutexLock lk(g_sounds_mtx);
                        if (bind_idx < (int)g_sounds.size()) {
                            if (code == KEY_ESC) {
                                g_sounds.at(bind_idx).key_code = 0;
                                g_sounds.at(bind_idx).x11_keysym = 0;
                            } else {
                                // Снимаем дублирующий бинд с других треков
                                for (auto& s : g_sounds) {
                                    if (s.key_code == code) { s.key_code = 0; s.x11_keysym = 0; }
                                }
                                g_sounds.at(bind_idx).key_code = code;
                            }
                            sname = g_sounds.at(bind_idx).name;
                        }
                    }
                    save_config();
                    trigger_ui_refresh();
                    if (code == KEY_ESC) set_status_async("Бинд очищен: " + sname);
                    else set_status_async("Назначена клавиша [" + key_name(code) + "] -> " + sname);
                    continue;
                }

                int matched_idx = -1;
                {
                    MutexLock lk(g_sounds_mtx);
                    for (size_t i = 0; i < g_sounds.size(); ++i) {
                        if (g_sounds.at(i).key_code == code) {
                            matched_idx = (int)i;
                            break;
                        }
                    }
                }
                if (matched_idx >= 0 && pass_hotkey_debounce()) {
                    trigger_play(matched_idx);
                }
            }
        }
        if (!any_event) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    for (int fd : fds) close(fd);
}

void hotkey_listener_x11() {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        while (g_running) std::this_thread::sleep_for(std::chrono::milliseconds(500));
        return;
    }
    if (!dpy) return;

    std::vector<char> keys(32, 0);
    std::vector<char> prev_keys(32, 0);
    XQueryKeymap(dpy, prev_keys.data());

    while (g_running.load()) {
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
        XQueryKeymap(dpy, keys.data());

        for (int kc = 8; kc < 256; ++kc) {
            bool is_down = (keys.at(kc / 8) & (1 << (kc % 8))) != 0;
            bool was_down = (prev_keys.at(kc / 8) & (1 << (kc % 8))) != 0;
            if (!is_down || was_down) continue;

            KeySym ksym = XkbKeycodeToKeysym(dpy, (KeyCode)kc, 0, 0);
            if (ksym == NoSymbol) continue;
            if (ksym == XK_Shift_L || ksym == XK_Shift_R ||
                ksym == XK_Control_L || ksym == XK_Control_R ||
                ksym == XK_Alt_L || ksym == XK_Alt_R ||
                ksym == XK_Super_L || ksym == XK_Super_R) {
                continue;
            }

            int ev_equiv = kc - 8; // Стандартное смещение X11 keycode -> Linux input keycode

            int bind_idx = g_binding_index.load();
            if (bind_idx >= 0) {
                if (!pass_hotkey_debounce()) continue;
                g_binding_index.store(-1);
                std::string sname;
                {
                    MutexLock lk(g_sounds_mtx);
                    if (bind_idx < (int)g_sounds.size()) {
                        if (ksym == XK_Escape) {
                            g_sounds.at(bind_idx).key_code = 0;
                            g_sounds.at(bind_idx).x11_keysym = 0;
                        } else {
                            for (auto& s : g_sounds) {
                                if (s.x11_keysym == (int)ksym || s.key_code == ev_equiv) {
                                    s.key_code = 0;
                                    s.x11_keysym = 0;
                                }
                            }
                            g_sounds.at(bind_idx).key_code = ev_equiv;
                            g_sounds.at(bind_idx).x11_keysym = (int)ksym;
                        }
                        sname = g_sounds.at(bind_idx).name;
                    }
                }
                save_config();
                trigger_ui_refresh();
                if (ksym == XK_Escape) set_status_async("Бинд очищен: " + sname);
                else set_status_async("Назначена клавиша [" + key_name(ev_equiv) + "] -> " + sname);
                continue;
            }

            int matched_idx = -1;
            {
MutexLock lk(g_sounds_mtx);
for (size_t i = 0; i < g_sounds.size(); ++i) {
if ((g_sounds.at(i).x11_keysym != 0 && g_sounds.at(i).x11_keysym == (int)ksym) ||
(g_sounds.at(i).key_code > 0 && g_sounds.at(i).key_code == ev_equiv)) {
matched_idx = (int)i;
break;
}
}
}
if (matched_idx >= 0 && pass_hotkey_debounce()) {
trigger_play(matched_idx);
}
}
prev_keys = keys;
}
XCloseDisplay(dpy);
}
