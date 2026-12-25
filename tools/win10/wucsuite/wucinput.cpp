// wucinput.exe <out.log> [case]... (docs/dcomp-plan.md §11): interaction trackers moved by a user's input, for
// comparing two DWMs' logs. It injects the input itself (SendInput's wheel, InjectTouchInput), so it needs a desktop
// nobody uses: a virtual machine.
//
// A child window at (100, 100), 600x400, has one visual with a VisualInteractionSource over all of it. Each case makes a new
// tracker, configures it and its source, and injects its input; its owner logs the states with their arguments, the
// last values of each state and how many there were, and "at" the position every 50 ms. Touch goes to the tracker as an
// application gives it: TryRedirectForManipulation on WM_POINTERDOWN. "pointer" lines are what the window itself gets.
//
// Build (from the repo root, in a VS x64 prompt with the 10.0.19041.0 SDK):
//   cl /nologo /O2 /MT /EHsc /std:c++17 tools\win10\wucsuite\wucinput.cpp /Fe:build\wucsuite\wucinput.exe
//      /Fo:build\wucsuite\ /link /MANIFEST:EMBED /MANIFESTINPUT:tools\win10\ringprobe\ringprobe.manifest
//      windowsapp.lib user32.lib gdi32.lib

#include <windows.h>
#include <stdio.h>
#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Composition.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.Interactions.h>
#include <windows.ui.composition.interop.h>
#include <DispatcherQueue.h>
#include <functional>
#include <string>
#include <vector>

using namespace winrt;
using namespace winrt::Windows::Foundation::Numerics;
using namespace winrt::Windows::UI::Composition;
using namespace winrt::Windows::UI::Composition::Interactions;

static const int c_x = 100, c_y = 100, c_cx = 600, c_cy = 400;
static Compositor g_c{nullptr};
static VisualInteractionSource g_source{nullptr};
static VisualInteractionSource g_outerSource{nullptr};       // redirected too ("both")
static HWND g_hwnd;
static FILE *g_f;
static std::string g_pointers;

struct Owner : implements<Owner, IInteractionTrackerOwner>
{
    std::string m_name, m_values;        // m_name: before each line
    int m_c = 0;
    float3 m_position{};
    float m_scale = 1;
    void Flush()
    {
        if (m_c)
            fprintf(g_f, "  %svalues %s (%s)\n", m_name.c_str(), m_values.c_str(), m_c > 3 ? "many" : std::to_string(m_c).c_str());
        m_c = 0;
    }
    template <typename T> void State(const char *what, T const &a)
    {
        Flush();
        fprintf(g_f, "  %s%s %d%s\n", m_name.c_str(), what, a.RequestId(), a.IsFromBinding() ? " bound" : "");
    }
    void CustomAnimationStateEntered(InteractionTracker const &, InteractionTrackerCustomAnimationStateEnteredArgs const &a) { State("custom", a); }
    void IdleStateEntered(InteractionTracker const &, InteractionTrackerIdleStateEnteredArgs const &a) { State("idle", a); }
    void InteractingStateEntered(InteractionTracker const &, InteractionTrackerInteractingStateEnteredArgs const &a) { State("interacting", a); }
    void InertiaStateEntered(InteractionTracker const &, InteractionTrackerInertiaStateEnteredArgs const &a)
    {
        Flush();
        auto v = a.PositionVelocityInPixelsPerSecond();
        auto n = a.NaturalRestingPosition();
        fprintf(g_f, "  %sinertia %d velocity (%.0f %.0f) %.2f natural (%.0f %.0f) %.2f", m_name.c_str(), a.RequestId(), v.x, v.y,
                a.ScaleVelocityInPercentPerSecond(), n.x, n.y, a.NaturalRestingScale());
        if (auto p = a.ModifiedRestingPosition())
            fprintf(g_f, " modified (%.0f %.0f)", p.Value().x, p.Value().y);
        if (auto s = a.ModifiedRestingScale())
            fprintf(g_f, " %.2f", s.Value());
        fprintf(g_f, "%s\n", a.IsInertiaFromImpulse() ? " impulse" : "");
    }
    void RequestIgnored(InteractionTracker const &, InteractionTrackerRequestIgnoredArgs const &a) { fprintf(g_f, "  %signored %d\n", m_name.c_str(), a.RequestId()); }
    void ValuesChanged(InteractionTracker const &, InteractionTrackerValuesChangedArgs const &a)
    {
        ++m_c;
        m_position = a.Position();
        m_scale = a.Scale();
        char sz[96];
        sprintf_s(sz, "%d (%.1f %.1f) %.3f", a.RequestId(), m_position.x, m_position.y, m_scale);
        m_values = sz;
    }
};
static com_ptr<Owner> g_owner;

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_POINTERDOWN:
    {
        POINTER_INFO info;
        if (g_source && GetPointerInfo(GET_POINTERID_WPARAM(wParam), &info) && info.pointerType == PT_TOUCH)
        {
            HRESULT hr = g_source.as<ABI::Windows::UI::Composition::Interactions::IVisualInteractionSourceInterop>()
                             ->TryRedirectForManipulation(info);
            if (g_outerSource)
                g_outerSource.as<ABI::Windows::UI::Composition::Interactions::IVisualInteractionSourceInterop>()
                    ->TryRedirectForManipulation(info);
            char sz[64];
            sprintf_s(sz, " down(%08X)", (UINT)hr);
            g_pointers += sz;
        }
        return 0;
    }
    case WM_POINTERUP: g_pointers += " up"; return 0;
    case WM_POINTERCAPTURECHANGED: g_pointers += " lost"; return 0;
    case WM_POINTERUPDATE:
        if (g_pointers.size() < 4 || g_pointers.compare(g_pointers.size() - 5, 5, " move"))
            g_pointers += " move";
        return 0;
    case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: g_pointers += " wheel"; return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

