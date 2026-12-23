/*
 * PROJECT:     LiberNT Broadcom BCM43224 Wi-Fi Driver
 * LICENSE:     ISC (https://spdx.org/licenses/ISC)
 * PURPOSE:     Driver entry, PCI resources and chip identification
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

#define BCM_TAG                     '42cB'

#define BCM_PCI_BAR0_WINDOW         0x80
#define BCM_BAR0_LENGTH             0x4000
#define BCM_BAR0_SPROM              0x1000
#define BCM_BAR0_CHIPCOMMON         0x3000

#define BCM_CC_CHIP_ID              0x000
#define BCM_CC_CAPABILITIES         0x004
#define BCM_CC_EROM_POINTER         0x0FC
#define BCM_CC_SPROM_CONTROL        0x190
#define BCM_CC_SPROM                0x800

#define BCM_CC_CAP_SPROM            0x40000000
#define BCM_CC_SPROM_PRESENT        0x00000001

static NDIS_HANDLE BcmMiniportDriverHandle;

static
ULONG
BcmRead32(
    _In_ PBCM_ADAPTER Adapter,
    _In_ ULONG Offset)
{
    ASSERT(Adapter->Registers != NULL);
    ASSERT((Offset & 3) == 0);
    ASSERT(Offset <= Adapter->RegistersLength - sizeof(ULONG));

    return READ_REGISTER_ULONG((PULONG)(Adapter->Registers + Offset));
}

static
USHORT
BcmRead16(
    _In_ PBCM_ADAPTER Adapter,
    _In_ ULONG Offset)
{
    ASSERT(Adapter->Registers != NULL);
    ASSERT((Offset & 1) == 0);
    ASSERT(Offset <= Adapter->RegistersLength - sizeof(USHORT));

    return READ_REGISTER_USHORT((PUSHORT)(Adapter->Registers + Offset));
}

static
BOOLEAN
BcmSetWindow(
    _In_ PBCM_ADAPTER Adapter,
    _In_ ULONG Base)
{
    ULONG Current = 0;

    ASSERT((Base & (BCM_CORE_SIZE - 1)) == 0);

    if (NdisMSetBusData(Adapter->MiniportAdapterHandle,
                        PCI_WHICHSPACE_CONFIG,
                        BCM_PCI_BAR0_WINDOW,
                        &Base,
                        sizeof(Base)) != sizeof(Base))
    {
        return FALSE;
    }

    return NdisMGetBusData(Adapter->MiniportAdapterHandle,
                           PCI_WHICHSPACE_CONFIG,
                           BCM_PCI_BAR0_WINDOW,
                           &Current,
                           sizeof(Current)) == sizeof(Current) &&
           Current == Base;
}

static
ULONG
NTAPI
BcmReadErom(
    _In_ PVOID Context,
    _In_ ULONG Index)
{
    ASSERT(Index < BCM_EROM_WORDS);

    return BcmRead32(Context, Index * sizeof(ULONG));
}

static
NDIS_STATUS
BcmMapRegisters(
    _Inout_ PBCM_ADAPTER Adapter,
    _In_opt_ PNDIS_RESOURCE_LIST Resources)
{
    PCM_PARTIAL_RESOURCE_DESCRIPTOR Descriptor;
    NDIS_STATUS Status;
    ULONG Index;

    if (!Resources)
        return NDIS_STATUS_RESOURCE_CONFLICT;

    for (Index = 0; Index < Resources->Count; Index++)
    {
        Descriptor = &Resources->PartialDescriptors[Index];
        if (Descriptor->Type != CmResourceTypeMemory || Descriptor->u.Memory.Length < BCM_BAR0_LENGTH)
            continue;

        Status = NdisMMapIoSpace((PVOID *)&Adapter->Registers,
                                 Adapter->MiniportAdapterHandle,
                                 Descriptor->u.Memory.Start,
                                 BCM_BAR0_LENGTH);
        if (Status == NDIS_STATUS_SUCCESS)
            Adapter->RegistersLength = BCM_BAR0_LENGTH;
        else
            Adapter->Registers = NULL;
        return Status;
    }

    return NDIS_STATUS_RESOURCE_CONFLICT;
}

static
NDIS_STATUS
BcmIdentifyChip(
    _Inout_ PBCM_ADAPTER Adapter)
{
    ULONG ChipId, EromBase, Index;

    if (NdisMGetBusData(Adapter->MiniportAdapterHandle,
                        PCI_WHICHSPACE_CONFIG,
                        BCM_PCI_BAR0_WINDOW,
                        &Adapter->SavedWindow,
                        sizeof(Adapter->SavedWindow)) != sizeof(Adapter->SavedWindow))
    {
        return NDIS_STATUS_HARD_ERRORS;
    }
    Adapter->WindowSaved = TRUE;

    if (!BcmSetWindow(Adapter, BCM_ENUM_BASE))
        return NDIS_STATUS_HARD_ERRORS;

    ChipId = BcmRead32(Adapter, BCM_CC_CHIP_ID);
    Adapter->ChipId = (USHORT)ChipId;
    Adapter->ChipRevision = (UCHAR)((ChipId >> 16) & 0xF);
    if ((ChipId >> 28) != BCM_CHIP_TYPE_AI || Adapter->ChipId != BCM_CHIP_ID_43224)
    {
        DPRINT1("BCM43224: unexpected chip identification 0x%08lx\n", ChipId);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    EromBase = BcmRead32(Adapter, BCM_CC_EROM_POINTER);
    if (!EromBase || (EromBase & (BCM_CORE_SIZE - 1)) || !BcmSetWindow(Adapter, EromBase))
    {
        DPRINT1("BCM43224: bad enumeration ROM address 0x%08lx\n", EromBase);
        return NDIS_STATUS_HARD_ERRORS;
    }

    if (!BcmParseErom(BcmReadErom, Adapter, Adapter->Cores, &Adapter->CoreCount))
    {
        DPRINT1("BCM43224: malformed enumeration ROM\n");
        return NDIS_STATUS_HARD_ERRORS;
    }

    DPRINT1("BCM43224: chip %u revision %u, %lu cores\n",
            Adapter->ChipId,
            Adapter->ChipRevision,
            Adapter->CoreCount);
    for (Index = 0; Index < Adapter->CoreCount; Index++)
    {
        DPRINT1("BCM43224: core %lu id 0x%03x revision %u base 0x%08lx wrapper 0x%08lx\n",
                Index,
                Adapter->Cores[Index].Id,
                Adapter->Cores[Index].Revision,
                Adapter->Cores[Index].Base,
                Adapter->Cores[Index].Wrapper);
    }

    return NDIS_STATUS_SUCCESS;
}

static
PBCM_CORE
BcmFindCore(
    _In_ PBCM_ADAPTER Adapter,
    _In_ USHORT Id)
{
    ULONG Index;

    for (Index = 0; Index < Adapter->CoreCount; Index++)
    {
        if (Adapter->Cores[Index].Id == Id)
            return &Adapter->Cores[Index];
    }

    return NULL;
}

static
NDIS_STATUS
BcmReadSprom(
    _Inout_ PBCM_ADAPTER Adapter)
{
    PBCM_CORE ChipCommon = BcmFindCore(Adapter, BCM_CORE_CHIPCOMMON);
    USHORT Words[BCM_SPROM_WORDS];
    ULONG Offset, Index;

    if (!ChipCommon || !BcmFindCore(Adapter, BCM_CORE_D11) || !BcmFindCore(Adapter, BCM_CORE_PCIE))
    {
        DPRINT1("BCM43224: a required core is missing\n");
        return NDIS_STATUS_HARD_ERRORS;
    }

    if (!BcmSetWindow(Adapter, ChipCommon->Base))
        return NDIS_STATUS_HARD_ERRORS;

    /* TODO: read the OTP when the board has no SPROM; such a board is refused for now */
    if (ChipCommon->Revision >= 31 &&
        (!(BcmRead32(Adapter, BCM_CC_CAPABILITIES) & BCM_CC_CAP_SPROM) ||
         !(BcmRead32(Adapter, BCM_CC_SPROM_CONTROL) & BCM_CC_SPROM_PRESENT)))
    {
        DPRINT1("BCM43224: no SPROM\n");
        return NDIS_STATUS_NOT_SUPPORTED;
    }

    Offset = ChipCommon->Revision >= 32 ? BCM_BAR0_CHIPCOMMON + BCM_CC_SPROM : BCM_BAR0_SPROM;
    for (Index = 0; Index < BCM_SPROM_WORDS; Index++)
        Words[Index] = BcmRead16(Adapter, Offset + Index * sizeof(USHORT));

    if (!BcmParseSprom(Words, &Adapter->Sprom))
    {
        DPRINT1("BCM43224: invalid SPROM, first word 0x%04x, last word 0x%04x\n",
                Words[0],
                Words[BCM_SPROM_WORDS - 1]);
        return NDIS_STATUS_HARD_ERRORS;
    }

    DPRINT1("BCM43224: SPROM revision %u, address %02x:%02x:%02x:%02x:%02x:%02x\n",
            Adapter->Sprom.Revision,
            Adapter->Sprom.Address[0],
            Adapter->Sprom.Address[1],
            Adapter->Sprom.Address[2],
            Adapter->Sprom.Address[3],
            Adapter->Sprom.Address[4],
            Adapter->Sprom.Address[5]);
    return NDIS_STATUS_SUCCESS;
}

