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
#define OUTPUT_CHUNK 4096

typedef HRESULT (WINAPI *PCREATE_PSEUDO_CONSOLE)(COORD, HANDLE, HANDLE, DWORD, HPCON *);
typedef void (WINAPI *PCLOSE_PSEUDO_CONSOLE)(HPCON);
typedef void (*OUTPUT_SINK)(const BYTE *Data, DWORD Count, void *Context);
typedef BOOL (*OUTPUT_DONE)(const void *Context);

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

typedef struct
{
    HANDLE Job;
    HANDLE Port;
    PROCESS_INFORMATION Process;
} CHILD;

typedef struct
{
    HANDLE Pipe;
    OVERLAPPED Overlapped;
    BOOL Pending;
    BOOL Ended;
    OUTPUT_SINK Sink;
    void *Context;
    BYTE Buffer[OUTPUT_CHUNK];
} OUTPUT;

typedef struct
{
    char *Text;
    DWORD Size;
    DWORD Length;
    ULONGLONG Dropped;
} CAPTURE;

typedef enum
{
    OutputEnded,
    OutputDone,
    OutputStopped,
    OutputTimedOut,
    OutputFailed
} OUTPUT_RESULT;

static SCREEN Screen;
static CONSOLE_CLOSE ConsoleClose;
static WCHAR Environment[65536];
static BOOL JobsEnded;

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

static void CloseOutput(OUTPUT *Output)
{
    DWORD Count;

    if (Output->Pending)
    {
        CancelIoEx(Output->Pipe, &Output->Overlapped);
        GetOverlappedResult(Output->Pipe, &Output->Overlapped, &Count, TRUE);
        Output->Pending = FALSE;
    }
    if (Output->Pipe && Output->Pipe != INVALID_HANDLE_VALUE)
        CloseHandle(Output->Pipe);
    if (Output->Overlapped.hEvent)
        CloseHandle(Output->Overlapped.hEvent);
    Output->Pipe = NULL;
    Output->Overlapped.hEvent = NULL;
}

static BOOL OpenOutput(OUTPUT *Output, HANDLE *Write, BOOL Inherit, OUTPUT_SINK Sink, void *Context)
{
    static LONG Counter;
    SECURITY_ATTRIBUTES Attributes = { sizeof(Attributes), NULL, Inherit };
    WCHAR Name[64];

    memset(Output, 0, sizeof(*Output));
    Output->Sink = Sink;
    Output->Context = Context;
    *Write = INVALID_HANDLE_VALUE;
    _snwprintf(Name, ARRAYSIZE(Name) - 1, L"\\\\.\\pipe\\appsmoke-claude-%lu-%ld", GetCurrentProcessId(),
               InterlockedIncrement(&Counter));
    Name[ARRAYSIZE(Name) - 1] = 0;

    Output->Overlapped.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    Output->Pipe = CreateNamedPipeW(Name, PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, 1, 0, OUTPUT_CHUNK, 0, NULL);
    if (Output->Overlapped.hEvent && Output->Pipe != INVALID_HANDLE_VALUE)
        *Write = CreateFileW(Name, GENERIC_WRITE, 0, &Attributes, OPEN_EXISTING, 0, NULL);
    if (*Write != INVALID_HANDLE_VALUE &&
        (ConnectNamedPipe(Output->Pipe, &Output->Overlapped) || GetLastError() == ERROR_PIPE_CONNECTED))
        return TRUE;

    ok(FALSE, "Creating the output pipe failed with %lu\n", GetLastError());
    if (*Write != INVALID_HANDLE_VALUE)
        CloseHandle(*Write);
    *Write = INVALID_HANDLE_VALUE;
    CloseOutput(Output);
    return FALSE;
}

