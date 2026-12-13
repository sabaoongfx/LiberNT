/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests which activation calls on a WS_EX_NOACTIVATE window move the foreground
 * COPYRIGHT:   Copyright 2026 Sabaoon <sabaoongfx@gmail.com>
 */

#include "precomp.h"

#define NA_MAIN_CLASS   L"NoActivateWindowPosMain"
#define NA_HELPER_CLASS L"NoActivateWindowPosHelper"
#define WM_NA_DESTROY   (WM_APP + 1)
#define WM_NA_SHOW      (WM_APP + 2)

static HWND g_Main;
static HWND g_Helper;
static HANDLE g_Ready;
static volatile LONG g_MainDeactivated;

typedef struct _NA_CASE
{
    DWORD ExStyle;
    BOOL FullScreen;
} NA_CASE;

static const NA_CASE *g_HelperCase;
static BOOL g_HelperShows;

static void Drain(void)
{
    MSG Msg;

    while (PeekMessageW(&Msg, NULL, 0, 0, PM_REMOVE))
        DispatchMessageW(&Msg);
}

static void PumpWait(HANDLE Handle)
{
    DWORD End = GetTickCount() + 5000;
    MSG Msg;

    for (;;)
    {
        DWORD Now = GetTickCount();
        if ((LONG)(End - Now) <= 0)
            break;
        if (MsgWaitForMultipleObjects(1, &Handle, FALSE, End - Now, QS_ALLINPUT) == WAIT_OBJECT_0)
            break;
        while (PeekMessageW(&Msg, NULL, 0, 0, PM_REMOVE))
            DispatchMessageW(&Msg);
    }
}

static LRESULT CALLBACK MainProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    if (hWnd == g_Main &&
        ((Msg == WM_ACTIVATE && LOWORD(wParam) == WA_INACTIVE) ||
         (Msg == WM_NCACTIVATE && !wParam)))
    {
        InterlockedIncrement(&g_MainDeactivated);
    }
    return DefWindowProcW(hWnd, Msg, wParam, lParam);
}

static HWND CreateHelper(const NA_CASE *Case)
{
    HWND hWnd;

    hWnd = CreateWindowW(NA_HELPER_CLASS, L"", 0, 0, 0, 0, 0, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!hWnd)
        return NULL;
    SetWindowLongW(hWnd, GWL_STYLE, 0);
    SetWindowLongW(hWnd, GWL_EXSTYLE, (LONG)Case->ExStyle);
    return hWnd;
}

static void ShowHelper(HWND hWnd, const NA_CASE *Case)
{
    int x = 400, y = 100, cx = 100, cy = 100;
    BOOL Ret;

    if (Case->FullScreen)
    {
        x = 0;
        y = 0;
        cx = GetSystemMetrics(SM_CXSCREEN);
        cy = GetSystemMetrics(SM_CYSCREEN);
    }
    Ret = SetWindowPos(hWnd, HWND_TOPMOST, x, y, cx, cy, 0);
    ok(Ret, "SetWindowPos failed with %lu\n", GetLastError());
}

static DWORD WINAPI HelperThread(LPVOID Param)
{
    MSG Msg;

    PeekMessageW(&Msg, NULL, 0, 0, PM_NOREMOVE);
    if (g_HelperCase)
    {
        g_Helper = CreateHelper(g_HelperCase);
        if (g_HelperShows)
            ShowHelper(g_Helper, g_HelperCase);
    }
    SetEvent(g_Ready);
    while (GetMessageW(&Msg, NULL, 0, 0) > 0)
    {
        if (Msg.message == WM_NA_SHOW)
        {
            ShowHelper((HWND)Msg.wParam, (const NA_CASE *)Msg.lParam);
            SetEvent(g_Ready);
        }
        else if (Msg.message == WM_NA_DESTROY)
        {
            if (g_HelperCase)
                DestroyWindow(g_Helper);
            break;
        }
        DispatchMessageW(&Msg);
    }
    return 0;
}