static
VOID
BcmReleaseAdapter(
    _In_ PBCM_ADAPTER Adapter)
{
    if (Adapter->WindowSaved)
    {
        NdisMSetBusData(Adapter->MiniportAdapterHandle,
                        PCI_WHICHSPACE_CONFIG,
                        BCM_PCI_BAR0_WINDOW,
                        &Adapter->SavedWindow,
                        sizeof(Adapter->SavedWindow));
    }

    if (Adapter->Registers)
        NdisMUnmapIoSpace(Adapter->MiniportAdapterHandle, Adapter->Registers, Adapter->RegistersLength);

    ExFreePoolWithTag(Adapter, BCM_TAG);
}

static
NDIS_STATUS
NTAPI
BcmMiniportInitializeEx(
    _In_ NDIS_HANDLE MiniportAdapterHandle,
    _In_ NDIS_HANDLE MiniportDriverContext,
    _In_ PNDIS_MINIPORT_INIT_PARAMETERS InitParameters)
{
    NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES Registration;
    PBCM_ADAPTER Adapter;
    NDIS_STATUS Status;

    UNREFERENCED_PARAMETER(MiniportDriverContext);

    ASSERT(KeGetCurrentIrql() == PASSIVE_LEVEL);

    Adapter = ExAllocatePoolWithTag(NonPagedPool, sizeof(*Adapter), BCM_TAG);
    if (!Adapter)
        return NDIS_STATUS_RESOURCES;

    RtlZeroMemory(Adapter, sizeof(*Adapter));
    Adapter->MiniportAdapterHandle = MiniportAdapterHandle;

    RtlZeroMemory(&Registration, sizeof(Registration));
    Registration.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES;
    Registration.Header.Revision = NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES_REVISION_1;
    Registration.Header.Size = NDIS_SIZEOF_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES_REVISION_1;
    Registration.MiniportAdapterContext = Adapter;
    Registration.AttributeFlags = NDIS_MINIPORT_ATTRIBUTES_HARDWARE_DEVICE;
    Registration.InterfaceType = NdisInterfacePci;
    Status = NdisMSetMiniportAttributes(MiniportAdapterHandle, (PNDIS_MINIPORT_ADAPTER_ATTRIBUTES)&Registration);

    if (Status == NDIS_STATUS_SUCCESS)
        Status = BcmMapRegisters(Adapter, InitParameters->AllocatedResources);
    if (Status == NDIS_STATUS_SUCCESS)
        Status = BcmIdentifyChip(Adapter);
    if (Status == NDIS_STATUS_SUCCESS)
        Status = BcmReadSprom(Adapter);

    /* TODO: start the 802.11 core and the radio; the adapter is identified, then refused */
    if (Status == NDIS_STATUS_SUCCESS)
        Status = NDIS_STATUS_NOT_SUPPORTED;

    DPRINT1("BCM43224: initialization ends with 0x%08x\n", Status);
    BcmReleaseAdapter(Adapter);
    return Status;
}

