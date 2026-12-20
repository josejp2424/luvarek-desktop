// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include <xcb/xcb.h>

struct xcb_cursor_context_t;

namespace luvarek
{
class Engine
{
  public:
    enum class Bind
    {
        Menu,
        Run,
        Close,
        WindowMenu,
        PrevDesktop,
        NextDesktop,
        Logout,
        Switch,
        SwitchBack,
        TileLeft,
        TileRight,
        Maximize,
        RestoreOrMinimize,
        ShowDesktop,
        MonitorLeft,
        MonitorRight,
        Lock,
        ScreenshotFull,
                ScreenshotWindow,
        ScreenshotArea,
                        Clipboard, // dev29: clipboard history of the panel
        Overview,  // dev30: overview of windows and desktops (the panel draws it)
        Custom     // dev29: a command of the user's (Binding::custom says which)
    };
    struct Binding
    {
        uint32_t sym;
        uint16_t mods;
        Bind action;
        int custom = -1;
    };
    // dev29: shortcuts can be changed while running (Config → Shortcuts); keys are re-grabbed.
    void setBindings(std::vector<Binding>);
    const std::vector<Binding> &currentBindings() const
    {
        return bindings;
    }
    static const std::vector<Binding> defaultBindings;
        std::function<void(int)> launchCustom;
        std::function<void()> launchClipboard, launchOverview;
    // dev30: a binding whose key is Super_L with no modifiers is a tap: Super pressed and
    // released with nothing else in between. Seen through XInput 2 raw events, so the key is
    // never grabbed and Super+anything keeps working everywhere.
    bool tapsAvailable() const
    {
        return xiOpcode >= 0;
    }
    explicit Engine(int desktops = 2, int frameBorder = 2, int titleHeight = 36);
    ~Engine();
    Engine(const Engine &) = delete;
    Engine &operator=(const Engine &) = delete;
    bool start();
    int fd() const;
    bool dispatch();
    void shutdown();

    // Session hooks. They must not block; the Qt side schedules any UI work.
    std::function<void()> launchRun, launchMenu, launchLogout, launchLock;
    std::function<void(const char *)> launchScreenshot;
    std::string error;

    // Shared geometry for painting and hit testing. Button order: close, maximize, minimize.
    static constexpr int title = 36, border = 2;
    struct Decoration
    {
        int width;
        bool active, maximized;
        int hover, pressed;
        std::string caption;
        uint32_t background, foreground, outline;
        int height = 36;
        int radius = 0;
        int borderWidth = 2;
        // dev27: buttons on the left (close outermost), from a global theme or Config.
        bool buttonsLeft = false;
        // 0.1.4-44: the decoration's button slot width, the gap between the frame edge and
        // the outermost button, the slot of each button (rank[i], 0 = outermost) and the
        // accent colour for decorations that use it. Defaults are the built-in look.
        int slot = 32, margin = 0;
        std::array<uint8_t, 3> rank{0, 1, 2};
        uint32_t accent = 0x1e9ab0;
        int buttonWidth() const
        {
            return std::max(0, std::min(slot, (width - 2 * margin) / 3));
        }
        int buttonCenter(int i) const
        {
            const int bw = buttonWidth(), k = rank[size_t(i)];
            return buttonsLeft ? margin + k * bw + bw / 2 : width - margin - (k + 1) * bw + bw / 2;
        }
        // The button under x (title bar coordinates), or -1. Painting and clicking share it.
        int buttonAt(int x) const
        {
            const int bw = buttonWidth();
            if (bw <= 0)
                return -1;
            const int from = buttonsLeft ? x - margin : width - 1 - margin - x;
            if (from < 0 || from >= 3 * bw)
                return -1;
            const int k = from / bw;
            for (int i = 0; i < 3; ++i)
                if (rank[size_t(i)] == k)
                    return i;
            return -1;
        }
        // Space the buttons take on their side, margin included.
        int buttonArea() const
        {
            return margin + 3 * buttonWidth();
        }
    };
    // RGB888 packed in uint32_t, row-major; Qt supplies an antialiased title image.
    std::function<std::vector<uint32_t>(const Decoration &)> paintTitle;
    void repaint();
    void publishAuraColor(uint32_t rgb);
    // dev28: title height and frame border change live; every frame is rebuilt.
    void setFrameMetrics(int frameBorder, int titleHeight);
    // Grow the workspace set without hiding or moving existing clients.
    void ensureDesktopCount(int minimum);
    int currentTitleHeight() const
    {
        return titleHeight;
    }
    int currentFrameBorder() const
    {
        return frameBorder;
    }
    bool compositorActive();
    int cornerRadius = 0;
    bool buttonsLeft = false; // Windows/ButtonsLeft
    // 0.1.4-44: geometry of the selected decoration (Windows/Decoration), see Decoration.
    int buttonSlot = 32, buttonMargin = 0;
    std::array<uint8_t, 3> buttonRank{0, 1, 2};
    uint32_t accentColor = 0x1e9ab0;
    uint32_t activeColor = 0x30363d, inactiveColor = 0x30363d, activeText = 0xffffff,
             inactiveText = 0xc0c5cc, outlineColor = 0x4b5159, activeOutline = 0x789b77;
    // Modifier for move (button 1) and resize (button 3) anywhere inside a window.
    uint16_t dragModifier = XCB_MOD_MASK_4;

