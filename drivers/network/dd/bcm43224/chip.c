/*
 * PROJECT:     LiberNT Broadcom BCM43224 Wi-Fi Driver
 * LICENSE:     ISC (https://spdx.org/licenses/ISC)
 * PURPOSE:     Backplane enumeration ROM and SPROM parsing
 * COPYRIGHT:   Copyright 2026 LiberNT
 *
 * Copyright (c) 2010 Broadcom Corporation
 *
 * Permission to use, copy, modify, and/or distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY
 * SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION
 * OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF OR IN
 * CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 *
 */

#include "bcm43224.h"

#define NDEBUG
#include <debug.h>

#define EROM_VALID                  0x00000001
#define EROM_TAG                    0x0000000E
#define EROM_TAG_COMPONENT          0x00000000
#define EROM_TAG_MASTER_PORT        0x00000002
#define EROM_TAG_ADDRESS            0x00000004
#define EROM_TAG_ADDRESS_MASK       0x00000006
#define EROM_END                    0x0000000F

#define EROM_ADDRESS_MASK           0xFFFFF000
#define EROM_ADDRESS_64BIT          0x00000008
#define EROM_TYPE_MASK              0x000000C0
#define EROM_TYPE_SLAVE             0x00000000
#define EROM_TYPE_BRIDGE            0x00000040
#define EROM_TYPE_SLAVE_WRAPPER     0x00000080
#define EROM_TYPE_MASTER_WRAPPER    0x000000C0
#define EROM_SIZE_MASK              0x00000030
#define EROM_SIZE_DESCRIPTOR        0x00000030
#define EROM_SIZE_64BIT             0x00000008

#define EROM_MANUFACTURER_ARM       0x43B
#define EROM_DEFAULT_COMPONENT      0xFFF

#define SPROM_ADDRESS_WORD          70
#define SPROM_REVISION_WORD         219
#define SPROM_CRC_POLYNOMIAL        0xAB
#define SPROM_CRC_INITIAL           0xFF
#define SPROM_CRC_GOOD              0x9F

typedef struct _BCM_EROM_CURSOR
{
    PBCM_READ_EROM Read;
    PVOID Context;
    ULONG Index;
    BOOLEAN Overrun;
} BCM_EROM_CURSOR, *PBCM_EROM_CURSOR;

static
ULONG
BcmEromNext(
    _Inout_ PBCM_EROM_CURSOR Cursor)
{
    if (Cursor->Index >= BCM_EROM_WORDS)
    {
        Cursor->Overrun = TRUE;
        return EROM_END;
    }

    return Cursor->Read(Cursor->Context, Cursor->Index++);
}

static
ULONG
BcmEromFind(
    _Inout_ PBCM_EROM_CURSOR Cursor,
    _In_ ULONG Mask,
    _In_ ULONG Match)
{
    ULONG Entry;

    do
    {
        Entry = BcmEromNext(Cursor);
    } while (Entry != EROM_END && (!(Entry & EROM_VALID) || (Entry & Mask) != Match));

    return Entry;
}

static
BOOLEAN
BcmEromAddress(
    _Inout_ PBCM_EROM_CURSOR Cursor,
    _In_ ULONG Port,
    _In_ ULONG Type,
    _Out_ PULONG Address,
    _Out_ PULONG Size)
{
    ULONG Entry, Descriptor;

    *Address = 0;
    *Size = 0;

    Entry = BcmEromFind(Cursor, 0, 0);
    if ((Entry & EROM_TAG_ADDRESS_MASK) != EROM_TAG_ADDRESS ||
        ((Entry >> 8) & 0xF) != Port ||
        (Entry & EROM_TYPE_MASK) != Type)
    {
        if (!Cursor->Overrun)
        {
            ASSERT(Cursor->Index > 0);
            Cursor->Index--;
        }
        return FALSE;
    }

    if (Entry & EROM_ADDRESS_64BIT)
        BcmEromNext(Cursor);

    if ((Entry & EROM_SIZE_MASK) == EROM_SIZE_DESCRIPTOR)
    {
        Descriptor = BcmEromNext(Cursor);
        *Size = Descriptor & EROM_ADDRESS_MASK;
        if (Descriptor & EROM_SIZE_64BIT)
            BcmEromNext(Cursor);
    }
    else
    {
        *Size = BCM_CORE_SIZE << ((Entry & EROM_SIZE_MASK) >> 4);
    }

    *Address = Entry & EROM_ADDRESS_MASK;
    return !Cursor->Overrun;
}