static HANDLE StartHelper(const NA_CASE *Case, BOOL Shows, DWORD *ThreadId)
{
    HANDLE Thread;

    g_Helper = NULL;
    g_HelperCase = Case;
    g_HelperShows = Shows;
    Thread = CreateThread(NULL, 0, HelperThread, NULL, 0, ThreadId);
    ok(Thread != NULL, "CreateThread failed with %lu\n", GetLastError());
    if (Thread)
        PumpWait(g_Ready);
    Drain();
    return Thread;
}

static void StopHelper(HANDLE Thread, DWORD ThreadId)
{
    PostThreadMessageW(ThreadId, WM_NA_DESTROY, 0, 0);
    PumpWait(Thread);
    CloseHandle(Thread);
    Drain();
}

static HWND ThreadActive(DWORD ThreadId)
{
    GUITHREADINFO Info = { sizeof(Info) };
    BOOL Ret = GetGUIThreadInfo(ThreadId, &Info);

    ok(Ret, "GetGUIThreadInfo failed with %lu\n", GetLastError());
    return Info.hwndActive;
}

static void CheckMainKeeps(PCSTR Name)
{
    ok(GetForegroundWindow() == g_Main, "%s: the foreground window is %p, expected %p\n",
       Name, GetForegroundWindow(), g_Main);
    ok(GetActiveWindow() == g_Main, "%s: the active window is %p, expected %p\n",
       Name, GetActiveWindow(), g_Main);
    ok(g_MainDeactivated == 0, "%s: the main window got %ld deactivation messages\n",
       Name, g_MainDeactivated);
}

static void CheckHelperTakes(HWND Helper, DWORD ThreadId, PCSTR Name)
{
    HWND Active = ThreadActive(ThreadId);

    ok(GetForegroundWindow() == Helper, "%s: the foreground window is %p, expected %p\n",
       Name, GetForegroundWindow(), Helper);
    ok(Active == Helper, "%s: the active window of its thread is %p, expected %p\n",
       Name, Active, Helper);
    ok(g_MainDeactivated != 0, "%s: the main window got no deactivation message\n", Name);
}

static BOOL TakeForeground(void)
{
    DWORD End = GetTickCount() + 2000;

    SetForegroundWindow(g_Main);
    for (;;)
    {
        Drain();
        if (GetForegroundWindow() == g_Main && GetActiveWindow() == g_Main)
            return TRUE;
        if ((LONG)(End - GetTickCount()) <= 0)
            return FALSE;
        MsgWaitForMultipleObjects(0, NULL, FALSE, 10, QS_ALLINPUT);
    }
}

static void CheckOtherThread(const NA_CASE *Case, PCSTR Name)
{
    HANDLE Thread;
    DWORD ThreadId;

    if (!TakeForeground())
    {
        skip("%s: the test window could not take the foreground\n", Name);
        return;
    }

    InterlockedExchange(&g_MainDeactivated, 0);
    Thread = StartHelper(Case, TRUE, &ThreadId);
    if (!Thread)
        return;
    ok(g_Helper != NULL, "%s: the helper window was not created\n", Name);
    ok(!IsWindowVisible(g_Helper), "%s: the helper window is visible\n", Name);
    CheckMainKeeps(Name);
    ok(ThreadActive(ThreadId) == g_Helper, "%s: the active window of the helper thread is %p, expected %p\n",
       Name, ThreadActive(ThreadId), g_Helper);
    StopHelper(Thread, ThreadId);
}

static void CheckForegroundCallsOther(const NA_CASE *Case, PCSTR Name)
{
    HANDLE Thread;
    DWORD ThreadId;

    if (!TakeForeground())
    {
        skip("%s: the test window could not take the foreground\n", Name);
        return;
    }

    InterlockedExchange(&g_MainDeactivated, 0);
    Thread = StartHelper(Case, FALSE, &ThreadId);
    if (!Thread)
        return;
    ShowHelper(g_Helper, Case);
    Drain();
    CheckHelperTakes(g_Helper, ThreadId, Name);
    StopHelper(Thread, ThreadId);
}

