#
# PROJECT:     LiberNT Broadcom BCM43224 Wi-Fi Driver
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     BCM43224 PCIe Wi-Fi miniport build rules
# COPYRIGHT:   Copyright 2026 LiberNT
#

add_definitions(
    -DNDIS620_MINIPORT
    -DNDIS_MINIPORT_DRIVER
    -DNDIS_LEGACY_DRIVER=1)

list(APPEND SOURCE
    bcm43224.c
    chip.c
    bcm43224.h
    chip.h)

add_library(bcm43224 MODULE ${SOURCE} bcm43224.rc)
set_module_type(bcm43224 kernelmodedriver)
add_importlibs(bcm43224 ndis ntoskrnl hal)
add_cd_file(TARGET bcm43224 DESTINATION reactos/system32/drivers NO_CAB FOR all)
add_driver_inf(bcm43224 netbcm43224.inf)
