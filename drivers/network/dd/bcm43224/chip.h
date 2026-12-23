/*
 * PROJECT:     LiberNT Broadcom BCM43224 Wi-Fi Driver
 * LICENSE:     ISC (https://spdx.org/licenses/ISC)
 * PURPOSE:     Backplane enumeration and SPROM definitions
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

#pragma once

#define BCM_CORE_SIZE               0x1000
#define BCM_ENUM_BASE               0x18000000
#define BCM_MAX_CORES               16

#define BCM_CHIP_ID_43224           43224
#define BCM_CHIP_TYPE_AI            1

#define BCM_CORE_CHIPCOMMON         0x800
#define BCM_CORE_D11                0x812
#define BCM_CORE_PCIE               0x820

#define BCM_EROM_WORDS              (0xE00 / sizeof(ULONG))
#define BCM_SPROM_WORDS             220
#define BCM_ADDRESS_LENGTH          6

typedef struct _BCM_CORE
{
    USHORT Id;
    USHORT Manufacturer;
    UCHAR Revision;
    ULONG Base;
    ULONG Wrapper;
} BCM_CORE, *PBCM_CORE;

typedef struct _BCM_SPROM
{
    UCHAR Revision;
    UCHAR Address[BCM_ADDRESS_LENGTH];
} BCM_SPROM, *PBCM_SPROM;

typedef
ULONG
(NTAPI *PBCM_READ_EROM)(
    _In_ PVOID Context,
    _In_ ULONG Index);

BOOLEAN
BcmParseErom(
    _In_ PBCM_READ_EROM ReadErom,
    _In_ PVOID Context,
    _Out_writes_to_(BCM_MAX_CORES, *CoreCount) PBCM_CORE Cores,
    _Out_ PULONG CoreCount);

BOOLEAN
BcmParseSprom(
    _In_reads_(BCM_SPROM_WORDS) const USHORT *Words,
    _Out_ PBCM_SPROM Sprom);