static void CheckBackgroundCallsForeground(const NA_CASE *Case, PCSTR Name)
{
    HANDLE Thread;
    DWORD ThreadId;
    HWND Helper;

    if (!TakeForeground())
    {
        skip("%s: the test window could not take the foreground\n", Name);
        return;
    }

    Thread = StartHelper(NULL, FALSE, &ThreadId);
    if (!Thread)
        return;
    InterlockedExchange(&g_MainDeactivated, 0);
    Helper = CreateHelper(Case);
    PostThreadMessageW(ThreadId, WM_NA_SHOW, (WPARAM)Helper, (LPARAM)Case);
    PumpWait(g_Ready);
    Drain();
    CheckMainKeeps(Name);
    ok(ThreadActive(ThreadId) == NULL, "%s: the active window of the helper thread is %p\n",
       Name, ThreadActive(ThreadId));
    DestroyWindow(Helper);
    StopHelper(Thread, ThreadId);
}

static void CheckSameThread(const NA_CASE *Case, PCSTR Name)
{
    HWND Helper;

    if (!TakeForeground())
    {
        skip("%s: the test window could not take the foreground\n", Name);
        return;
    }

    InterlockedExchange(&g_MainDeactivated, 0);
    Helper = CreateHelper(Case);
    ok(Helper != NULL, "%s: the helper window was not created\n", Name);
    ShowHelper(Helper, Case);
    Drain();
    CheckHelperTakes(Helper, GetCurrentThreadId(), Name);
    DestroyWindow(Helper);
    Drain();
}

typedef enum _NA_CALL
{
    CallSetActiveWindow,
    CallSetForegroundWindow,
    CallSetFocus,
    CallShowWindow,
    CallCreateVisible
} NA_CALL;

static void CheckActivationCall(const NA_CASE *Case, PCSTR Name, NA_CALL Call)
{
    HWND Helper;

    if (!TakeForeground())
    {
        skip("%s: the test window could not take the foreground\n", Name);
        return;
    }

    InterlockedExchange(&g_MainDeactivated, 0);
    if (Call == CallCreateVisible)
        Helper = CreateWindowExW(Case->ExStyle, NA_HELPER_CLASS, L"", WS_POPUP | WS_VISIBLE,
                                 400, 100, 100, 100, NULL, NULL, GetModuleHandleW(NULL), NULL);
    else
        Helper = CreateHelper(Case);
    ok(Helper != NULL, "%s: the helper window was not created\n", Name);
    if (Call == CallSetForegroundWindow)
        ok(SetForegroundWindow(Helper), "%s: SetForegroundWindow failed\n", Name);
    else if (Call == CallSetActiveWindow)
        SetActiveWindow(Helper);
    else if (Call == CallSetFocus)
        SetFocus(Helper);
    else if (Call == CallShowWindow)
        ShowWindow(Helper, SW_SHOW);
    Drain();
    CheckHelperTakes(Helper, GetCurrentThreadId(), Name);
    DestroyWindow(Helper);
    Drain();
}

static HWND CreateStacked(DWORD ExStyle)
{
    HWND hWnd = CreateWindowExW(ExStyle | WS_EX_TOPMOST | WS_EX_TOOLWINDOW, NA_HELPER_CLASS, L"",
                                WS_POPUP | WS_VISIBLE, 120, 120, 100, 100,
                                NULL, NULL, GetModuleHandleW(NULL), NULL);

    ok(hWnd != NULL, "CreateWindowExW failed with %lu\n", GetLastError());
    Drain();
    return hWnd;
}

static BOOL IsAbove(HWND hWnd, HWND Below)
{
    HWND Walk;

    for (Walk = GetWindow(Below, GW_HWNDPREV); Walk; Walk = GetWindow(Walk, GW_HWNDPREV))
    {
        if (Walk == hWnd)
            return TRUE;
    }
    return FALSE;
}

