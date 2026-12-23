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

typedef struct
{
    PCLOSE_PSEUDO_CONSOLE Close;
    HPCON Console;
} CONSOLE_CLOSE;

typedef enum
{
    ValueInherited,
    ValueDirectory,
    ValueOne
} VALUE_SOURCE;

static SCREEN Screen;
static CONSOLE_CLOSE ConsoleClose;
static WCHAR Environment[65536];

static BOOL BuildEnvironment(const WCHAR *Directory)
{
    static const struct
    {
        const WCHAR *Name;
        VALUE_SOURCE Source;
    } Variables[] =
    {
        { L"APPDATA", ValueDirectory },
        { L"CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC", ValueOne },
        { L"CLAUDE_CODE_GIT_BASH_PATH", ValueInherited },
        { L"CLAUDE_CONFIG_DIR", ValueDirectory },
        { L"ComSpec", ValueInherited },
        { L"DISABLE_AUTOUPDATER", ValueOne },
        { L"HOME", ValueDirectory },
        { L"LOCALAPPDATA", ValueDirectory },
        { L"NUMBER_OF_PROCESSORS", ValueInherited },
        { L"OS", ValueInherited },
        { L"Path", ValueInherited },
        { L"PATHEXT", ValueInherited },
        { L"PROCESSOR_ARCHITECTURE", ValueInherited },
        { L"ProgramData", ValueInherited },
        { L"ProgramFiles", ValueInherited },
        { L"ProgramFiles(x86)", ValueInherited },
        { L"SystemDrive", ValueInherited },
        { L"SystemRoot", ValueInherited },
        { L"TEMP", ValueDirectory },
        { L"TMP", ValueDirectory },
        { L"USERPROFILE", ValueDirectory },
        { L"windir", ValueInherited },
    };
    DWORD Used = 0, Left, Name, Length;
    const WCHAR *Value;
    UINT Index;

    for (Index = 0; Index < ARRAYSIZE(Variables); Index++)
    {
        Left = ARRAYSIZE(Environment) - 1 - Used;
        Name = lstrlenW(Variables[Index].Name) + 1;
        if (Name >= Left)
            return FALSE;
        if (Variables[Index].Source == ValueInherited)
        {
            SetLastError(ERROR_SUCCESS);
            Length = GetEnvironmentVariableW(Variables[Index].Name, Environment + Used + Name, Left - Name);
            if (!Length && GetLastError() == ERROR_ENVVAR_NOT_FOUND)
                continue;
            if ((!Length && GetLastError() != ERROR_SUCCESS) || Length >= Left - Name)
                return FALSE;
        }
        else
        {
            Value = Variables[Index].Source == ValueDirectory ? Directory : L"1";
            Length = lstrlenW(Value);
            if (Length >= Left - Name)
                return FALSE;
            memcpy(Environment + Used + Name, Value, (Length + 1) * sizeof(WCHAR));
        }
        memcpy(Environment + Used, Variables[Index].Name, (Name - 1) * sizeof(WCHAR));
        Environment[Used + Name - 1] = L'=';
        Used += Name + Length + 1;
    }
    Environment[Used] = 0;
    return TRUE;
}

static DWORD TimeLeft(ULONGLONG Deadline)
{
    ULONGLONG Now = GetTickCount64();

    return Now < Deadline ? (DWORD)(Deadline - Now) : 0;
}

static HANDLE StartInJob(WCHAR *Command, DWORD Flags, BOOL Inherit, const WCHAR *Directory, STARTUPINFOW *Startup,
                         PROCESS_INFORMATION *Process)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION Limits;
    HANDLE Job;

    memset(&Limits, 0, sizeof(Limits));
    Limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    Job = CreateJobObjectW(NULL, NULL);
    if (!Job || !SetInformationJobObject(Job, JobObjectExtendedLimitInformation, &Limits, sizeof(Limits)))
    {
        ok(FALSE, "Creating the job failed with %lu\n", GetLastError());
        if (Job)
            CloseHandle(Job);
        return NULL;
    }
    if (!CreateProcessW(NULL, Command, NULL, NULL, Inherit, Flags | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
                        Environment, Directory, Startup, Process))
    {
        ok(FALSE, "%ls: CreateProcessW failed with %lu\n", Command, GetLastError());
        CloseHandle(Job);
        return NULL;
    }
    if (!AssignProcessToJobObject(Job, Process->hProcess) || ResumeThread(Process->hThread) == ~0u)
    {
        ok(FALSE, "%ls: starting in the job failed with %lu\n", Command, GetLastError());
        TerminateProcess(Process->hProcess, 1);
        CloseHandle(Process->hThread);
        CloseHandle(Process->hProcess);
        CloseHandle(Job);
        return NULL;
    }
    return Job;
}

static void EndJob(HANDLE Job, PROCESS_INFORMATION *Process)
{
    ok(TerminateJobObject(Job, 1), "TerminateJobObject failed with %lu\n", GetLastError());
    ok(WaitForSingleObject(Process->hProcess, HANG_GUARD_MS) == WAIT_OBJECT_0, "The process survived its job\n");
    CloseHandle(Process->hThread);
    CloseHandle(Process->hProcess);
    CloseHandle(Job);
}

