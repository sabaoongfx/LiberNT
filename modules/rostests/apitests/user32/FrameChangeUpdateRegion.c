/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Tests that a frame change which moves the client area inside the window
 *              keeps the client content at the new client origin and invalidates only the exposed strips
 * COPYRIGHT:   Copyright 2026 Sabaoon <sabaoongfx@gmail.com>
 */

#include "precomp.h"

#define FC_CLASS L"FrameChangeUpdateRegion"

/* Two marks the window paints at fixed client positions, both inside the old client */
static const RECT g_RedMark  = {8, 8, 48, 48};
static const RECT g_BlueMark = {300, 200, 340, 240};

static volatile LONG g_Paints;

static LRESULT CALLBACK FrameChangeProc(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
    switch (Msg)
    {
        case WM_ERASEBKGND:
            /* WM_PAINT covers the whole client */
            return 1;

        case WM_PAINT:
        {
            PAINTSTRUCT Paint;
            RECT Client;
            HBRUSH Red, Blue;

            BeginPaint(hWnd, &Paint);
            GetClientRect(hWnd, &Client);
            Red = CreateSolidBrush(RGB(255, 0, 0));
            Blue = CreateSolidBrush(RGB(0, 0, 255));
            FillRect(Paint.hdc, &Client, (HBRUSH)GetStockObject(WHITE_BRUSH));
            FillRect(Paint.hdc, &g_RedMark, Red);
            FillRect(Paint.hdc, &g_BlueMark, Blue);
            DeleteObject(Red);
            DeleteObject(Blue);
            EndPaint(hWnd, &Paint);
            InterlockedIncrement(&g_Paints);
            return 0;
        }
    }
    return DefWindowProcW(hWnd, Msg, wParam, lParam);
}

/* Reads the window's own surface, so no composition pass is needed */
static COLORREF ClientPixel(HWND hWnd, int x, int y)
{
    HDC hdc = GetDC(hWnd);
    COLORREF Color = GetPixel(hdc, x, y);
    ReleaseDC(hWnd, hdc);
    return Color;
}

static void CheckMarks(HWND hWnd, PCSTR When)
{
    COLORREF Color;

    Color = ClientPixel(hWnd, (g_RedMark.left + g_RedMark.right) / 2, (g_RedMark.top + g_RedMark.bottom) / 2);
    ok(Color == RGB(255, 0, 0), "%s: the red mark is %06lx\n", When, Color);
    Color = ClientPixel(hWnd, (g_BlueMark.left + g_BlueMark.right) / 2, (g_BlueMark.top + g_BlueMark.bottom) / 2);
    ok(Color == RGB(0, 0, 255), "%s: the blue mark is %06lx\n", When, Color);
}

static void TraceRegion(HRGN Region)
{
    DWORD Size = GetRegionData(Region, 0, NULL);
    RGNDATA *Data;
    RECT *Rects;
    DWORD i;

    Data = HeapAlloc(GetProcessHeap(), 0, Size);
    if (!Data)
        return;
    if (GetRegionData(Region, Size, Data))
    {
        Rects = (RECT *)Data->Buffer;
        for (i = 0; i < Data->rdh.nCount; i++)
        {
            trace("  update rect %lu: %ld,%ld-%ld,%ld\n", i,
                  Rects[i].left, Rects[i].top, Rects[i].right, Rects[i].bottom);
        }
    }
    HeapFree(GetProcessHeap(), 0, Data);
}

