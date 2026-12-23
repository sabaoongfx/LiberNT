/*
 * PROJECT:     LiberNT host-native tests
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Stand-in for ndis.h with the types chip.c needs
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#pragma once

#include <stddef.h>
#include <stdio.h>
#include <string.h>

#define NTAPI
#define VOID void
#define _In_
#define _Inout_
#define _Out_
#define _In_reads_(n)
#define _Out_writes_to_(n, c)
#define TRUE 1
#define FALSE 0
#define RtlZeroMemory(d, n) memset((d), 0, (n))

typedef unsigned char UCHAR, BOOLEAN, *PUCHAR;
typedef unsigned short USHORT;
typedef unsigned int ULONG, *PULONG;
typedef void *PVOID;
typedef void *NDIS_HANDLE;

extern int Checks, Failures;
#define CHECK(c) do { Checks++; if (!(c)) { Failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define ASSERT(c) CHECK(c)
