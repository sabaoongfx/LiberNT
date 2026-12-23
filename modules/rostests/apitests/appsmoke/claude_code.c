/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Runs the Claude Code executable named by APPSMOKE_CLAUDE without an account and in a pseudo console
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "appsmoke.h"
#include <wincon.h>
#include <shellapi.h>

#define HANG_GUARD_MS 120000

typedef HRESULT (WINAPI *PCREATE_PSEUDO_CONSOLE)(COORD, HANDLE, HANDLE, DWORD, HPCON *);
typedef void (WINAPI *PCLOSE_PSEUDO_CONSOLE)(HPCON);

typedef enum
{
    ScreenText,
    ScreenEscape,
    ScreenIntermediate,
    ScreenControl,
    ScreenString,
    ScreenStringEscape
} SCREEN_STATE;

typedef struct
{
    HANDLE Pipe;
    HANDLE Changed;
    CRITICAL_SECTION Lock;
    SCREEN_STATE State;
    DWORD Length;
    char Text[65536];
} SCREEN;

static SCREEN Screen;

static BOOL RunClaude(const WCHAR *Claude, const WCHAR *Arguments, const WCHAR *Directory,
                      char *Output, DWORD Size, DWORD *ExitCode)
{
    SECURITY_ATTRIBUTES Inherit = { sizeof(Inherit), NULL, TRUE };
    WCHAR Command[MAX_PATH + 64], Path[MAX_PATH];
    PROCESS_INFORMATION Process;
    STARTUPINFOW Startup;
    HANDLE File, Null;
    DWORD Count = 0;
    BOOL Finished = FALSE;

    Output[0] = 0;
    *ExitCode = ~0u;
    _snwprintf(Command, ARRAYSIZE(Command) - 1, L"\"%ls\" %ls", Claude, Arguments);
    Command[ARRAYSIZE(Command) - 1] = 0;
    _snwprintf(Path, ARRAYSIZE(Path) - 1, L"%ls\\output.txt", Directory);
    Path[ARRAYSIZE(Path) - 1] = 0;

    File = CreateFileW(Path, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &Inherit,
                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    Null = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &Inherit, OPEN_EXISTING, 0, NULL);
    ok(File != INVALID_HANDLE_VALUE && Null != INVALID_HANDLE_VALUE, "Opening the output failed with %lu\n",
       GetLastError());
    if (File != INVALID_HANDLE_VALUE && Null != INVALID_HANDLE_VALUE)
    {
        memset(&Startup, 0, sizeof(Startup));
        Startup.cb = sizeof(Startup);
        Startup.dwFlags = STARTF_USESTDHANDLES;
        Startup.hStdInput = Null;
        Startup.hStdOutput = File;
        Startup.hStdError = File;
        if (CreateProcessW(NULL, Command, NULL, NULL, TRUE, 0, NULL, Directory, &Startup, &Process))
        {
            if (WaitForSingleObject(Process.hProcess, INFINITE) == WAIT_OBJECT_0)
                Finished = GetExitCodeProcess(Process.hProcess, ExitCode);
            CloseHandle(Process.hThread);
            CloseHandle(Process.hProcess);
            SetFilePointer(File, 0, NULL, FILE_BEGIN);
            if (!ReadFile(File, Output, Size - 1, &Count, NULL))
                Count = 0;
            Output[Count] = 0;
        }
        else
        {
            ok(FALSE, "%ls: CreateProcessW failed with %lu\n", Arguments, GetLastError());
        }
    }
    if (File != INVALID_HANDLE_VALUE)
        CloseHandle(File);
    if (Null != INVALID_HANDLE_VALUE)
        CloseHandle(Null);
    return Finished;
}

static void CheckRun(const WCHAR *Claude, const WCHAR *Arguments, const WCHAR *Directory, DWORD ExpectedCode,
                     const char *ExpectedText)
{
    static char Output[32768];
    DWORD ExitCode;

    ok(RunClaude(Claude, Arguments, Directory, Output, sizeof(Output), &ExitCode), "%ls did not finish\n", Arguments);
    ok(ExitCode == ExpectedCode, "%ls: exit code %#lx, expected %#lx\n", Arguments, ExitCode, ExpectedCode);
    ok(strstr(Output, ExpectedText) != NULL, "%ls: no '%s' in '%.300s'\n", Arguments, ExpectedText, Output);
}