static void Pump(DWORD ms)
{
    ULONGLONG end = GetTickCount64() + ms;
    for (;;)
    {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            DispatchMessageW(&msg);
        ULONGLONG now = GetTickCount64();
        if (now >= end)
            return;
        MsgWaitForMultipleObjects(0, nullptr, FALSE, (DWORD)(end - now), QS_ALLINPUT);
    }
}

// ---- Input ----------------------------------------------------------------------------------------------------------

static void Wheel(int delta, bool fHorizontal = false)
{
    INPUT in = {INPUT_MOUSE};
    in.mi.dwFlags = fHorizontal ? MOUSEEVENTF_HWHEEL : MOUSEEVENTF_WHEEL;
    in.mi.mouseData = delta;
    SendInput(1, &in, sizeof(in));
}

static void Key(WORD vk, bool fDown)
{
    INPUT in = {INPUT_KEYBOARD};
    in.ki.wVk = vk;
    in.ki.dwFlags = fDown ? 0 : KEYEVENTF_KEYUP;
    SendInput(1, &in, sizeof(in));
}

struct Point { double x, y; };
// Contacts at the window's points; their flags the same.
static void Touch(const std::vector<Point> &points, UINT flags)
{
    POINTER_TOUCH_INFO rg[4] = {};
    for (size_t i = 0; i < points.size(); ++i)
    {
        POINTER_TOUCH_INFO &t = rg[i];
        t.pointerInfo.pointerType = PT_TOUCH;
        t.pointerInfo.pointerId = (UINT)i;
        t.pointerInfo.ptPixelLocation = {c_x + (LONG)points[i].x, c_y + (LONG)points[i].y};
        t.pointerInfo.pointerFlags = flags;
        t.touchMask = TOUCH_MASK_CONTACTAREA;
        POINT p = t.pointerInfo.ptPixelLocation;
        t.rcContact = {p.x - 2, p.y - 2, p.x + 2, p.y + 2};
    }
    if (!InjectTouchInput((UINT32)points.size(), rg))
        fprintf(g_f, "  injection failed %u\n", GetLastError());
}

