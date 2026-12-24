/*
 * PROJECT:     LiberNT API tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Test that the DOS path conversions return with the PEB lock released
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#include "precomp.h"

#define MISSING_NAME L"RtlDosPathNameToNtPathName_U_PebLock.missing"
#define MAX_LEAKED_ACQUISITIONS 16

typedef struct _PEBLOCK_NAME
{
    PCWSTR Name;
    BOOLEAN Valid;
    BOOLEAN FindsDirectory[2];
    DWORD FindError[2];
} PEBLOCK_NAME;

static const PEBLOCK_NAME Names[] =
{
    { L".",                   TRUE,  { TRUE,  FALSE }, { ERROR_SUCCESS,        ERROR_FILE_NOT_FOUND } },
    { L".\\",                 TRUE,  { FALSE, FALSE }, { ERROR_FILE_NOT_FOUND, ERROR_FILE_NOT_FOUND } },
    { MISSING_NAME,           TRUE,  { FALSE, FALSE }, { ERROR_FILE_NOT_FOUND, ERROR_FILE_NOT_FOUND } },
    { L".\\" MISSING_NAME,    TRUE,  { FALSE, FALSE }, { ERROR_FILE_NOT_FOUND, ERROR_FILE_NOT_FOUND } },
    { L"..",                  TRUE,  { FALSE, FALSE }, { ERROR_FILE_NOT_FOUND, ERROR_FILE_NOT_FOUND } },
    { L"\\",                  TRUE,  { FALSE, FALSE }, { ERROR_FILE_NOT_FOUND, ERROR_FILE_NOT_FOUND } },
    { L"",                    FALSE, { FALSE, FALSE }, { ERROR_PATH_NOT_FOUND, ERROR_PATH_NOT_FOUND } },
};

static
BOOLEAN
CheckPebLock(
    _In_ PCSTR Function,
    _In_ PCWSTR Directory,
    _In_ PCWSTR Name)
{
    PRTL_CRITICAL_SECTION PebLock = NtCurrentPeb()->FastPebLock;
    ULONG Count = 0;

    while (Count < MAX_LEAKED_ACQUISITIONS && RtlIsCriticalSectionLockedByThread(PebLock))
    {
        RtlReleasePebLock();
        Count++;
    }

    ok(Count == 0, "%s(\"%ls\") in %ls left the PEB lock held %lu time(s)\n", Function, Name, Directory, Count);
    ok(!RtlIsCriticalSectionLockedByThread(PebLock), "%s(\"%ls\") in %ls left the PEB lock held more than %u times\n",
       Function, Name, Directory, MAX_LEAKED_ACQUISITIONS);
    return !RtlIsCriticalSectionLockedByThread(PebLock);
}

static
VOID
CheckNtName(
    _In_ PCSTR Function,
    _In_ PCWSTR Directory,
    _In_ PCWSTR Name,
    _In_ PCWSTR ExpectedNtName,
    _In_ PCUNICODE_STRING NtName)
{
    ok(NtName->Length == wcslen(ExpectedNtName) * sizeof(WCHAR) &&
       !memcmp(NtName->Buffer, ExpectedNtName, NtName->Length),
       "%s(\"%ls\") in %ls returned \"%.*ls\", expected \"%ls\"\n", Function, Name, Directory,
       (int)(NtName->Length / sizeof(WCHAR)), NtName->Buffer, ExpectedNtName);
}

static
BOOLEAN
TestName(
    _In_ ULONG DirectoryIndex,
    _In_ PCWSTR Directory,
    _In_ PCWSTR DirectoryName,
    _In_ const PEBLOCK_NAME *Entry)
{
    RTL_RELATIVE_NAME_U RelativeName;
    UNICODE_STRING NtName;
    WIN32_FIND_DATAW FindData;
    WCHAR ExpectedNtName[MAX_PATH + 4] = L"\\??\\";
    PCWSTR PartName;
    NTSTATUS Status;
    HANDLE Handle;
    BOOLEAN Result;
    DWORD Error, Length;

    if (Entry->Valid)
    {
        Length = GetFullPathNameW(Entry->Name, MAX_PATH, ExpectedNtName + 4, NULL);
        ok(Length != 0 && Length < MAX_PATH, "GetFullPathNameW(\"%ls\") in %ls returned %lu\n", Entry->Name, Directory, Length);
        if (Length == 0 || Length >= MAX_PATH)
            return TRUE;
    }

    Result = RtlDosPathNameToNtPathName_U(Entry->Name, &NtName, &PartName, &RelativeName);
    ok(Result == Entry->Valid, "RtlDosPathNameToNtPathName_U(\"%ls\") in %ls returned %u\n", Entry->Name, Directory, Result);
    if (Result)
    {
        CheckNtName("RtlDosPathNameToNtPathName_U", Directory, Entry->Name, ExpectedNtName, &NtName);
        RtlFreeUnicodeString(&NtName);
    }
    if (!CheckPebLock("RtlDosPathNameToNtPathName_U", Directory, Entry->Name))
        return FALSE;

    Status = RtlDosPathNameToNtPathName_U_WithStatus(Entry->Name, &NtName, &PartName, &RelativeName);
    ok(Status == (Entry->Valid ? STATUS_SUCCESS : STATUS_OBJECT_NAME_INVALID),
       "RtlDosPathNameToNtPathName_U_WithStatus(\"%ls\") in %ls returned 0x%lx\n", Entry->Name, Directory, Status);
    if (NT_SUCCESS(Status))
    {
        CheckNtName("RtlDosPathNameToNtPathName_U_WithStatus", Directory, Entry->Name, ExpectedNtName, &NtName);
        RtlFreeUnicodeString(&NtName);
    }
    if (!CheckPebLock("RtlDosPathNameToNtPathName_U_WithStatus", Directory, Entry->Name))
        return FALSE;

    Result = RtlDosPathNameToRelativeNtPathName_U(Entry->Name, &NtName, &PartName, &RelativeName);
    ok(Result == Entry->Valid, "RtlDosPathNameToRelativeNtPathName_U(\"%ls\") in %ls returned %u\n", Entry->Name, Directory, Result);
    if (Result)
    {
        CheckNtName("RtlDosPathNameToRelativeNtPathName_U", Directory, Entry->Name, ExpectedNtName, &NtName);
        RtlReleaseRelativeName(&RelativeName);
        RtlFreeUnicodeString(&NtName);
    }
    if (!CheckPebLock("RtlDosPathNameToRelativeNtPathName_U", Directory, Entry->Name))
        return FALSE;

    SetLastError(0xdeadbeef);
    Handle = FindFirstFileW(Entry->Name, &FindData);
    Error = GetLastError();
    if (Entry->FindsDirectory[DirectoryIndex])
    {
        ok(Handle != INVALID_HANDLE_VALUE, "FindFirstFileW(\"%ls\") in %ls failed with %lu\n", Entry->Name, Directory, Error);
        if (Handle != INVALID_HANDLE_VALUE)
        {
            ok(!_wcsicmp(FindData.cFileName, DirectoryName), "FindFirstFileW(\"%ls\") in %ls found \"%ls\", expected \"%ls\"\n",
               Entry->Name, Directory, FindData.cFileName, DirectoryName);
            ok(FindData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY, "FindFirstFileW(\"%ls\") in %ls found attributes 0x%lx\n",
               Entry->Name, Directory, FindData.dwFileAttributes);
            ok(FindClose(Handle), "FindClose failed with %lu\n", GetLastError());
        }
    }
    else
    {
        ok(Handle == INVALID_HANDLE_VALUE, "FindFirstFileW(\"%ls\") in %ls found \"%ls\"\n", Entry->Name, Directory, FindData.cFileName);
        ok(Error == Entry->FindError[DirectoryIndex], "FindFirstFileW(\"%ls\") in %ls failed with %lu, expected %lu\n",
           Entry->Name, Directory, Error, Entry->FindError[DirectoryIndex]);
        if (Handle != INVALID_HANDLE_VALUE)
            FindClose(Handle);
    }
    return CheckPebLock("FindFirstFileW", Directory, Entry->Name);
}

static
BOOLEAN
EnterDirectory(
    _In_ PCWSTR Directory)
{
    WCHAR Current[MAX_PATH];
    DWORD Length;

    if (!SetCurrentDirectoryW(Directory))
    {
        ok(0, "SetCurrentDirectoryW(\"%ls\") failed with %lu\n", Directory, GetLastError());
        return FALSE;
    }

    Length = GetCurrentDirectoryW(RTL_NUMBER_OF(Current), Current);
    ok(Length != 0 && Length < RTL_NUMBER_OF(Current) && !_wcsicmp(Current, Directory),
       "Current directory is \"%ls\" (%lu), expected \"%ls\"\n", Current, Length, Directory);
    return Length != 0 && Length < RTL_NUMBER_OF(Current) && !_wcsicmp(Current, Directory);
}

START_TEST(RtlDosPathNameToNtPathName_U_PebLock)
{
    WCHAR OldDirectory[MAX_PATH], Directories[2][MAX_PATH], Missing[MAX_PATH];
    PCWSTR DirectoryName;
    ULONG Directory, Name;
    DWORD Length;
    BOOLEAN Continue = TRUE;

    if (RtlIsCriticalSectionLockedByThread(NtCurrentPeb()->FastPebLock))
    {
        skip("The PEB lock is held before the test starts\n");
        return;
    }

    Length = GetCurrentDirectoryW(RTL_NUMBER_OF(OldDirectory), OldDirectory);
    ok(Length != 0 && Length < RTL_NUMBER_OF(OldDirectory), "GetCurrentDirectoryW returned %lu\n", Length);
    if (Length == 0 || Length >= RTL_NUMBER_OF(OldDirectory))
        return;

    Length = GetWindowsDirectoryW(Directories[0], RTL_NUMBER_OF(Directories[0]));
    ok(Length > 3 && Length < RTL_NUMBER_OF(Directories[0]), "GetWindowsDirectoryW returned %lu\n", Length);
    if (Length <= 3 || Length >= RTL_NUMBER_OF(Directories[0]) || wcschr(Directories[0] + 3, L'\\'))
    {
        skip("The Windows directory \"%ls\" is not directly below the root of a drive\n", Directories[0]);
        return;
    }
    DirectoryName = Directories[0] + 3;
    StringCchCopyNW(Directories[1], RTL_NUMBER_OF(Directories[1]), Directories[0], 3);

    for (Directory = 0; Continue && Directory < RTL_NUMBER_OF(Directories); Directory++)
    {
        StringCchPrintfW(Missing, RTL_NUMBER_OF(Missing), L"%ls%ls%ls", Directories[Directory],
                         Directory == 0 ? L"\\" : L"", MISSING_NAME);
        if (GetFileAttributesW(Missing) != INVALID_FILE_ATTRIBUTES)
        {
            skip("\"%ls\" exists\n", Missing);
            continue;
        }

        if (!EnterDirectory(Directories[Directory]))
            continue;

        for (Name = 0; Continue && Name < RTL_NUMBER_OF(Names); Name++)
            Continue = TestName(Directory, Directories[Directory], DirectoryName, &Names[Name]);
    }

    ok(SetCurrentDirectoryW(OldDirectory), "SetCurrentDirectoryW(\"%ls\") failed with %lu\n", OldDirectory, GetLastError());
}