START_TEST(FrameChangeUpdateRegion)
{
    WNDCLASSW Class;
    HWND hWnd;
    RECT ClientRect, Box;
    POINT OldSize;
    HRGN Update, Expected, Kept;
    LONG Paints;
    int Kind;

    ZeroMemory(&Class, sizeof(Class));
    Class.lpfnWndProc = FrameChangeProc;
    Class.hInstance = GetModuleHandleW(NULL);
    Class.lpszClassName = FC_CLASS;
    RegisterClassW(&Class);

    /* Topmost, so no other window hides part of the client the move can keep */
    hWnd = CreateWindowExW(WS_EX_TOPMOST, FC_CLASS, L"FrameChangeUpdateRegion",
                           WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           100, 100, 400, 300, NULL, NULL, GetModuleHandleW(NULL), NULL);
    ok(hWnd != NULL, "CreateWindowExW failed with %lu\n", GetLastError());
    if (!hWnd)
        return;

    /* UpdateWindow sends WM_PAINT and returns after it */
    UpdateWindow(hWnd);
    ok(g_Paints > 0, "The window was not painted\n");
    ok(!GetUpdateRect(hWnd, NULL, FALSE), "The window still has an update region after UpdateWindow\n");

    GetClientRect(hWnd, &ClientRect);
    OldSize.x = ClientRect.right;
    OldSize.y = ClientRect.bottom;
    if (OldSize.x < g_BlueMark.right || OldSize.y < g_BlueMark.bottom)
    {
        skip("The client is only %ldx%ld\n", OldSize.x, OldSize.y);
        DestroyWindow(hWnd);
        UnregisterClassW(FC_CLASS, GetModuleHandleW(NULL));
        return;
    }
    CheckMarks(hWnd, "before the frame change");

    Paints = g_Paints;
    SetWindowLongPtrW(hWnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    ok(SetWindowPos(hWnd, NULL, 0, 0, 600, 450, SWP_FRAMECHANGED | SWP_NOZORDER | SWP_NOACTIVATE),
       "SetWindowPos failed with %lu\n", GetLastError());
    ok(g_Paints == Paints, "The window was painted %ld times during the frame change\n", g_Paints - Paints);

    GetClientRect(hWnd, &ClientRect);
    ok(ClientRect.right == 600 && ClientRect.bottom == 450, "The client is %ldx%ld\n",
       ClientRect.right, ClientRect.bottom);

    /* No WM_PAINT has been dispatched yet: the region is what the frame change left */
    Update = CreateRectRgn(0, 0, 0, 0);
    Kind = GetUpdateRgn(hWnd, Update, FALSE);
    ok(Kind == SIMPLEREGION || Kind == COMPLEXREGION, "GetUpdateRgn returned %d\n", Kind);
    GetRgnBox(Update, &Box);
    ok(Box.left == 0 && Box.top == 0 && Box.right == 600 && Box.bottom == 450,
       "The update region box is %ld,%ld-%ld,%ld\n", Box.left, Box.top, Box.right, Box.bottom);

    /* The old client is kept at the new client origin; only the strips right of it and below it are new */
    Kept = CreateRectRgn(0, 0, OldSize.x, OldSize.y);
    Expected = CreateRectRgn(0, 0, 600, 450);
    CombineRgn(Expected, Expected, Kept, RGN_DIFF);
    ok(EqualRgn(Update, Expected), "The update region is not the exposed strips right of %ld and below %ld\n",
       OldSize.x, OldSize.y);
    if (!EqualRgn(Update, Expected))
        TraceRegion(Update);
    ok(!PtInRegion(Update, OldSize.x / 2, OldSize.y / 2), "The kept client centre is in the update region\n");
    ok(!PtInRegion(Update, 2, 2), "The kept client corner is in the update region\n");
    ok(PtInRegion(Update, OldSize.x + 2, 2), "The new strip on the right is not in the update region\n");
    ok(PtInRegion(Update, 2, OldSize.y + 2), "The new strip at the bottom is not in the update region\n");
    ok(PtInRegion(Update, 590, 440), "The new corner is not in the update region\n");

    /* The kept content moved with the client: the marks are at the same client positions */
    CheckMarks(hWnd, "after the frame change, before WM_PAINT");

    UpdateWindow(hWnd);
    ok(g_Paints > Paints, "The window was not painted after the frame change\n");
    ok(!GetUpdateRect(hWnd, NULL, FALSE), "The window still has an update region after the repaint\n");
    CheckMarks(hWnd, "after the repaint");
    ok(ClientPixel(hWnd, 590, 440) == RGB(255, 255, 255), "The new corner was not painted\n");

    DeleteObject(Kept);
    DeleteObject(Expected);
    DeleteObject(Update);
    DestroyWindow(hWnd);
    UnregisterClassW(FC_CLASS, GetModuleHandleW(NULL));
}