// The contacts go from one set of points to another in ms, a frame every 10 ms, and stay for hold.
static void Drag(std::vector<Point> from, std::vector<Point> to, int ms, int hold = 0, std::vector<Point> *pTrace = nullptr,
                 std::vector<Point> back = {})
{
    const UINT contact = POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT;
    Touch(from, contact | POINTER_FLAG_DOWN);
    Pump(30);       // the application redirects it
    std::vector<Point> at = from;
    int c = ms / 10;
    for (int i = 1; i <= c; ++i)
    {
        for (size_t j = 0; j < at.size(); ++j)
            at[j] = {from[j].x + (to[j].x - from[j].x) * i / c, from[j].y + (to[j].y - from[j].y) * i / c};
        Touch(at, contact | POINTER_FLAG_UPDATE);
        Pump(10);
        if (i % 5 == 0 && g_owner)
            fprintf(g_f, "  at %d%% (%.0f %.0f) %.2f\n", i * 100 / c, g_owner->m_position.x, g_owner->m_position.y, g_owner->m_scale);
    }
    for (int i = 1; i <= c && !back.empty(); ++i)
    {
        for (size_t j = 0; j < at.size(); ++j)
            at[j] = {to[j].x + (back[j].x - to[j].x) * i / c, to[j].y + (back[j].y - to[j].y) * i / c};
        Touch(at, contact | POINTER_FLAG_UPDATE);
        Pump(10);
        if (i % 5 == 0 && g_owner)
            fprintf(g_f, "  back %d%% (%.0f %.0f) %.2f\n", i * 100 / c, g_owner->m_position.x, g_owner->m_position.y, g_owner->m_scale);
    }
    for (int t = 0; t < hold; t += 20)
    {
        Touch(at, contact | POINTER_FLAG_UPDATE);
        Pump(20);
    }
    Touch(at, POINTER_FLAG_UP);
}

// ---- Cases ----------------------------------------------------------------------------------------------------------

typedef std::function<void(InteractionTracker const &, VisualInteractionSource const &)> Set;
static std::vector<std::string> g_only;

static void Case(ContainerVisual const &root, const char *name, Set set, std::function<void()> input, DWORD after = 1500)
{
    if (!g_only.empty())
    {
        bool f = false;
        for (auto &s : g_only)
            f = f || std::string(name).find(s) == 0;
        if (!f)
            return;
    }
    fprintf(g_f, "%s\n", name);
    fflush(g_f);
    try
    {
        auto v = g_c.CreateSpriteVisual();
        v.Size({(float)c_cx, (float)c_cy});
        v.Brush(g_c.CreateColorBrush({255, 60, 90, 160}));
        root.Children().InsertAtTop(v);
        g_owner = make_self<Owner>();
        auto t = InteractionTracker::CreateWithOwner(g_c, g_owner.as<IInteractionTrackerOwner>());
        t.MaxPosition({1000, 1000, 0});
        t.MinScale(0.5f);
        t.MaxScale(4);
        auto s = VisualInteractionSource::Create(v);
        s.PositionXSourceMode(InteractionSourceMode::EnabledWithInertia);
        s.PositionYSourceMode(InteractionSourceMode::EnabledWithInertia);
        s.ScaleSourceMode(InteractionSourceMode::EnabledWithInertia);
        s.ManipulationRedirectionMode(VisualInteractionSourceRedirectionMode::CapableTouchpadAndPointerWheel);
        t.TryUpdatePosition({300, 300, 0});
        if (set)
            set(t, s);
        t.InteractionSources().Add(s);
        g_source = s;
        Pump(300);
        g_owner->Flush();
        g_pointers.clear();
        SetCursorPos(c_x + 200, c_y + 150);
        Pump(100);
        g_pointers.clear();
        input();
        Pump(after);
        g_owner->Flush();
        fprintf(g_f, "  pointer:%s\n", g_pointers.c_str());
        g_source = nullptr;
        root.Children().RemoveAll();
        t.Close();
    }
    catch (hresult_error const &e)
    {
        fprintf(g_f, "  failed %08X %ls\n", (UINT)e.code(), e.message().c_str());
    }
    Pump(100);
}