static void AddScreenByte(BYTE Byte)
{
    switch (Screen.State)
    {
        case ScreenText:
            if (Byte == 0x1b)
                Screen.State = ScreenEscape;
            else if (Byte > ' ' && Byte < 0x7f && Screen.Length < sizeof(Screen.Text) - 1)
                Screen.Text[Screen.Length++] = (char)Byte;
            break;
        case ScreenEscape:
        case ScreenIntermediate:
            if (Screen.State == ScreenEscape && Byte == '[')
                Screen.State = ScreenControl;
            else if (Screen.State == ScreenEscape && (Byte == ']' || Byte == 'P' || Byte == '_'))
                Screen.State = ScreenString;
            else if (Byte >= 0x20 && Byte <= 0x2f)
                Screen.State = ScreenIntermediate;
            else
                Screen.State = ScreenText;
            break;
        case ScreenControl:
            if (Byte >= 0x40 && Byte <= 0x7e)
                Screen.State = ScreenText;
            break;
        case ScreenString:
            if (Byte == 0x07)
                Screen.State = ScreenText;
            else if (Byte == 0x1b)
                Screen.State = ScreenStringEscape;
            break;
        case ScreenStringEscape:
            Screen.State = ScreenText;
            break;
    }
}

static DWORD WINAPI ReadScreen(void *Context)
{
    BYTE Buffer[4096];
    DWORD Count, Index;

    while (ReadFile(Screen.Pipe, Buffer, sizeof(Buffer), &Count, NULL))
    {
        EnterCriticalSection(&Screen.Lock);
        for (Index = 0; Index < Count; Index++)
            AddScreenByte(Buffer[Index]);
        Screen.Text[Screen.Length] = 0;
        LeaveCriticalSection(&Screen.Lock);
        SetEvent(Screen.Changed);
    }
    return 0;
}

static BOOL WaitForScreen(HANDLE Process, const char *Text)
{
    HANDLE Handles[2] = { Screen.Changed, Process };
    DWORD Wait;
    BOOL Found;

    do
    {
        Wait = WaitForMultipleObjects(ARRAYSIZE(Handles), Handles, FALSE, HANG_GUARD_MS);
        EnterCriticalSection(&Screen.Lock);
        Found = strstr(Screen.Text, Text) != NULL;
        LeaveCriticalSection(&Screen.Lock);
    } while (!Found && Wait == WAIT_OBJECT_0);

    EnterCriticalSection(&Screen.Lock);
    ok(Found, "No '%s' on the screen, wait %lu, last text '%s'\n", Text, Wait,
       Screen.Text + (Screen.Length > 300 ? Screen.Length - 300 : 0));
    LeaveCriticalSection(&Screen.Lock);
    return Found;
}

static void RunInteractive(const WCHAR *Claude, const WCHAR *Directory, HPCON Console, HANDLE Input,
                           PCLOSE_PSEUDO_CONSOLE Close)
{
    PROCESS_INFORMATION Process;
    STARTUPINFOEXW Startup;
    WCHAR Command[MAX_PATH + 3];
    SIZE_T Size = 0;
    DWORD Written;
    BOOL Started = FALSE;

    memset(&Startup, 0, sizeof(Startup));
    Startup.StartupInfo.cb = sizeof(Startup);
    Startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    _snwprintf(Command, ARRAYSIZE(Command) - 1, L"\"%ls\"", Claude);
    Command[ARRAYSIZE(Command) - 1] = 0;

    InitializeProcThreadAttributeList(NULL, 1, 0, &Size);
    Startup.lpAttributeList = HeapAlloc(GetProcessHeap(), 0, Size);
    if (Startup.lpAttributeList && InitializeProcThreadAttributeList(Startup.lpAttributeList, 1, 0, &Size))
    {
        if (UpdateProcThreadAttribute(Startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, Console,
                                      sizeof(Console), NULL, NULL))
            Started = CreateProcessW(NULL, Command, NULL, NULL, FALSE, EXTENDED_STARTUPINFO_PRESENT, NULL,
                                     Directory, &Startup.StartupInfo, &Process);
        ok(Started, "Starting in the pseudo console failed with %lu\n", GetLastError());
        DeleteProcThreadAttributeList(Startup.lpAttributeList);
    }
    else
    {
        ok(FALSE, "The attribute list failed with %lu\n", GetLastError());
    }
    if (Startup.lpAttributeList)
        HeapFree(GetProcessHeap(), 0, Startup.lpAttributeList);

    if (Started && WaitForScreen(Process.hProcess, "Choosethetextstyle"))
    {
        ok(WriteFile(Input, "\r", 1, &Written, NULL), "WriteFile failed with %lu\n", GetLastError());
        WaitForScreen(Process.hProcess, "Selectloginmethod");
    }

    Close(Console);
    if (Started)
    {
        if (WaitForSingleObject(Process.hProcess, HANG_GUARD_MS) != WAIT_OBJECT_0)
        {
            ok(FALSE, "Closing the pseudo console did not end the process\n");
            TerminateProcess(Process.hProcess, 1);
        }
        CloseHandle(Process.hThread);
        CloseHandle(Process.hProcess);
    }
}