static OUTPUT_RESULT ReadOutput(OUTPUT *Output, ULONGLONG Deadline, HANDLE Stop, OUTPUT_DONE Done, const void *Context)
{
    HANDLE Handles[2];
    DWORD Count, Wait;

    Handles[0] = Output->Overlapped.hEvent;
    Handles[1] = Stop;
    for (;;)
    {
        if (Done && Done(Context))
            return OutputDone;
        if (Output->Ended)
            return OutputEnded;
        if (!Output->Pending)
        {
            ResetEvent(Output->Overlapped.hEvent);
            if (ReadFile(Output->Pipe, Output->Buffer, sizeof(Output->Buffer), &Count, &Output->Overlapped))
            {
                Output->Sink(Output->Buffer, Count, Output->Context);
                continue;
            }
            if (GetLastError() == ERROR_BROKEN_PIPE)
            {
                Output->Ended = TRUE;
                continue;
            }
            if (GetLastError() != ERROR_IO_PENDING)
            {
                ok(FALSE, "Reading the output failed with %lu\n", GetLastError());
                return OutputFailed;
            }
            Output->Pending = TRUE;
        }

        Wait = WaitForMultipleObjects(Stop ? 2 : 1, Handles, FALSE, TimeLeft(Deadline));
        if (Wait == WAIT_TIMEOUT)
            return OutputTimedOut;
        if (Stop && Wait == WAIT_OBJECT_0 + 1)
            return OutputStopped;
        if (Wait != WAIT_OBJECT_0)
        {
            ok(FALSE, "Waiting for the output failed with %lu\n", GetLastError());
            return OutputFailed;
        }

        Output->Pending = FALSE;
        if (GetOverlappedResult(Output->Pipe, &Output->Overlapped, &Count, FALSE))
        {
            Output->Sink(Output->Buffer, Count, Output->Context);
        }
        else if (GetLastError() == ERROR_BROKEN_PIPE)
        {
            Output->Ended = TRUE;
        }
        else
        {
            ok(FALSE, "Reading the output failed with %lu\n", GetLastError());
            return OutputFailed;
        }
    }
}

static void CaptureOutput(const BYTE *Data, DWORD Count, void *Context)
{
    CAPTURE *Capture = Context;
    DWORD Keep = min(Count, Capture->Size - 1 - Capture->Length);

    memcpy(Capture->Text + Capture->Length, Data, Keep);
    Capture->Length += Keep;
    Capture->Text[Capture->Length] = 0;
    Capture->Dropped += Count - Keep;
}

static BOOL StartInJob(WCHAR *Command, DWORD Flags, BOOL Inherit, const WCHAR *Directory, STARTUPINFOW *Startup,
                       CHILD *Child)
{
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION Limits;
    JOBOBJECT_ASSOCIATE_COMPLETION_PORT Association;

    memset(Child, 0, sizeof(*Child));
    memset(&Limits, 0, sizeof(Limits));
    Limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    Child->Job = CreateJobObjectW(NULL, NULL);
    Child->Port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
    Association.CompletionKey = Child->Job;
    Association.CompletionPort = Child->Port;
    if (!Child->Job || !Child->Port ||
        !SetInformationJobObject(Child->Job, JobObjectExtendedLimitInformation, &Limits, sizeof(Limits)) ||
        !SetInformationJobObject(Child->Job, JobObjectAssociateCompletionPortInformation, &Association,
                                 sizeof(Association)))
    {
        ok(FALSE, "Creating the job failed with %lu\n", GetLastError());
        goto Fail;
    }
    if (!CreateProcessW(NULL, Command, NULL, NULL, Inherit, Flags | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT,
                        Environment, Directory, Startup, &Child->Process))
    {
        ok(FALSE, "%ls: CreateProcessW failed with %lu\n", Command, GetLastError());
        goto Fail;
    }
    if (!AssignProcessToJobObject(Child->Job, Child->Process.hProcess) ||
        ResumeThread(Child->Process.hThread) == ~0u)
    {
        ok(FALSE, "%ls: starting in the job failed with %lu\n", Command, GetLastError());
        TerminateProcess(Child->Process.hProcess, 1);
        ok(WaitForSingleObject(Child->Process.hProcess, HANG_GUARD_MS) == WAIT_OBJECT_0,
           "%ls: the process outside its job did not end\n", Command);
        CloseHandle(Child->Process.hThread);
        CloseHandle(Child->Process.hProcess);
        goto Fail;
    }
    return TRUE;

Fail:
    if (Child->Job)
        CloseHandle(Child->Job);
    if (Child->Port)
        CloseHandle(Child->Port);
    memset(Child, 0, sizeof(*Child));
    return FALSE;
}

static void EndJob(CHILD *Child)
{
    ULONGLONG Deadline = GetTickCount64() + HANG_GUARD_MS;
    LPOVERLAPPED Overlapped;
    ULONG_PTR Key;
    DWORD Message;
    BOOL Ended = FALSE;

    ok(TerminateJobObject(Child->Job, 1), "TerminateJobObject failed with %lu\n", GetLastError());
    while (!Ended && GetQueuedCompletionStatus(Child->Port, &Message, &Key, &Overlapped, TimeLeft(Deadline)))
        Ended = Key == (ULONG_PTR)Child->Job && Message == JOB_OBJECT_MSG_ACTIVE_PROCESS_ZERO;
    ok(Ended, "The processes of the job did not end\n");
    if (!Ended)
        JobsEnded = FALSE;

    CloseHandle(Child->Process.hThread);
    CloseHandle(Child->Process.hProcess);
    CloseHandle(Child->Job);
    CloseHandle(Child->Port);
    memset(Child, 0, sizeof(*Child));
}