// A tracker's visual in another tracker's: "in" and "out" lines. The inner one starts at at, the outer one at 300.
static void Nested(ContainerVisual const &root, const char *name, float3 at, InteractionChainingMode mode,
                   std::function<void()> input, Set set = nullptr)
{
    VisualInteractionSource sOut{nullptr};
    InteractionTracker tOut{nullptr};
    auto owner = make_self<Owner>();
    owner->m_name = "out ";
    Case(root, name, [&](InteractionTracker const &t, VisualInteractionSource const &s) {
        auto v = s.Source().as<ContainerVisual>();
        g_owner->m_name = "in ";
        // The case's visual is the inner one; the outer one goes around it.
        auto out = g_c.CreateContainerVisual();
        out.Size({(float)c_cx, (float)c_cy});
        root.Children().Remove(v);
        out.Children().InsertAtTop(v);
        root.Children().InsertAtTop(out);
        tOut = InteractionTracker::CreateWithOwner(g_c, owner.as<IInteractionTrackerOwner>());
        tOut.MaxPosition({1000, 1000, 0});
        tOut.MinScale(0.5f);
        tOut.MaxScale(4);
        tOut.TryUpdatePosition({300, 300, 0});
        sOut = VisualInteractionSource::Create(out);
        sOut.PositionXSourceMode(InteractionSourceMode::EnabledWithInertia);
        sOut.PositionYSourceMode(InteractionSourceMode::EnabledWithInertia);
        sOut.ScaleSourceMode(InteractionSourceMode::EnabledWithInertia);
        sOut.ManipulationRedirectionMode(VisualInteractionSourceRedirectionMode::CapableTouchpadAndPointerWheel);
        tOut.InteractionSources().Add(sOut);
        t.TryUpdatePosition(at);
        s.PositionXChainingMode(mode);
        s.PositionYChainingMode(mode);
        s.ScaleChainingMode(mode);
        g_outerSource = strstr(name, "both") ? sOut : nullptr;
        if (set)
            set(t, s);
    }, [&] { owner->Flush(); input(); }, 2000);
    g_outerSource = nullptr;
    owner->Flush();
    if (tOut)
        tOut.Close();
}

