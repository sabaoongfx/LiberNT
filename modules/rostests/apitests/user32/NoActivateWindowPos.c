/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests what SetWindowPos without SWP_NOACTIVATE does to the foreground when it moves a
 *              WS_EX_NOACTIVATE window, called from another thread and from the active window's own thread
 * COPYRIGHT:   Copyright 2026 Sabaoon <sabaoongfx@gmail.com>
 */

#include "precomp.h"

#define NA_MAIN_CLASS   L"NoActivateWindowPosMain"
#define NA_HELPER_CLASS L"NoActivateWindowPosHelper"
#define WM_NA_DESTROY   (WM_APP + 1)
#define NA_WAIT_LIMIT   5000

static HWND g_Main;
static HWND g_Helper;
static HANDLE g_Ready;
static volatile LONG g_MainDeactivated;

typedef struct _NA_CASE
{
    PCSTR Name;
    DWORD ExStyle;
    BOOL FullScreen;
} NA_CASE;

/* Handles every message, sent message and queued activation event already waiting for this thread */
static void DrainQueue(void)
{
    MSG Msg;

    while (PeekMessageW(&Msg, NULL, 0, 0, PM_REMOVE))
        DispatchMessageW(&Msg);
}

/* Handles this thread's messages until the handle is signalled; NA_WAIT_LIMIT only bounds a hang */
static BOOL PumpWait(HANDLE Handle)
{
    DWORD Start = GetTickCount();
    DWORD Elapsed;

    for (;;)
    {
        Elapsed = GetTickCount() - Start;
        if (Elapsed >= NA_WAIT_LIMIT)
            return FALSE;
        if (MsgWaitForMultipleObjects(1, &Handle, FALSE, NA_WAIT_LIMIT - Elapsed, QS_ALLINPUT) == WAIT_OBJECT_0)
        {
            DrainQueue();
            return TRUE;
        }
        DrainQueue();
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

/* Builds the window the way Firefox does: no style yet, then the no-activate style, then SetWindowPos
 * without SWP_NOACTIVATE. The window stays hidden. */
static HWND CreateHelper(const NA_CASE *Case)
{
    HWND hWnd;
    int x = 400, y = 100, cx = 100, cy = 100;

    hWnd = CreateWindowW(NA_HELPER_CLASS, L"", 0, 0, 0, 0, 0, NULL, NULL, GetModuleHandleW(NULL), NULL);
    if (!hWnd)
        return NULL;
    SetWindowLongW(hWnd, GWL_STYLE, 0);
    SetWindowLongW(hWnd, GWL_EXSTYLE, (LONG)Case->ExStyle);
    if (Case->FullScreen)
    {
        x = 0;
        y = 0;
        cx = GetSystemMetrics(SM_CXSCREEN);
        cy = GetSystemMetrics(SM_CYSCREEN);
    }
    SetWindowPos(hWnd, HWND_TOPMOST, x, y, cx, cy, 0);
    return hWnd;
}

static DWORD WINAPI HelperThread(LPVOID Param)
{
    MSG Msg;

    g_Helper = CreateHelper((const NA_CASE *)Param);
    /* Any activation event for the main thread is queued before this */
    SetEvent(g_Ready);
    while (GetMessageW(&Msg, NULL, 0, 0) > 0)
    {
        if (Msg.message == WM_NA_DESTROY)
        {
            DestroyWindow(g_Helper);
            break;
        }
        DispatchMessageW(&Msg);
    }
    return 0;
}

/* SetForegroundWindow on a window of this thread activates it before it returns */
static BOOL TakeForeground(void)
{
    SetForegroundWindow(g_Main);
    DrainQueue();
    return GetForegroundWindow() == g_Main && GetActiveWindow() == g_Main;
}

static void CheckOtherThread(const NA_CASE *Case)
{
    HANDLE Thread;
    DWORD ThreadId;

    if (!TakeForeground())
    {
        skip("other thread, %s: the test window could not take the foreground\n", Case->Name);
        return;
    }

    InterlockedExchange(&g_MainDeactivated, 0);
    g_Helper = NULL;
    Thread = CreateThread(NULL, 0, HelperThread, (PVOID)Case, 0, &ThreadId);
    ok(Thread != NULL, "other thread, %s: CreateThread failed with %lu\n", Case->Name, GetLastError());
    if (!Thread)
        return;
    ok(PumpWait(g_Ready), "other thread, %s: the helper thread did not finish SetWindowPos\n", Case->Name);

    ok(g_Helper != NULL, "other thread, %s: the helper window was not created\n", Case->Name);
    ok(!IsWindowVisible(g_Helper), "other thread, %s: the helper window is visible\n", Case->Name);
    ok(GetForegroundWindow() == g_Main, "other thread, %s: the foreground window is %p, expected %p\n",
       Case->Name, GetForegroundWindow(), g_Main);
    ok(GetActiveWindow() == g_Main, "other thread, %s: the active window is %p, expected %p\n",
       Case->Name, GetActiveWindow(), g_Main);
    ok(g_MainDeactivated == 0, "other thread, %s: the main window got %ld deactivation messages\n",
       Case->Name, g_MainDeactivated);

    PostThreadMessageW(ThreadId, WM_NA_DESTROY, 0, 0);
    ok(PumpWait(Thread), "other thread, %s: the helper thread did not exit\n", Case->Name);
    CloseHandle(Thread);
}

static void CheckSameThread(const NA_CASE *Case)
{
    HWND Helper;

    if (!TakeForeground())
    {
        skip("same thread, %s: the test window could not take the foreground\n", Case->Name);
        return;
    }

    InterlockedExchange(&g_MainDeactivated, 0);
    /* Every step runs on this thread and is finished when CreateHelper returns */
    Helper = CreateHelper(Case);
    DrainQueue();

    ok(Helper != NULL, "same thread, %s: the helper window was not created\n", Case->Name);
    ok(!IsWindowVisible(Helper), "same thread, %s: the helper window is visible\n", Case->Name);
    /* WS_EX_NOACTIVATE does not stop SetWindowPos from activating a window of the calling thread */
    ok(GetForegroundWindow() == Helper, "same thread, %s: the foreground window is %p, expected the helper %p\n",
       Case->Name, GetForegroundWindow(), Helper);
    ok(GetActiveWindow() == Helper, "same thread, %s: the active window is %p, expected the helper %p\n",
       Case->Name, GetActiveWindow(), Helper);
    ok(g_MainDeactivated > 0, "same thread, %s: the main window got no deactivation message\n", Case->Name);

    /* Give the foreground back while this thread still holds it, so the next case can take it */
    SetForegroundWindow(g_Main);
    DestroyWindow(Helper);
    DrainQueue();
}

START_TEST(NoActivateWindowPos)
{
    static const NA_CASE LayeredTransition =
    {
        "layered no-activate", WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, TRUE
    };
    static const NA_CASE PlainNoActivate =
    {
        "no-activate", WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, FALSE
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
    DrainQueue();

    /* The other-thread cases run first: the same-thread cases move the foreground */
    CheckOtherThread(&LayeredTransition);
    CheckOtherThread(&PlainNoActivate);
    CheckSameThread(&LayeredTransition);
    CheckSameThread(&PlainNoActivate);

    DestroyWindow(g_Main);
    CloseHandle(g_Ready);
    UnregisterClassW(NA_MAIN_CLASS, GetModuleHandleW(NULL));
    UnregisterClassW(NA_HELPER_CLASS, GetModuleHandleW(NULL));
}
