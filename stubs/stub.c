#include <windows.h>
#include <stdio.h>

int wmain(int argc, wchar_t **argv)
{
    WCHAR Self[MAX_PATH], Command[MAX_PATH + 16];
    STARTUPINFOW Startup = { sizeof(Startup) };
    PROCESS_INFORMATION Process;

    if (argc < 2 || wcscmp(argv[1], L"child"))
    {
        GetModuleFileNameW(NULL, Self, MAX_PATH);
        swprintf(Command, MAX_PATH + 16, L"\"%ls\" child", Self);
        if (CreateProcessW(NULL, Command, NULL, NULL, TRUE, 0, NULL, NULL, &Startup, &Process))
        {
            CloseHandle(Process.hThread);
            CloseHandle(Process.hProcess);
        }
    }
#ifdef PRINT
    for (;;)
        fputs("0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuvwxyz\n", stdout);
#else
    Sleep(INFINITE);
#endif
    return 0;
}