    // Alt+Tab switcher. The engine owns the keyboard grab and the MRU order; the Qt
    // side only draws. Indexes refer to the list passed to switcherShow.
    struct WindowInfo
    {
        xcb_window_t win = 0;
        std::string title, wmClass;
        bool minimized = false;
        xcb_window_t frame = 0; // composited surface, including decorations
    };
    std::function<void(const std::vector<WindowInfo> &, int)> switcherShow;
    std::function<void(int)> switcherSelect;
    std::function<void()> switcherHide;

    // Window operations menu (right click on the title bar, Alt+F3).
    struct MenuState
    {
        bool maximized = false, above = false, sticky = false, resizable = true;
        int desktop = 0, desktops = 1;
    };
    std::function<void(xcb_window_t, int, int, const MenuState &)> windowMenu;
    enum class Action
    {
        Minimize,
        ToggleMaximize,
        ToggleAbove,
        ToggleSticky,
        Close,
        Move,
        Resize,
        ToDesktop
    };
    void perform(xcb_window_t, Action, int argument = 0);

    struct Icon
    {
        int width = 0, height = 0;
        std::vector<uint32_t> argb; // _NET_WM_ICON order, non-premultiplied 0xAARRGGBB
    };
    Icon icon(xcb_window_t, int preferred);