static BOOL RunClaude(const WCHAR *Claude, const WCHAR *Arguments, const WCHAR *Directory, CAPTURE *Capture,
                      DWORD *ExitCode)
{
    SECURITY_ATTRIBUTES Inherit = { sizeof(Inherit), NULL, TRUE };
    WCHAR Command[MAX_PATH + 64];
    ULONGLONG Deadline;
    OUTPUT Output;
    STARTUPINFOW Startup;
    CHILD Child;
    HANDLE Write, Null;
    BOOL Finished = FALSE;

    Capture->Length = 0;
    Capture->Dropped = 0;
    Capture->Text[0] = 0;
    *ExitCode = ~0u;
    _snwprintf(Command, ARRAYSIZE(Command) - 1, L"\"%ls\" %ls", Claude, Arguments);
    Command[ARRAYSIZE(Command) - 1] = 0;

    if (!OpenOutput(&Output, &Write, TRUE, CaptureOutput, Capture))
        return FALSE;
    Null = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &Inherit, OPEN_EXISTING, 0, NULL);
    ok(Null != INVALID_HANDLE_VALUE, "Opening NUL failed with %lu\n", GetLastError());
    if (Null != INVALID_HANDLE_VALUE)
    {
        memset(&Startup, 0, sizeof(Startup));
        Startup.cb = sizeof(Startup);
        Startup.dwFlags = STARTF_USESTDHANDLES;
        Startup.hStdInput = Null;
        Startup.hStdOutput = Write;
        Startup.hStdError = Write;
        if (StartInJob(Command, 0, TRUE, Directory, &Startup, &Child))
        {
            CloseHandle(Write);
            Write = INVALID_HANDLE_VALUE;
            Deadline = GetTickCount64() + HANG_GUARD_MS;
            ReadOutput(&Output, Deadline, Child.Process.hProcess, NULL, NULL);
            if (WaitForSingleObject(Child.Process.hProcess, TimeLeft(Deadline)) == WAIT_OBJECT_0)
                Finished = GetExitCodeProcess(Child.Process.hProcess, ExitCode);
            EndJob(&Child);
            ok(ReadOutput(&Output, GetTickCount64() + HANG_GUARD_MS, NULL, NULL, NULL) == OutputEnded,
               "%ls: the output did not end after the job\n", Arguments);
        }
        CloseHandle(Null);
    }
    if (Write != INVALID_HANDLE_VALUE)
        CloseHandle(Write);
    CloseOutput(&Output);
    if (Capture->Dropped)
        trace("%ls: %I64u bytes of output were not kept\n", Arguments, Capture->Dropped);
    return Finished;
}

