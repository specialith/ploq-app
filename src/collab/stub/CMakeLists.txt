# SPDX-License-Identifier: GPL-3.0-only
#
# Ploq with collaboration switched off (PLOQ_BUILD_COLLAB=OFF, e.g. the plain
# web build). Same "collab" target name and the same headers as the real
# module (src/collab/*.h), so the upstream COLLAB: hook calls compile and link
# unchanged; every hook here does nothing. Same idea as upstream's src/stubs.

muse_create_module(collab STUB)

target_sources(collab PRIVATE
    collabstub.cpp
)

target_link_libraries(collab PRIVATE
    Qt::Quick
    muse::draw
)