static BOOL RunClaude(const WCHAR *Claude, const WCHAR *Arguments, const WCHAR *Directory,
                      char *Output, DWORD Size, DWORD *ExitCode)
{
    SECURITY_ATTRIBUTES Inherit = { sizeof(Inherit), NULL, TRUE };
    WCHAR Command[MAX_PATH + 64], Path[MAX_PATH];
    PROCESS_INFORMATION Process;
    STARTUPINFOW Startup;
    HANDLE File, Null, Job;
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
        Job = StartInJob(Command, 0, TRUE, Directory, &Startup, &Process);
        if (Job)
        {
            if (WaitForSingleObject(Process.hProcess, HANG_GUARD_MS) == WAIT_OBJECT_0)
                Finished = GetExitCodeProcess(Process.hProcess, ExitCode);
            EndJob(Job, &Process);
            SetFilePointer(File, 0, NULL, FILE_BEGIN);
            if (!ReadFile(File, Output, Size - 1, &Count, NULL))
                Count = 0;
            Output[Count] = 0;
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

static DWORD WINAPI CloseConsole(void *Context)
{
    CONSOLE_CLOSE *Request = Context;

    Request->Close(Request->Console);
    return 0;
}

static BOOL WaitForScreen(HANDLE Process, const char *Text)
{
    HANDLE Handles[2] = { Screen.Changed, Process };
    ULONGLONG Deadline = GetTickCount64() + HANG_GUARD_MS;
    DWORD Wait;
    BOOL Found;

    do
    {
        Wait = WaitForMultipleObjects(ARRAYSIZE(Handles), Handles, FALSE, TimeLeft(Deadline));
        EnterCriticalSection(&Screen.Lock);
        Found = strstr(Screen.Text, Text) != NULL;
        LeaveCriticalSection(&Screen.Lock);
    } while (!Found && Wait == WAIT_OBJECT_0 && TimeLeft(Deadline));

    return Found;
}

static void CheckScreen(BOOL Found, const char *Text)
{
    EnterCriticalSection(&Screen.Lock);
    ok(Found, "No '%s' on the screen, last text '%s'\n", Text,
       Screen.Text + (Screen.Length > 300 ? Screen.Length - 300 : 0));
    LeaveCriticalSection(&Screen.Lock);
}

static BOOL RunInteractive(const WCHAR *Claude, const WCHAR *Directory, HANDLE Input, HANDLE Reader)
{
    PROCESS_INFORMATION Process;
    STARTUPINFOEXW Startup;
    WCHAR Command[MAX_PATH + 3];
    HANDLE Job = NULL, Closer;
    ULONGLONG Deadline;
    SIZE_T Size = 0;
    DWORD Written;
    BOOL Closed = FALSE, Welcome = FALSE, Offline, Drained;

    memset(&Startup, 0, sizeof(Startup));
    Startup.StartupInfo.cb = sizeof(Startup);
    Startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    _snwprintf(Command, ARRAYSIZE(Command) - 1, L"\"%ls\"", Claude);
    Command[ARRAYSIZE(Command) - 1] = 0;

    InitializeProcThreadAttributeList(NULL, 1, 0, &Size);
    Startup.lpAttributeList = HeapAlloc(GetProcessHeap(), 0, Size);
    if (Startup.lpAttributeList && InitializeProcThreadAttributeList(Startup.lpAttributeList, 1, 0, &Size))
    {
        if (UpdateProcThreadAttribute(Startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
                                      ConsoleClose.Console, sizeof(ConsoleClose.Console), NULL, NULL))
            Job = StartInJob(Command, EXTENDED_STARTUPINFO_PRESENT, FALSE, Directory, &Startup.StartupInfo, &Process);
        else
            ok(FALSE, "UpdateProcThreadAttribute failed with %lu\n", GetLastError());
        DeleteProcThreadAttributeList(Startup.lpAttributeList);
    }
    else
    {
        ok(FALSE, "The attribute list failed with %lu\n", GetLastError());
    }
    if (Startup.lpAttributeList)
        HeapFree(GetProcessHeap(), 0, Startup.lpAttributeList);

    if (Job)
        Welcome = WaitForScreen(Process.hProcess, "Choosethetextstyle");
    if (Welcome)
    {
        ok(WriteFile(Input, "\r", 1, &Written, NULL), "WriteFile failed with %lu\n", GetLastError());
        CheckScreen(WaitForScreen(Process.hProcess, "Selectloginmethod"), "Selectloginmethod");
    }

    Deadline = GetTickCount64() + HANG_GUARD_MS;
    Closer = CreateThread(NULL, 0, CloseConsole, &ConsoleClose, 0, NULL);
    ok(Closer != NULL, "Creating the closing thread failed with %lu\n", GetLastError());
    if (Job)
    {
        ok(Closer && WaitForSingleObject(Process.hProcess, TimeLeft(Deadline)) == WAIT_OBJECT_0,
           "Closing the pseudo console did not end the process\n");
        EndJob(Job, &Process);
    }
    if (Closer)
    {
        Closed = WaitForSingleObject(Closer, TimeLeft(Deadline)) == WAIT_OBJECT_0;
        ok(Closed, "ClosePseudoConsole did not return\n");
        CloseHandle(Closer);
    }

    Drained = WaitForSingleObject(Reader, TimeLeft(Deadline)) == WAIT_OBJECT_0;
    ok(Drained, "The pseudo console output did not end\n");
    if (!Drained)
    {
        CancelSynchronousIo(Reader);
        Drained = WaitForSingleObject(Reader, HANG_GUARD_MS) == WAIT_OBJECT_0;
    }
    if (Job && !Welcome)
    {
        EnterCriticalSection(&Screen.Lock);
        Offline = strstr(Screen.Text, "UnabletoconnecttoAnthropicservices") != NULL;
        LeaveCriticalSection(&Screen.Lock);
        CheckScreen(Offline, "Choosethetextstyle");
        if (Offline)
            skip("Claude Code has no connection, so it does not show its login menu\n");
    }
    return Closed && Drained;
}

static void CheckInteractive(const WCHAR *Claude, const WCHAR *Directory)
{
    HMODULE Kernel32 = GetModuleHandleW(L"kernel32.dll");
    HANDLE InputRead = NULL, InputWrite = NULL, OutputWrite = NULL, Reader = NULL;
    PCREATE_PSEUDO_CONSOLE Create;
    COORD Size = { 120, 40 };
    HRESULT Result = E_FAIL;
    BOOL Ended = TRUE;

    Create = (PCREATE_PSEUDO_CONSOLE)(PVOID)GetProcAddress(Kernel32, "CreatePseudoConsole");
    ConsoleClose.Close = (PCLOSE_PSEUDO_CONSOLE)(PVOID)GetProcAddress(Kernel32, "ClosePseudoConsole");
    ok(Create && ConsoleClose.Close, "The pseudo console functions are missing\n");
    if (!Create || !ConsoleClose.Close)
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
        Result = Create(Size, InputRead, OutputWrite, 0, &ConsoleClose.Console);
        ok(Result == S_OK, "CreatePseudoConsole returned %#lx\n", Result);
    }
    if (InputRead)
        CloseHandle(InputRead);
    if (OutputWrite)
        CloseHandle(OutputWrite);
    if (Result == S_OK)
        Ended = RunInteractive(Claude, Directory, InputWrite, Reader);
    else if (Reader)
        Ended = WaitForSingleObject(Reader, HANG_GUARD_MS) == WAIT_OBJECT_0;
    if (Reader)
        CloseHandle(Reader);
    if (!Ended)
        return;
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
    WCHAR Claude[MAX_PATH], Temp[MAX_PATH], Directory[MAX_PATH + 1];
    SHFILEOPSTRUCTW Delete;
    DWORD Length;
    int Result;

    Length = GetEnvironmentVariableW(L"APPSMOKE_CLAUDE", Claude, ARRAYSIZE(Claude));
    if (!Length || Length >= ARRAYSIZE(Claude))
    {
        skip("APPSMOKE_CLAUDE does not name claude.exe\n");
        return;
    }

    Length = GetTempPathW(ARRAYSIZE(Temp), Temp);
    if (!Length || Length >= ARRAYSIZE(Temp))
    {
        ok(FALSE, "GetTempPathW returned %lu\n", Length);
        return;
    }
    memset(Directory, 0, sizeof(Directory));
    if (_snwprintf(Directory, MAX_PATH - 1, L"%lsapsmkcc%lu", Temp, GetCurrentProcessId()) < 0)
    {
        ok(FALSE, "The temporary path is too long\n");
        return;
    }
    if (!CreateDirectoryW(Directory, NULL))
    {
        ok(FALSE, "CreateDirectoryW failed with %lu\n", GetLastError());
        return;
    }

    if (BuildEnvironment(Directory))
    {
        CheckRun(Claude, L"--version", Directory, 0, "(Claude Code)");
        CheckRun(Claude, L"--help", Directory, 0, "Usage: claude");
        CheckRun(Claude, L"doctor", Directory, 0, "Search: OK");
        CheckRun(Claude, L"-p hello", Directory, 1, "Not logged in");
        CheckInteractive(Claude, Directory);
    }
    else
    {
        ok(FALSE, "Building the environment failed with %lu\n", GetLastError());
    }

    memset(&Delete, 0, sizeof(Delete));
    Delete.wFunc = FO_DELETE;
    Delete.pFrom = Directory;
    Delete.fFlags = FOF_NO_UI;
    Result = SHFileOperationW(&Delete);
    ok(!Result && GetFileAttributesW(Directory) == INVALID_FILE_ATTRIBUTES, "Deleting %ls returned %#x\n", Directory,
       Result);
}