static
VOID
NTAPI
BcmMiniportHaltEx(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ NDIS_HALT_ACTION HaltAction)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(HaltAction);

    ASSERT(FALSE);
}

static
NDIS_STATUS
NTAPI
BcmMiniportPause(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_MINIPORT_PAUSE_PARAMETERS PauseParameters)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(PauseParameters);

    return NDIS_STATUS_SUCCESS;
}

static
NDIS_STATUS
NTAPI
BcmMiniportRestart(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_MINIPORT_RESTART_PARAMETERS RestartParameters)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(RestartParameters);

    return NDIS_STATUS_NOT_SUPPORTED;
}

static
NDIS_STATUS
NTAPI
BcmMiniportOidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNDIS_OID_REQUEST OidRequest)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(OidRequest);

    return NDIS_STATUS_NOT_SUPPORTED;
}

static
VOID
NTAPI
BcmMiniportCancelOidRequest(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PVOID RequestId)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(RequestId);
}

static
VOID
NTAPI
BcmMiniportSendNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ NDIS_PORT_NUMBER PortNumber,
    _In_ ULONG SendFlags)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(NetBufferLists);
    UNREFERENCED_PARAMETER(PortNumber);
    UNREFERENCED_PARAMETER(SendFlags);

    ASSERT(FALSE);
}