BOOLEAN
BcmParseErom(
    _In_ PBCM_READ_EROM ReadErom,
    _In_ PVOID Context,
    _Out_writes_to_(BCM_MAX_CORES, *CoreCount) PBCM_CORE Cores,
    _Out_ PULONG CoreCount)
{
    BCM_EROM_CURSOR Cursor = { ReadErom, Context, 0, FALSE };
    ULONG ComponentA, ComponentB, MasterPorts, SlavePorts, MasterWrappers, SlaveWrappers;
    ULONG Address, Size, Count = 0, Index;
    BOOLEAN Bridge;
    BCM_CORE Core;

    ASSERT(ReadErom != NULL);
    ASSERT(Cores != NULL);
    ASSERT(CoreCount != NULL);

    *CoreCount = 0;

    for (;;)
    {
        ComponentA = BcmEromFind(&Cursor, EROM_TAG, EROM_TAG_COMPONENT);
        if (Cursor.Overrun)
            return FALSE;
        if (ComponentA == EROM_END)
            break;

        ComponentB = BcmEromNext(&Cursor);
        if (!(ComponentB & EROM_VALID) || (ComponentB & EROM_TAG) != EROM_TAG_COMPONENT)
            return FALSE;

        RtlZeroMemory(&Core, sizeof(Core));
        Core.Manufacturer = (USHORT)(ComponentA >> 20);
        Core.Id = (USHORT)((ComponentA >> 8) & 0xFFF);
        Core.Revision = (UCHAR)(ComponentB >> 24);
        SlaveWrappers = (ComponentB >> 19) & 0x1F;
        MasterWrappers = (ComponentB >> 14) & 0x1F;
        SlavePorts = (ComponentB >> 9) & 0x1F;
        MasterPorts = (ComponentB >> 4) & 0x1F;

        if ((Core.Manufacturer == EROM_MANUFACTURER_ARM && Core.Id == EROM_DEFAULT_COMPONENT) ||
            SlavePorts == 0 ||
            MasterWrappers + SlaveWrappers == 0)
        {
            continue;
        }

        for (Index = 0; Index < MasterPorts; Index++)
        {
            if ((BcmEromFind(&Cursor, 0, 0) & EROM_TAG) != EROM_TAG_MASTER_PORT)
                return FALSE;
        }

        Bridge = FALSE;
        if (!BcmEromAddress(&Cursor, 0, EROM_TYPE_SLAVE, &Core.Base, &Size))
        {
            Bridge = BcmEromAddress(&Cursor, 0, EROM_TYPE_BRIDGE, &Core.Base, &Size);
            if (!Bridge)
                return FALSE;
        }

        while (BcmEromAddress(&Cursor, 0, EROM_TYPE_SLAVE, &Address, &Size))
        {
        }

        for (Index = 1; Index < SlavePorts; Index++)
        {
            while (BcmEromAddress(&Cursor, Index, EROM_TYPE_SLAVE, &Address, &Size))
            {
            }
        }

        for (Index = 0; Index < MasterWrappers; Index++)
        {
            if (!BcmEromAddress(&Cursor, Index, EROM_TYPE_MASTER_WRAPPER, &Address, &Size) ||
                Size != BCM_CORE_SIZE)
            {
                return FALSE;
            }
            if (Index == 0)
                Core.Wrapper = Address;
        }

        for (Index = 0; Index < SlaveWrappers; Index++)
        {
            if (!BcmEromAddress(&Cursor,
                                Index + (SlavePorts == 1 ? 0 : 1),
                                EROM_TYPE_SLAVE_WRAPPER,
                                &Address,
                                &Size) ||
                Size != BCM_CORE_SIZE)
            {
                return FALSE;
            }
            if (MasterWrappers == 0 && Index == 0)
                Core.Wrapper = Address;
        }

        if (Cursor.Overrun)
            return FALSE;
        if (Bridge)
            continue;
        if (Count == BCM_MAX_CORES)
            return FALSE;

        ASSERT((Core.Base & (BCM_CORE_SIZE - 1)) == 0);
        ASSERT((Core.Wrapper & (BCM_CORE_SIZE - 1)) == 0);
        Cores[Count++] = Core;
    }

    ASSERT(Count <= BCM_MAX_CORES);
    *CoreCount = Count;
    return Count != 0;
}

static
UCHAR
BcmSpromCrc(
    _In_reads_(BCM_SPROM_WORDS) const USHORT *Words)
{
    UCHAR Crc = SPROM_CRC_INITIAL;
    ULONG Index, Bit;

    for (Index = 0; Index < BCM_SPROM_WORDS * 2; Index++)
    {
        Crc ^= (UCHAR)(Words[Index / 2] >> (8 * (Index & 1)));
        for (Bit = 0; Bit < 8; Bit++)
            Crc = (UCHAR)((Crc >> 1) ^ ((Crc & 1) ? SPROM_CRC_POLYNOMIAL : 0));
    }

    return Crc;
}

BOOLEAN
BcmParseSprom(
    _In_reads_(BCM_SPROM_WORDS) const USHORT *Words,
    _Out_ PBCM_SPROM Sprom)
{
    ULONG Index;

    ASSERT(Words != NULL);
    ASSERT(Sprom != NULL);

    RtlZeroMemory(Sprom, sizeof(*Sprom));
    if (Words[0] == 0xFFFF || BcmSpromCrc(Words) != SPROM_CRC_GOOD)
        return FALSE;

    Sprom->Revision = (UCHAR)Words[SPROM_REVISION_WORD];
    if (Sprom->Revision != 8 && Sprom->Revision != 9)
        return FALSE;

    for (Index = 0; Index < BCM_ADDRESS_LENGTH; Index++)
        Sprom->Address[Index] = (UCHAR)(Words[SPROM_ADDRESS_WORD + Index / 2] >> ((Index & 1) ? 0 : 8));

    if (Sprom->Address[0] & 1)
        return FALSE;

    for (Index = 0; Index < BCM_ADDRESS_LENGTH; Index++)
    {
        if (Sprom->Address[Index])
            return TRUE;
    }

    return FALSE;
}