  private:
    struct Rect
    {
        int x = 0, y = 0, w = 0, h = 0;
        bool contains(int px, int py) const
        {
            return px >= x && py >= y && px < x + w && py < y + h;
        }
        bool operator==(const Rect &) const = default;
    };
    enum class Kind
    {
        Normal,
        Dialog,
        Utility,
        Splash,
        Notification
    };
    enum Edge
    {
        EdgeLeft = 1,
        EdgeRight = 2,
        EdgeTop = 4,
        EdgeBottom = 8
    };
    struct Client
    {
        xcb_window_t win = 0, frame = 0, transientFor = 0;
        int x = 0, y = 0, w = 1, h = 1, desktop = 0;
        bool hidden = false, full = false, max = false, bare = false;
        bool sticky = false, above = false, below = false, clientSkipTaskbar = false,
             skipPager = false, attention = false, modal = false;
        Kind kind = Kind::Normal;
        // 0 none; halves 1 left, 2 right; dev28 quarters 3 top-left, 4 top-right,
        // 5 bottom-left, 6 bottom-right.
        int tile = 0;
        unsigned ignoredUnmaps = 0;
        int oldx = 0, oldy = 0, oldw = 0, oldh = 0, hover = -1, pressed = -1;
        // WM_NORMAL_HINTS
        int minW = 0, minH = 0, maxW = 0, maxH = 0, incW = 1, incH = 1, baseW = 0, baseH = 0;
        bool userPos = false, programPos = false;
        // _GTK_FRAME_EXTENTS: invisible client-side shadow around CSD windows.
        int gtkL = 0, gtkR = 0, gtkT = 0, gtkB = 0;
        int cursorEdges = -1;
        bool fixed() const
        {
            return maxW > 0 && maxH > 0 && minW == maxW && minH == maxH;
        }
        bool skipTaskbar() const
        {
            return clientSkipTaskbar || transientFor || kind == Kind::Utility ||
                   kind == Kind::Splash || kind == Kind::Notification;
        }
    };
    struct Drag
    {
        xcb_window_t win = 0;
        int mode = 0; // 1 move, 2 resize
        int edges = 0;
        int rx = 0, ry = 0, x = 0, y = 0, w = 0, h = 0;
        bool started = false, restoreOnMove = false, clickToEnd = false, grabbed = false;
        int grabTries = 0, snap = 0, snapMonitor = 0;
        // dev28: tiled windows that share the edge being resized follow it.
        struct Neighbour
        {
            xcb_window_t win = 0;
            int edge = 0;                   // its edge that touches ours
            int x = 0, y = 0, w = 0, h = 0; // visible rect at the start
        };
        std::vector<Neighbour> neighbours;
        int vx = 0, vy = 0, vw = 0, vh = 0; // our visible rect at the start
    };

    int frameBorder, titleHeight;
    xcb_connection_t *c = nullptr;
    xcb_screen_t *s = nullptr;
    xcb_window_t root = 0, check = 0, active = 0;
    xcb_gcontext_t gc = 0;
    xcb_font_t font = 0;
    std::map<xcb_window_t, Client> clients;
    std::map<std::string, xcb_atom_t> atoms;
    std::vector<xcb_window_t> layers, stack, managedOrder, lastStacking;
    std::map<xcb_window_t, int> layerKind; // 0 widget, 1 desktop, 2 dock
    std::deque<xcb_window_t> mru;
    int desktops = 2, current = 0;
    bool owns = false;
    int areaX = 0, areaY = 0, areaW = 0, areaH = 0;
    int screenW = 0, screenH = 0;
    int screenIndex = 0;
    std::vector<Rect> mons, works;
        int randrBase = -1;
    int xiOpcode = -1;          // dev30: XInput 2, for Super taps
    uint32_t tapSym = 0;        // Super_L/Super_R held, maybe a tap
    uint32_t tapTime = 0;
    bool tapClean = false;      // nothing else pressed since
    uint8_t overviewKeyPending = 0; // launch only after the passive grab has ended
    bool detectableRepeat = false; // per-client XKB flag
    void finishOverviewKey();
    void raw(xcb_generic_event_t *);
    Drag drag;
    // Title bar clicks: double click, deferred window menu.
    xcb_window_t lastClickWin = 0, menuPending = 0, menuKeyPending = 0;
    xcb_timestamp_t lastClickTime = 0;
    int lastClickX = 0, lastClickY = 0;
    // Alt+Tab
    bool switching = false;
    std::vector<xcb_window_t> switchList;
    int switchIndex = 0;
    // Show desktop
    bool showingDesktop = false;
    std::vector<xcb_window_t> shownBefore;
    // Snap preview outline
    std::array<xcb_window_t, 4> outlineWins{};
    // Cursors
    xcb_cursor_context_t *cursorContext = nullptr;
    std::map<int, xcb_cursor_t> cursors; // key: edges, 16 = move, 0 = normal
    // Keyboard
    std::vector<uint32_t> keysyms;
    int keysymsPerCode = 0;
    uint8_t minKeycode = 0;
        std::vector<Binding> bindings = defaultBindings;

    uint32_t redMask = 0, greenMask = 0, blueMask = 0;
    int bitsPerPixel = 0, scanPad = 0;
    bool lsb = true;

