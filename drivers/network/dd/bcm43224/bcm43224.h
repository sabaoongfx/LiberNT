/*
 * PROJECT:     LiberNT Broadcom BCM43224 Wi-Fi Driver
 * LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
 * PURPOSE:     Adapter state
 * COPYRIGHT:   Copyright 2026 LiberNT
 */

#pragma once

#include <ndis.h>
#include "chip.h"

typedef struct _BCM_ADAPTER
{
    NDIS_HANDLE MiniportAdapterHandle;
    PUCHAR Registers;
    ULONG RegistersLength;
    ULONG SavedWindow;
    BOOLEAN WindowSaved;
    USHORT ChipId;
    UCHAR ChipRevision;
    ULONG CoreCount;
    BCM_CORE Cores[BCM_MAX_CORES];
    BCM_SPROM Sprom;
} BCM_ADAPTER, *PBCM_ADAPTER;