static void CheckNextActive(DWORD BottomStyle, DWORD TopStyle, BOOL Hide, PCSTR Name)
{
    HWND Bottom, Middle, Top;

    if (!TakeForeground())
    {
        skip("%s: the test window could not take the foreground\n", Name);
        return;
    }

    Bottom = CreateStacked(BottomStyle);
    Middle = CreateStacked(WS_EX_NOACTIVATE);
    Top = CreateStacked(TopStyle);
    ok(GetForegroundWindow() == Top, "%s: the foreground window is %p, expected %p\n",
       Name, GetForegroundWindow(), Top);
    if (Hide)
        ShowWindow(Top, SW_HIDE);
    else
        DestroyWindow(Top);
    Drain();
    ok(GetForegroundWindow() == Middle, "%s: the foreground window is %p, expected %p\n",
       Name, GetForegroundWindow(), Middle);
    ok(GetActiveWindow() == Middle, "%s: the active window is %p, expected %p\n",
       Name, GetActiveWindow(), Middle);
    ok(IsAbove(Middle, Bottom), "%s: the next window went below the bottom window\n", Name);
    if (Hide)
        DestroyWindow(Top);
    DestroyWindow(Middle);
    DestroyWindow(Bottom);
    Drain();
}

START_TEST(NoActivateWindowPos)
{
    static const NA_CASE LayeredTransition =
    {
        WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, TRUE
    };
    static const NA_CASE PlainNoActivate =
    {
        WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, FALSE
    };
    WNDCLASSW Class;

    ZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = MainProc;
    Class.hInstance = GetModuleHandleW(NULL);
    Class.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    Class.lpszClassName = NA_MAIN_CLASS;
    RegisterClassW(&Class);
    Class.lpfnWndProc = DefWindowProcW;
    Class.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
    Class.lpszClassName = NA_HELPER_CLASS;
    RegisterClassW(&Class);

    g_Ready = CreateEventW(NULL, FALSE, FALSE, NULL);
    g_Main = CreateWindowW(NA_MAIN_CLASS, L"NoActivateWindowPos", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           100, 100, 300, 200, NULL, NULL, GetModuleHandleW(NULL), NULL);
    ok(g_Main != NULL, "CreateWindowW failed with %lu\n", GetLastError());
    if (!g_Main)
        return;
    UpdateWindow(g_Main);

    CheckOtherThread(&LayeredTransition, "other thread, layered no-activate");
    CheckOtherThread(&PlainNoActivate, "other thread, no-activate");
    CheckSameThread(&LayeredTransition, "same thread, layered no-activate");
    CheckSameThread(&PlainNoActivate, "same thread, no-activate");
    CheckForegroundCallsOther(&PlainNoActivate, "foreground calls other, no-activate");
    CheckBackgroundCallsForeground(&PlainNoActivate, "background calls foreground, no-activate");
    CheckActivationCall(&PlainNoActivate, "SetActiveWindow, no-activate", CallSetActiveWindow);
    CheckActivationCall(&PlainNoActivate, "SetForegroundWindow, no-activate", CallSetForegroundWindow);
    CheckActivationCall(&PlainNoActivate, "SetFocus, no-activate", CallSetFocus);
    CheckActivationCall(&PlainNoActivate, "ShowWindow, no-activate", CallShowWindow);
    CheckActivationCall(&PlainNoActivate, "visible creation, no-activate", CallCreateVisible);

    CheckNextActive(0, 0, FALSE, "destroy above a no-activate window");
    CheckNextActive(WS_EX_NOACTIVATE, WS_EX_NOACTIVATE, FALSE, "destroy, all no-activate");
    CheckNextActive(0, WS_EX_NOACTIVATE, TRUE, "hide above a no-activate window");

    DestroyWindow(g_Main);
    CloseHandle(g_Ready);
    UnregisterClassW(NA_MAIN_CLASS, GetModuleHandleW(NULL));
    UnregisterClassW(NA_HELPER_CLASS, GetModuleHandleW(NULL));
}