    // Low level helpers
    xcb_atom_t atom(const char *);
    std::vector<uint32_t> prop(xcb_window_t, xcb_atom_t, xcb_atom_t = XCB_GET_PROPERTY_TYPE_ANY);
    std::string text(xcb_window_t, xcb_atom_t);
    std::string windowTitle(xcb_window_t);
    std::string windowClass(xcb_window_t);
    void set(xcb_window_t, const char *, xcb_atom_t, const std::vector<uint32_t> &);
    void name(xcb_window_t, const char *, const std::string &);
    uint32_t pixel(uint32_t) const;
    bool uploadTitle(xcb_window_t, int, const std::vector<uint32_t> &);
    xcb_cursor_t cursor(int key);
    uint32_t keysym(uint8_t code, int column) const;

    // Geometry helpers
    int left(const Client &b) const
    {
        return b.full || b.bare ? 0 : frameBorder;
    }
    int top(const Client &b) const
    {
        return b.full || b.bare ? 0 : titleHeight;
    }
    int frameW(const Client &b) const
    {
        return b.w + 2 * left(b);
    }
    int frameH(const Client &b) const
    {
        return b.h + top(b) + left(b);
    }
    void monitors();
    int monitorAt(int x, int y) const;
    int monitorFor(const Client &) const;
    int monitorAtPointer();
    void place(Client &, int clientX, int clientY);
    void constrain(const Client &, int &w, int &h, bool increments) const;
    void readHints(Client &);
    void readGtkExtents(Client &);
    void readTransient(Client &);
    Kind readKind(xcb_window_t);
    int computeLayerKind(xcb_window_t);

    // Window management
    bool undecorated(xcb_window_t);
    void extents(Client &);
    void unmap(Client &);
    void manage(xcb_window_t, bool);
    void release(xcb_window_t, bool, bool);
    void update();
    void workarea();
    void state(Client &);
    void draw(Client &);
    void geometry(Client &, int, int, int, int);
    void configure(Client &);
    void focus(xcb_window_t);
    void focusFallback();
    void grabButtons(Client &, bool focused);
    void close(Client &);
    void hide(Client &);
    void show(Client &);
    void hideOne(Client &);
    void showOne(Client &);
    xcb_window_t groupRoot(xcb_window_t) const;
    std::vector<xcb_window_t> transientsOf(xcb_window_t) const;
    void desktop(int);
    void moveDesktop(Client &, uint32_t);
    void setSticky(Client &, bool);
    void maximize(Client &, bool, int monitor = -1);
    void fullscreen(Client &, bool);
    void tile(Client &, int side, int monitor = -1);
    void restore(Client &);
    void moveToMonitor(Client &, int direction);
    void showDesktop(bool);
    int layerOf(const Client &) const;
    void restack();
    bool visible(const Client &) const;
    Client *frame(xcb_window_t);
    int buttonAt(const Client &, int, int) const;
    int edgesAt(const Client &, int, int) const;
    void setFrameCursor(Client &, int edges);
    MenuState menuState(const Client &) const;
    void openMenu(Client &, int x, int y);

    // Interactive move/resize
    void startDrag(Client &, int mode, int edges, int rx, int ry, bool clickToEnd = false);
    bool grabPointer();
    void dragMotion(int rx, int ry);
    void endDrag(bool commit);
    // Snap codes: 1-6 as Client::tile, 7 maximize.
    Rect snapTarget(int snap, int monitor) const;
    // The frame as people see it: without the invisible shadow of client-side decorations.
    Rect visibleRect(const Client &) const;
    void setVisibleRect(Client &, const Rect &);
    void tileStep(Client &, Bind);
    void outline(const Rect *);

    // Keyboard
    void keys();
    void key(xcb_key_press_event_t *);
    void keyRelease(xcb_key_release_event_t *);
    void run(Bind);
    std::vector<WindowInfo> switchInfos();
    void startSwitch(bool back);
    void stepSwitch(int delta);
    void endSwitch(bool commit);
    void event(xcb_generic_event_t *);
};
} // namespace luvarek