int main(int argc, char **argv)
{
    if (argc < 2 || fopen_s(&g_f, argv[1], "w"))
        return 1;
    for (int i = 2; i < argc; ++i)
        g_only.push_back(argv[i]);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    init_apartment(apartment_type::single_threaded);
    winrt::Windows::System::DispatcherQueueController queue{nullptr};
    DispatcherQueueOptions o = {sizeof(o), DQTYPE_THREAD_CURRENT, DQTAT_COM_STA};
    check_hresult(CreateDispatcherQueueController(o, reinterpret_cast<ABI::Windows::System::IDispatcherQueueController **>(put_abi(queue))));
    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.lpszClassName = L"wucinput";
    wc.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    RegisterClassW(&wc);
    // A child window: 19041's DesktopWindowTarget gives its root an input sink, without which nothing is redirected, only
    // in one (dcomp DesktopWindowTarget::Api::put_Root 0x18014CF50).
    HWND hwndTop = CreateWindowExW(WS_EX_TOPMOST, L"wucinput", L"wucinput", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, c_x, c_y, c_cx, c_cy,
                                   nullptr, nullptr, nullptr, nullptr);
    g_hwnd = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP, L"wucinput", L"wucinput", WS_CHILD | WS_VISIBLE, 0, 0, c_cx, c_cy,
                             hwndTop, nullptr, nullptr, nullptr);
    SetForegroundWindow(hwndTop);
    SetFocus(g_hwnd);
    if (!InitializeTouchInjection(4, TOUCH_FEEDBACK_NONE))
        fprintf(g_f, "no touch injection %u\n", GetLastError());
    try
    {
        g_c = Compositor();
        Desktop::DesktopWindowTarget target{nullptr};
        check_hresult(g_c.as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            g_hwnd, true, reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget **>(put_abi(target))));
        auto root = g_c.CreateContainerVisual();
        target.Root(root);
        Pump(500);
        auto run = [&](const char *n, Set set, std::function<void()> input, DWORD after = 1500) { Case(root, n, set, input, after); };
        typedef InteractionSourceMode M;

        run("wheel.down", nullptr, [] { Wheel(-120); });
        run("wheel.up", nullptr, [] { Wheel(120); });
        run("wheel.down.twice", nullptr, [] { Wheel(-120); Pump(80); Wheel(-120); });
        run("wheel.down.many", nullptr, [] { for (int i = 0; i < 6; ++i) { Wheel(-120); Pump(30); } });
        run("wheel.small", nullptr, [] { Wheel(-30); });
        run("wheel.up.past", [](auto &t, auto &) { t.TryUpdatePosition({300, 20, 0}); }, [] { Wheel(120); });
        run("wheel.horizontal", nullptr, [] { Wheel(120, true); });
        run("wheel.control", nullptr, [] { Key(VK_CONTROL, true); Pump(50); Wheel(120); Pump(400); Wheel(-120); Pump(50); Key(VK_CONTROL, false); });
        run("wheel.shift", nullptr, [] { Key(VK_SHIFT, true); Pump(50); Wheel(-120); Pump(50); Key(VK_SHIFT, false); });
        run("wheel.x.only", [](auto &, auto &s) { s.PositionYSourceMode(M::Disabled); }, [] { Wheel(-120); });
        run("wheel.none", [](auto &, auto &s) { s.PositionXSourceMode(M::Disabled); s.PositionYSourceMode(M::Disabled); }, [] { Wheel(-120); });
        run("wheel.no.inertia", [](auto &, auto &s) { s.PositionYSourceMode(M::EnabledWithoutInertia); }, [] { Wheel(-120); });
        run("wheel.not.redirected", [](auto &, auto &s) { s.ManipulationRedirectionMode(VisualInteractionSourceRedirectionMode::Off); }, [] { Wheel(-120); });
        run("wheel.config.disabled", [](auto &, auto &s) { s.PointerWheelConfig().PositionYSourceMode(InteractionSourceRedirectionMode::Disabled); }, [] { Wheel(-120); });
        run("wheel.then.request", nullptr, [] { Wheel(-120); Pump(80); });

        run("touch.pan", nullptr, [] { Drag({{300, 200}}, {{200, 120}}, 300, 200); });
        run("touch.pan.x", nullptr, [] { Drag({{300, 200}}, {{200, 200}}, 300, 200); });
        run("touch.pan.small", nullptr, [] { Drag({{300, 200}}, {{298, 199}}, 100, 200); });
        run("touch.flick", nullptr, [] { Drag({{300, 200}}, {{220, 200}}, 100); }, 3000);
        run("touch.flick.diagonal", nullptr, [] { Drag({{300, 200}}, {{220, 140}}, 100); }, 3000);
        run("touch.past", [](auto &t, auto &) { t.TryUpdatePosition({20, 20, 0}); }, [] { Drag({{200, 200}}, {{350, 200}}, 300, 200); }, 2000);
        run("touch.rails", [](auto &, auto &s) { s.IsPositionXRailsEnabled(true); s.IsPositionYRailsEnabled(true); },
            [] { Drag({{300, 200}}, {{200, 190}}, 300, 200); });
        run("touch.no.rails", [](auto &, auto &s) { s.IsPositionXRailsEnabled(false); s.IsPositionYRailsEnabled(false); },
            [] { Drag({{300, 200}}, {{200, 190}}, 300, 200); });
        run("touch.no.inertia", [](auto &, auto &s) { s.PositionXSourceMode(M::EnabledWithoutInertia); }, [] { Drag({{300, 200}}, {{220, 200}}, 100); });
        run("touch.y.only", [](auto &, auto &s) { s.PositionXSourceMode(M::Disabled); s.ScaleSourceMode(M::Disabled); },
            [] { Drag({{300, 200}}, {{200, 120}}, 300, 200); });
        run("touch.none", [](auto &, auto &s) { s.PositionXSourceMode(M::Disabled); s.PositionYSourceMode(M::Disabled); s.ScaleSourceMode(M::Disabled); },
            [] { Drag({{300, 200}}, {{200, 120}}, 300, 200); });
        run("touch.pinch", nullptr, [] { Drag({{250, 200}, {350, 200}}, {{200, 200}, {400, 200}}, 300, 200); });
        run("touch.pinch.past", nullptr, [] { Drag({{100, 200}, {500, 200}}, {{270, 200}, {330, 200}}, 300, 200); }, 2000);
        run("touch.pinch.scale.only", [](auto &, auto &s) { s.PositionXSourceMode(M::Disabled); s.PositionYSourceMode(M::Disabled); },
            [] { Drag({{250, 200}, {350, 200}}, {{200, 200}, {400, 200}}, 300, 200); });
        run("touch.again", nullptr, [] { Drag({{300, 200}}, {{220, 200}}, 100); Pump(150); Drag({{300, 200}}, {{300, 100}}, 200, 200); });
        run("touch.then.wheel", nullptr, [] { Drag({{300, 200}}, {{220, 200}}, 100); Pump(150); Wheel(-120); });
        run("touch.request", nullptr, [] {
            const UINT contact = POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT;
            Touch({{300, 200}}, contact | POINTER_FLAG_DOWN); Pump(30);
            for (int i = 1; i <= 10; ++i) { Touch({{300.0 - i * 5, 200}}, contact | POINTER_FLAG_UPDATE); Pump(10); }
            Pump(50);
            Touch({{250, 200}}, POINTER_FLAG_UP); });
        run("touch.modifier.half", [](auto &t, auto &s) {
            auto m = CompositionConditionalValue::Create(g_c);
            m.Condition(g_c.CreateExpressionAnimation(L"true"));
            auto e = g_c.CreateExpressionAnimation(L"s.DeltaPosition.X * 0.5");
            e.SetReferenceParameter(L"s", s);
            m.Value(e);
            s.ConfigureDeltaPositionXModifiers({m});
        }, [] { Drag({{300, 200}}, {{200, 200}}, 300, 200); });
        run("touch.resistance", [](auto &t, auto &s) {
            t.TryUpdatePosition({0, 0, 0});
            t.MinPosition({-100, 0, 0});
            auto m = CompositionConditionalValue::Create(g_c);
            auto c = g_c.CreateExpressionAnimation(L"t.Position.X < 0");
            c.SetReferenceParameter(L"t", t);
            m.Condition(c);
            auto e = g_c.CreateExpressionAnimation(L"s.DeltaPosition.X * 0.25");
            e.SetReferenceParameter(L"s", s);
            m.Value(e);
            s.ConfigureDeltaPositionXModifiers({m});
        }, [] { Drag({{200, 200}}, {{400, 200}}, 300, 200); });
        run("touch.rest", [](auto &t, auto &) {
            auto m = InteractionTrackerInertiaRestingValue::Create(g_c);
            m.Condition(g_c.CreateExpressionAnimation(L"true"));
            m.RestingValue(g_c.CreateExpressionAnimation(L"Round(this.Target.NaturalRestingPosition.X / 100) * 100"));
            t.ConfigurePositionXInertiaModifiers({m});
        }, [] { Drag({{300, 200}}, {{220, 200}}, 100); }, 3000);

        typedef InteractionChainingMode C;
        auto nested = [&](const char *n, float3 at, C mode, std::function<void()> input, Set set = nullptr) { Nested(root, n, at, mode, input, set); };
        auto down = [] { Wheel(-120); };
        nested("nest.wheel.middle", {300, 300, 0}, C::Auto, down);
        nested("nest.wheel.limit", {300, 1000, 0}, C::Auto, down);
        nested("nest.wheel.near", {300, 950, 0}, C::Auto, down);
        nested("nest.wheel.near.twice", {300, 950, 0}, C::Auto, [] { Wheel(-120); Pump(80); Wheel(-120); });
        nested("nest.wheel.near.later", {300, 950, 0}, C::Auto, [] { Wheel(-120); Pump(600); Wheel(-120); });
        nested("nest.wheel.back", {300, 1000, 0}, C::Auto, [] { Wheel(120); });
        nested("nest.wheel.near.always", {300, 950, 0}, C::Always, down);
        nested("nest.wheel.limit.always", {300, 1000, 0}, C::Always, down);
        nested("nest.wheel.limit.never", {300, 1000, 0}, C::Never, down);
        nested("nest.wheel.x.only", {300, 300, 0}, C::Auto, down, [](auto &, auto &s) { s.PositionYSourceMode(M::Disabled); });
        nested("nest.wheel.control", {300, 300, 0}, C::Auto, [] { Key(VK_CONTROL, true); Pump(50); Wheel(120); Pump(50); Key(VK_CONTROL, false); },
               [](auto &t, auto &) { t.MaxScale(1); });
        auto up = [] { Drag({{300, 300}}, {{300, 200}}, 300, 200); };
        auto turn = [] { Drag({{300, 200}}, {{300, 300}}, 300, 0); };
        nested("nest.touch.middle", {300, 300, 0}, C::Auto, up);
        nested("nest.touch.limit", {300, 1000, 0}, C::Auto, up);
        nested("nest.touch.near", {300, 960, 0}, C::Auto, up);
        nested("nest.touch.near.always", {300, 960, 0}, C::Always, up);
        nested("nest.touch.limit.never", {300, 1000, 0}, C::Never, up);
        nested("nest.touch.back", {300, 1000, 0}, C::Auto, turn);
        nested("nest.touch.y.only", {1000, 300, 0}, C::Auto, [] { Drag({{300, 300}}, {{200, 220}}, 300, 200); });
        nested("nest.touch.x.only", {300, 300, 0}, C::Auto, up, [](auto &, auto &s) { s.PositionYSourceMode(M::Disabled); });
        nested("nest.touch.flick", {300, 1000, 0}, C::Auto, [] { Drag({{300, 300}}, {{300, 220}}, 100); });
        nested("nest.both.middle", {300, 300, 0}, C::Auto, up);
        nested("nest.both.limit", {300, 1000, 0}, C::Auto, up);
        nested("nest.both.near", {300, 960, 0}, C::Auto, up);
        nested("nest.both.near.always", {300, 960, 0}, C::Always, up);
        nested("nest.both.limit.never", {300, 1000, 0}, C::Never, up);
        nested("nest.both.back", {300, 1000, 0}, C::Auto, turn);
        nested("nest.both.up.back", {300, 1000, 0}, C::Auto, [] { Drag({{300, 300}}, {{300, 200}}, 200, 0, nullptr, {{300, 300}}); });
        nested("nest.both.near.back", {300, 960, 0}, C::Always, [] { Drag({{300, 300}}, {{300, 200}}, 200, 0, nullptr, {{300, 300}}); });
        nested("nest.both.other.axis", {1000, 300, 0}, C::Auto, [] { Drag({{300, 300}}, {{200, 220}}, 300, 200); });
        nested("nest.both.other.axis.always", {1000, 300, 0}, C::Always, [] { Drag({{300, 300}}, {{200, 220}}, 300, 200); });
        nested("nest.both.x.only", {300, 300, 0}, C::Auto, [] { Drag({{300, 300}}, {{200, 220}}, 300, 200); }, [](auto &, auto &s) { s.PositionYSourceMode(M::Disabled); });
        nested("nest.both.flick", {300, 1000, 0}, C::Auto, [] { Drag({{300, 300}}, {{300, 220}}, 100); });
        nested("nest.both.flick.near", {300, 960, 0}, C::Auto, [] { Drag({{300, 300}}, {{300, 220}}, 100); });
        nested("nest.both.pinch", {300, 300, 0}, C::Auto, [] { Drag({{250, 200}, {350, 200}}, {{200, 200}, {400, 200}}, 300, 200); },
               [](auto &t, auto &) { t.MaxScale(1); });
        target.Root(nullptr);
    }
    catch (hresult_error const &e)
    {
        fprintf(g_f, "failed %08X %ls\n", (UINT)e.code(), e.message().c_str());
    }
    fprintf(g_f, "done\n");
    fclose(g_f);
    ExitProcess(0);
}
