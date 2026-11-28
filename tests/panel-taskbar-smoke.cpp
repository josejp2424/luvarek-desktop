// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the real panel next to the Luvarek window manager engine and checks that the
// taskbar follows X11 property changes without polling, groups windows by
// application and merges pinned launchers with their running windows.
#include "engine.hpp"
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <map>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>
#include <xcb/xcb.h>
#define CHECK(x)                                                                                   \
    do                                                                                             \
    {                                                                                              \
        if (!(x))                                                                                  \
        {                                                                                          \
            std::cerr << "FAIL line " << __LINE__ << ": " << #x << "\nlast: " << last << '\n';     \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
using Clock = std::chrono::steady_clock;
static bool qgetenvBool(const char *name)
{
    const char *v = std::getenv(name);
    return v && *v == '1';
}
static std::string last;
static int lines = 0;

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    // LUVAREK_TEST_MERGE=1: pinned launchers absorb their windows (MergeLaunchers=true).
    // Otherwise (the default) running windows always keep their own taskbar button.
    const bool merge = qgetenvBool("LUVAREK_TEST_MERGE");
    luvarek::Engine wm;
    if (!wm.start())
        return 3;
    int pipefd[2];
    if (pipe(pipefd) != 0)
        return 4;
    const pid_t child = fork();
    if (child == 0)
    {
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[0]);
        close(pipefd[1]);
        execl(argv[1], argv[1], static_cast<char *>(nullptr));
        _exit(127);
    }
    close(pipefd[1]);
    const int panelFd = pipefd[0];
    fcntl(panelFd, F_SETFL, fcntl(panelFd, F_GETFL) | O_NONBLOCK);
    std::string buffer;
    bool ready = false;
    auto pump = [&](int ms)
    {
        const auto end = Clock::now() + std::chrono::milliseconds(ms);
        do
        {
            wm.dispatch();
            char chunk[4096];
            ssize_t n;
            while ((n = read(panelFd, chunk, sizeof chunk)) > 0)
                buffer.append(chunk, size_t(n));
            for (size_t nl; (nl = buffer.find('\n')) != std::string::npos;)
            {
                auto line = buffer.substr(0, nl);
                buffer.erase(0, nl + 1);
                if (line.find("LUVAREK_PANEL_READY") != std::string::npos)
                    ready = true;
                if (line.rfind("LUVAREK_PANEL_TASKS", 0) == 0 &&
                    line.find("primary=1") != std::string::npos)
                {
                    last = line;
                    ++lines;
                }
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(3));
        } while (Clock::now() < end);
    };
    auto field = [](const std::string &key)
    {
        auto p = last.find(" " + key + "=");
        return p == std::string::npos ? -1 : std::atoi(last.c_str() + p + key.size() + 2);
    };
    // Wait for a state; returns the time it took in milliseconds, or -1.
    auto waitFor = [&](std::map<std::string, int> want, int timeout = 3000)
    {
        const auto start = Clock::now();
        while (Clock::now() - start < std::chrono::milliseconds(timeout))
        {
            pump(5);
            bool ok = !last.empty();
            for (auto &[k, v] : want)
                ok = ok && field(k) == v;
            if (ok)
                return int(
                    std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start)
                        .count());
        }
        return -1;
    };
    for (int i = 0; i < 400 && !ready; ++i)
        pump(10);
    CHECK(ready);
    CHECK(waitFor({{"groups", 0}, {"windows", 0}}) >= 0);

    auto c = xcb_connect(nullptr, nullptr);
    auto s = xcb_setup_roots_iterator(xcb_get_setup(c)).data;
    auto atom = [&](const char *n)
    {
        auto r = xcb_intern_atom_reply(c, xcb_intern_atom(c, 0, std::strlen(n), n), nullptr);
        auto a = r ? r->atom : 0;
        std::free(r);
        return a;
    };
    auto make = [&](const char *instance, const char *cls, const char *title)
    {
        auto w = xcb_generate_id(c);
        xcb_create_window(c, XCB_COPY_FROM_PARENT, w, s->root, 60, 60, 300, 200, 0,
                          XCB_WINDOW_CLASS_INPUT_OUTPUT, s->root_visual, 0, nullptr);
        std::string wmclass = std::string(instance) + '\0' + cls + '\0';
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8,
                            wmclass.size(), wmclass.data());
        xcb_change_property(c, XCB_PROP_MODE_REPLACE, w, atom("_NET_WM_NAME"), atom("UTF8_STRING"),
                            8, std::strlen(title), title);
        xcb_map_window(c, w);
        xcb_flush(c);
        return w;
    };
    auto msg = [&](xcb_window_t w, const char *type, uint32_t a, uint32_t b = 0, uint32_t d = 0)
    {
        xcb_client_message_event_t e{};
        e.response_type = XCB_CLIENT_MESSAGE;
        e.format = 32;
        e.window = w;
        e.type = atom(type);
        e.data.data32[0] = a;
        e.data.data32[1] = b;
        e.data.data32[2] = d;
        xcb_send_event(c, 0, s->root,
                       XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY,
                       reinterpret_cast<char *>(&e));
        xcb_flush(c);
    };

    // Idle: no polling, so no refreshes at all.
    pump(300);
    const int idleBefore = lines;
    pump(1500);
    CHECK(lines == idleBefore);

    auto a1 = make("alpha", "Alpha", "Alpha one");
    const int latency = waitFor({{"groups", 1}, {"windows", 1}});
    CHECK(latency >= 0);
    std::cout << "first window shown after " << latency << " ms" << std::endl;
    auto a2 = make("alpha", "Alpha", "Alpha two");
    CHECK(waitFor({{"groups", 1}, {"windows", 2}}) >= 0); // grouped by WM_CLASS
    auto b1 = make("beta", "Beta", "Beta");
    CHECK(waitFor({{"groups", 2}, {"windows", 3}}) >= 0);
    // A pinned launcher (command lvtest-gamma) shows that its app is running; merged,
    // it also stands for the window, otherwise the window keeps its own button.
    auto g1 = make("lvtest-gamma", "Lvtest-gamma", "Gamma");
    CHECK(
        waitFor({{"groups", merge ? 2 : 3}, {"windows", merge ? 3 : 4}, {"launchersRunning", 1}}) >=
        0);
    // A title change is noticed through PropertyNotify alone.
    const int before = lines;
    const char *title = "Alpha renamed";
    xcb_change_property(c, XCB_PROP_MODE_REPLACE, a1, atom("_NET_WM_NAME"), atom("UTF8_STRING"), 8,
                        std::strlen(title), title);
    xcb_flush(c);
    pump(400);
    CHECK(lines > before);
    // Skip-taskbar windows leave the taskbar.
    msg(a2, "_NET_WM_STATE", 1, atom("_NET_WM_STATE_SKIP_TASKBAR"));
    CHECK(waitFor({{"groups", merge ? 2 : 3}, {"windows", merge ? 2 : 3}}) >= 0);
    // Moving the pinned app to another desktop: the launcher no longer covers it,
    // so it gets its own group in the other workspace region.
    msg(g1, "_NET_WM_DESKTOP", 1);
    CHECK(waitFor({{"groups", 3}, {"windows", 3}, {"launchersRunning", 0}}) >= 0);
    msg(s->root, "_NET_CURRENT_DESKTOP", 1);
    CHECK(waitFor({{"desktop", 1}, {"launchersRunning", 1}, {"groups", merge ? 2 : 3}}) >= 0);
    msg(s->root, "_NET_CURRENT_DESKTOP", 0);
    CHECK(waitFor({{"desktop", 0}}) >= 0);
    for (auto w : {a1, a2, b1, g1})
        xcb_destroy_window(c, w);
    xcb_flush(c);
    CHECK(waitFor({{"groups", 0}, {"windows", 0}, {"launchersRunning", 0}}) >= 0);
    xcb_disconnect(c);
    kill(child, SIGTERM);
    waitpid(child, nullptr, 0);
    std::cout << "PASS: event-driven taskbar (idle without refreshes), grouping by application, "
                 "pinned launchers ("
              << (merge ? "merged" : "separate, default")
              << "), title updates, skip taskbar, desktops\n";
    return 0;
}
