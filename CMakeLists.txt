# Windows 3.11's KRNL386/GDI/USER and apps (ne_link, Win16 identity) on
# pcrecomp's native32 runtime: a 32-bit MSVC host, nothing 32-bit lifted.
#   build.cmd   (after tools/setup.sh has expanded the disks and run ne_link)
cmake_minimum_required(VERSION 3.20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(win311 C)
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4 OR NOT MSVC)
  message(FATAL_ERROR "the host must be 32-bit MSVC: use build.cmd")
endif()
if(DEFINED ENV{PCRECOMP})
  file(TO_CMAKE_PATH "$ENV{PCRECOMP}" _pcr)
else()
  set(_pcr "${CMAKE_SOURCE_DIR}/../pcrecomp-w311")
endif()
set(PCRECOMP "${_pcr}" CACHE PATH "pcrecomp checkout, branch w311 (PCRECOMP, else ../pcrecomp-w311)")
set(N32 ${PCRECOMP}/runtime/native32)
set(W16 ${CMAKE_SOURCE_DIR}/work/w16 CACHE PATH "ne_link output (an app repo passes its own)")

file(GLOB W16_SOURCES CONFIGURE_DEPENDS ${W16}/src/*.c)
if(NOT W16_SOURCES)
  message(FATAL_ERROR "work/w16 is empty: run ne_link first (README)")
endif()
add_library(w16 STATIC ${W16_SOURCES})
target_include_directories(w16 PUBLIC ${W16}/runtime ${PCRECOMP}/runtime/win16)
target_compile_definitions(w16 PUBLIC RECOMP_W16_IDENTITY _CRT_SECURE_NO_WARNINGS)
target_compile_options(w16 PRIVATE /w /bigobj)

add_executable(w311 src/w311host.c src/nodispatch.c
  ${N32}/native32.c ${N32}/modules32.c ${N32}/regbox32.c ${N32}/vxd32.c
  ${PCRECOMP}/runtime/recomp32/image_loader.c ${PCRECOMP}/runtime/recomp32/recomp_trace.c
  ${PCRECOMP}/runtime/win16/identity/identity.c ${PCRECOMP}/runtime/win16/identity/drv16.c)
set_source_files_properties(src/w311host.c ${PCRECOMP}/runtime/win16/identity/identity.c ${PCRECOMP}/runtime/win16/identity/drv16.c PROPERTIES
  INCLUDE_DIRECTORIES "${W16}/runtime;${PCRECOMP}/runtime/win16"
  COMPILE_DEFINITIONS "RECOMP_W16_IDENTITY;W16_IMAGE=\"${W16}/mem_image.bin\"")
target_include_directories(w311 PRIVATE src ${N32} ${PCRECOMP}/runtime/recomp32)
target_compile_definitions(w311 PRIVATE RECOMP_RETADDR=0u _CRT_SECURE_NO_WARNINGS RECOMP_FLAT_MEMORY RECOMP_LOCAL_REGS)
target_link_options(w311 PRIVATE /BASE:0x60000000 /FIXED:NO /DYNAMICBASE /NXCOMPAT /LARGEADDRESSAWARE /STACK:0x40000 /MANIFESTUAC:NO)
target_link_libraries(w311 PRIVATE w16 user32 gdi32 kernel32 winmm advapi32 dbghelp)