static void CheckInteractive(const WCHAR *Claude, const WCHAR *Directory)
{
    HMODULE Kernel32 = GetModuleHandleW(L"kernel32.dll");
    HANDLE InputRead = NULL, InputWrite = NULL, OutputWrite = NULL, Reader = NULL;
    PCREATE_PSEUDO_CONSOLE Create;
    PCLOSE_PSEUDO_CONSOLE Close;
    COORD Size = { 120, 40 };
    HRESULT Result = E_FAIL;
    HPCON Console;

    Create = (PCREATE_PSEUDO_CONSOLE)(PVOID)GetProcAddress(Kernel32, "CreatePseudoConsole");
    Close = (PCLOSE_PSEUDO_CONSOLE)(PVOID)GetProcAddress(Kernel32, "ClosePseudoConsole");
    ok(Create && Close, "The pseudo console functions are missing\n");
    if (!Create || !Close)
        return;

    InitializeCriticalSection(&Screen.Lock);
    Screen.Changed = CreateEventW(NULL, FALSE, FALSE, NULL);
    ok(Screen.Changed != NULL, "CreateEventW failed with %lu\n", GetLastError());
    if (Screen.Changed && CreatePipe(&InputRead, &InputWrite, NULL, 0) &&
        CreatePipe(&Screen.Pipe, &OutputWrite, NULL, 0))
        Reader = CreateThread(NULL, 0, ReadScreen, NULL, 0, NULL);
    ok(Reader != NULL, "Creating the pipes and their reader failed with %lu\n", GetLastError());
    if (Reader)
    {
        Result = Create(Size, InputRead, OutputWrite, 0, &Console);
        ok(Result == S_OK, "CreatePseudoConsole returned %#lx\n", Result);
    }
    if (InputRead)
        CloseHandle(InputRead);
    if (OutputWrite)
        CloseHandle(OutputWrite);
    if (Result == S_OK)
        RunInteractive(Claude, Directory, Console, InputWrite, Close);
    if (Reader)
    {
        WaitForSingleObject(Reader, INFINITE);
        CloseHandle(Reader);
    }
    if (InputWrite)
        CloseHandle(InputWrite);
    if (Screen.Pipe)
        CloseHandle(Screen.Pipe);
    if (Screen.Changed)
        CloseHandle(Screen.Changed);
    DeleteCriticalSection(&Screen.Lock);
}

START_TEST(claude_code)
{
    static const WCHAR *const Credentials[] =
    {
        L"ANTHROPIC_API_KEY",
        L"ANTHROPIC_AUTH_TOKEN",
        L"ANTHROPIC_BASE_URL",
        L"CLAUDE_CODE_OAUTH_TOKEN",
        L"CLAUDE_CODE_USE_BEDROCK",
        L"CLAUDE_CODE_USE_FOUNDRY",
        L"CLAUDE_CODE_USE_VERTEX",
    };
    WCHAR Claude[MAX_PATH], Temp[MAX_PATH], Directory[MAX_PATH + 1];
    SHFILEOPSTRUCTW Delete;
    DWORD Length;
    UINT Index;

    Length = GetEnvironmentVariableW(L"APPSMOKE_CLAUDE", Claude, ARRAYSIZE(Claude));
    if (!Length || Length >= ARRAYSIZE(Claude))
    {
        skip("APPSMOKE_CLAUDE does not name claude.exe\n");
        return;
    }

    Length = GetTempPathW(ARRAYSIZE(Temp), Temp);
    ok(Length && Length < ARRAYSIZE(Temp), "GetTempPathW returned %lu\n", Length);
    memset(Directory, 0, sizeof(Directory));
    _snwprintf(Directory, MAX_PATH - 1, L"%lsapsmkcc%lu", Temp, GetCurrentProcessId());
    if (!CreateDirectoryW(Directory, NULL))
    {
        ok(FALSE, "CreateDirectoryW failed with %lu\n", GetLastError());
        return;
    }

    for (Index = 0; Index < ARRAYSIZE(Credentials); Index++)
        SetEnvironmentVariableW(Credentials[Index], NULL);
    SetEnvironmentVariableW(L"CLAUDE_CONFIG_DIR", Directory);
    SetEnvironmentVariableW(L"DISABLE_AUTOUPDATER", L"1");

    CheckRun(Claude, L"--version", Directory, 0, "(Claude Code)");
    CheckRun(Claude, L"--help", Directory, 0, "Usage: claude");
    CheckRun(Claude, L"doctor", Directory, 0, "Search: OK");
    CheckRun(Claude, L"-p hello", Directory, 1, "Not logged in");
    CheckInteractive(Claude, Directory);

    memset(&Delete, 0, sizeof(Delete));
    Delete.wFunc = FO_DELETE;
    Delete.pFrom = Directory;
    Delete.fFlags = FOF_NO_UI;
    SHFileOperationW(&Delete);
}