static void CheckRun(const WCHAR *Claude, const WCHAR *Arguments, const WCHAR *Directory, DWORD ExpectedCode,
                     const char *ExpectedText)
{
    static char Text[32768];
    CAPTURE Capture = { Text, sizeof(Text), 0, 0 };
    DWORD ExitCode;

    ok(RunClaude(Claude, Arguments, Directory, &Capture, &ExitCode), "%ls did not finish\n", Arguments);
    ok(ExitCode == ExpectedCode, "%ls: exit code %#lx, expected %#lx\n", Arguments, ExitCode, ExpectedCode);
    ok(strstr(Text, ExpectedText) != NULL, "%ls: no '%s' in '%.300s'\n", Arguments, ExpectedText, Text);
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

static void AddScreenBytes(const BYTE *Data, DWORD Count, void *Context)
{
    DWORD Index;

    for (Index = 0; Index < Count; Index++)
        AddScreenByte(Data[Index]);
    Screen.Text[Screen.Length] = 0;
}

static BOOL ScreenHas(const void *Text)
{
    return strstr(Screen.Text, Text) != NULL;
}

static DWORD WINAPI CloseConsole(void *Context)
{
    CONSOLE_CLOSE *Request = Context;

    Request->Close(Request->Console);
    return 0;
}

static BOOL WaitForScreen(OUTPUT *Output, HANDLE Process, const char *Text)
{
    ReadOutput(Output, GetTickCount64() + HANG_GUARD_MS, Process, ScreenHas, Text);
    return ScreenHas(Text);
}

static void CheckScreen(BOOL Found, const char *Text)
{
    ok(Found, "No '%s' on the screen, last text '%s'\n", Text,
       Screen.Text + (Screen.Length > 300 ? Screen.Length - 300 : 0));
}

static void RunInteractive(const WCHAR *Claude, const WCHAR *Directory, HANDLE *Input, OUTPUT *Output)
{
    STARTUPINFOEXW Startup;
    WCHAR Command[MAX_PATH + 3];
    ULONGLONG Deadline;
    CHILD Child;
    HANDLE Closer;
    SIZE_T Size = 0;
    DWORD Written;
    BOOL Started = FALSE, Welcome = FALSE, Closed = FALSE, Drained;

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
            Started = StartInJob(Command, EXTENDED_STARTUPINFO_PRESENT, FALSE, Directory, &Startup.StartupInfo, &Child);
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

    if (Started)
        Welcome = WaitForScreen(Output, Child.Process.hProcess, "Choosethetextstyle");
    if (Welcome)
    {
        ok(WriteFile(*Input, "\r", 1, &Written, NULL), "WriteFile failed with %lu\n", GetLastError());
        CheckScreen(WaitForScreen(Output, Child.Process.hProcess, "Selectloginmethod"), "Selectloginmethod");
    }

    Deadline = GetTickCount64() + HANG_GUARD_MS;
    Closer = CreateThread(NULL, 0, CloseConsole, &ConsoleClose, 0, NULL);
    ok(Closer != NULL, "Creating the closing thread failed with %lu\n", GetLastError());
    Drained = Closer && ReadOutput(Output, Deadline, NULL, NULL, NULL) == OutputEnded;
    ok(Drained, "The pseudo console output did not end\n");
    if (Started)
    {
        ok(Closer && WaitForSingleObject(Child.Process.hProcess, TimeLeft(Deadline)) == WAIT_OBJECT_0,
           "Closing the pseudo console did not end the process\n");
        EndJob(&Child);
    }
    if (Closer)
    {
        Closed = WaitForSingleObject(Closer, TimeLeft(Deadline)) == WAIT_OBJECT_0;
        if (!Closed)
        {
            CloseOutput(Output);
            CloseHandle(*Input);
            *Input = NULL;
            Closed = WaitForSingleObject(Closer, HANG_GUARD_MS) == WAIT_OBJECT_0;
        }
        ok(Closed, "ClosePseudoConsole did not return\n");
        CloseHandle(Closer);
    }

    if (Started && !Welcome)
    {
        BOOL Offline = ScreenHas("UnabletoconnecttoAnthropicservices");

        CheckScreen(Offline, "Choosethetextstyle");
        if (Offline)
            skip("Claude Code has no connection, so it does not show its login menu\n");
    }
}

static void CheckInteractive(const WCHAR *Claude, const WCHAR *Directory)
{
    HMODULE Kernel32 = GetModuleHandleW(L"kernel32.dll");
    HANDLE InputRead = NULL, InputWrite = NULL, OutputWrite;
    PCREATE_PSEUDO_CONSOLE Create;
    COORD Size = { 120, 40 };
    HRESULT Result = E_FAIL;
    OUTPUT Output;

    Create = (PCREATE_PSEUDO_CONSOLE)(PVOID)GetProcAddress(Kernel32, "CreatePseudoConsole");
    ConsoleClose.Close = (PCLOSE_PSEUDO_CONSOLE)(PVOID)GetProcAddress(Kernel32, "ClosePseudoConsole");
    ok(Create && ConsoleClose.Close, "The pseudo console functions are missing\n");
    if (!Create || !ConsoleClose.Close)
        return;

    memset(&Screen, 0, sizeof(Screen));
    if (!OpenOutput(&Output, &OutputWrite, FALSE, AddScreenBytes, NULL))
        return;
    if (CreatePipe(&InputRead, &InputWrite, NULL, 0))
    {
        Result = Create(Size, InputRead, OutputWrite, 0, &ConsoleClose.Console);
        ok(Result == S_OK, "CreatePseudoConsole returned %#lx\n", Result);
        CloseHandle(InputRead);
    }
    else
    {
        ok(FALSE, "CreatePipe failed with %lu\n", GetLastError());
    }
    CloseHandle(OutputWrite);

    if (Result == S_OK)
        RunInteractive(Claude, Directory, &InputWrite, &Output);
    if (InputWrite)
        CloseHandle(InputWrite);
    CloseOutput(&Output);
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

    JobsEnded = TRUE;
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

    if (!JobsEnded)
    {
        ok(FALSE, "%ls was kept because the processes of a job did not end\n", Directory);
        return;
    }

    memset(&Delete, 0, sizeof(Delete));
    Delete.wFunc = FO_DELETE;
    Delete.pFrom = Directory;
    Delete.fFlags = FOF_NO_UI;
    Result = SHFileOperationW(&Delete);
    ok(!Result && GetFileAttributesW(Directory) == INVALID_FILE_ATTRIBUTES, "Deleting %ls returned %#x\n", Directory,
       Result);
}
