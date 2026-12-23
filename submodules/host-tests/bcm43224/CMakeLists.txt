# PROJECT:     LiberNT host-native tests
# LICENSE:     GPL-2.0-or-later (https://spdx.org/licenses/GPL-2.0-or-later)
# PURPOSE:     BCM43224 miniport host regression tests
# COPYRIGHT:   Copyright 2026 LiberNT

add_executable(bcm43224_chip t_chip.c)
target_include_directories(bcm43224_chip PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include ${REACTOS_HOST_SOURCE_ROOT}/drivers/network/dd/bcm43224)
target_compile_options(bcm43224_chip PRIVATE -std=gnu11 -g -Wall -Wextra)
add_test(NAME bcm43224.chip COMMAND bcm43224_chip)