static
VOID
NTAPI
BcmMiniportReturnNetBufferLists(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_BUFFER_LIST NetBufferLists,
    _In_ ULONG ReturnFlags)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(NetBufferLists);
    UNREFERENCED_PARAMETER(ReturnFlags);

    ASSERT(FALSE);
}

static
VOID
NTAPI
BcmMiniportCancelSend(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PVOID CancelId)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(CancelId);
}

static
VOID
NTAPI
BcmMiniportDevicePnpEventNotify(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ PNET_DEVICE_PNP_EVENT NetDevicePnPEvent)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(NetDevicePnPEvent);
}

static
VOID
NTAPI
BcmMiniportShutdownEx(
    _In_ NDIS_HANDLE MiniportAdapterContext,
    _In_ NDIS_SHUTDOWN_ACTION ShutdownAction)
{
    UNREFERENCED_PARAMETER(MiniportAdapterContext);
    UNREFERENCED_PARAMETER(ShutdownAction);
}

static
VOID
NTAPI
BcmMiniportUnload(
    _In_ PDRIVER_OBJECT DriverObject)
{
    UNREFERENCED_PARAMETER(DriverObject);

    if (BcmMiniportDriverHandle)
    {
        NdisMDeregisterMiniportDriver(BcmMiniportDriverHandle);
        BcmMiniportDriverHandle = NULL;
    }
}

NTSTATUS
NTAPI
DriverEntry(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PUNICODE_STRING RegistryPath)
{
    NDIS_MINIPORT_DRIVER_CHARACTERISTICS Characteristics;

    RtlZeroMemory(&Characteristics, sizeof(Characteristics));
    Characteristics.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS;
    Characteristics.Header.Revision = NDIS_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    Characteristics.Header.Size = NDIS_SIZEOF_MINIPORT_DRIVER_CHARACTERISTICS_REVISION_2;
    Characteristics.MajorNdisVersion = 6;
    Characteristics.MinorNdisVersion = 20;
    Characteristics.MajorDriverVersion = 1;
    Characteristics.InitializeHandlerEx = BcmMiniportInitializeEx;
    Characteristics.HaltHandlerEx = BcmMiniportHaltEx;
    Characteristics.UnloadHandler = BcmMiniportUnload;
    Characteristics.PauseHandler = BcmMiniportPause;
    Characteristics.RestartHandler = BcmMiniportRestart;
    Characteristics.OidRequestHandler = BcmMiniportOidRequest;
    Characteristics.CancelOidRequestHandler = BcmMiniportCancelOidRequest;
    Characteristics.SendNetBufferListsHandler = BcmMiniportSendNetBufferLists;
    Characteristics.ReturnNetBufferListsHandler = BcmMiniportReturnNetBufferLists;
    Characteristics.CancelSendHandler = BcmMiniportCancelSend;
    Characteristics.DevicePnPEventNotifyHandler = BcmMiniportDevicePnpEventNotify;
    Characteristics.ShutdownHandlerEx = BcmMiniportShutdownEx;

    return NdisMRegisterMiniportDriver(DriverObject, RegistryPath, NULL, &Characteristics, &BcmMiniportDriverHandle);
}
