# Windows 3.11's KRNL386/GDI/USER and apps (ne_link, Win16 identity) on
# pcrecomp's native32 runtime: a 32-bit MSVC host, nothing 32-bit lifted.
#   build.cmd   (after tools/setup.sh has expanded the disks and run ne_link)
#   3DS: cmake -B build-3ds -DCMAKE_TOOLCHAIN_FILE=$DEVKITPRO/cmake/3DS.cmake -DCMAKE_BUILD_TYPE=Release
#        (devkitARM; the portable host, docs/3ds.md)
cmake_minimum_required(VERSION 3.20)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
project(win311 C)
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

if(NINTENDO_3DS)
  # The portable host on the 3DS: guest memory an arena on the heap, a 640x480 desktop
  # across both screens. Data in sdmc:/3ds/win311/ (root/, sys/, mem_image.bin).
  set(W16ID ${PCRECOMP}/runtime/win16/identity)
  add_library(w16b STATIC ${W16_SOURCES})
  target_include_directories(w16b PUBLIC ${W16}/runtime ${PCRECOMP}/runtime/win16)
  target_compile_definitions(w16b PUBLIC RECOMP_W16_IDENTITY RECOMP_W16_BASED)
  target_compile_options(w16b PUBLIC -D__declspec\(x\)= PRIVATE -w -O2)
  add_executable(w311 src/w311port.c ${W16ID}/host.c ${W16ID}/identity.c ${W16ID}/drv16.c)
  target_compile_definitions(w311 PRIVATE FB_W=640 FB_H=480)
  target_compile_options(w311 PRIVATE -O2)
  target_link_libraries(w311 PRIVATE w16b ctru m)
  ctr_generate_smdh(w311.smdh NAME "Windows 3.11" DESCRIPTION "Program Manager, recompiled (pcrecomp)" AUTHOR "pcrecomp")
  ctr_create_3dsx(w311 SMDH w311.smdh)
  return()
endif()

if(NOT MSVC)
  # Linux: the portable host in an SDL2 window, 32-bit (setup.sh: gcc -m32, SDL2 for i386).
  if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "the Linux host is 32-bit: configure with CMAKE_C_FLAGS=-m32 (setup.sh does)")
  endif()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
  set(W16ID ${PCRECOMP}/runtime/win16/identity)
  add_library(w16b STATIC ${W16_SOURCES})
  target_include_directories(w16b PUBLIC ${W16}/runtime ${PCRECOMP}/runtime/win16)
  target_compile_definitions(w16b PUBLIC RECOMP_W16_IDENTITY RECOMP_W16_BASED)
  target_compile_options(w16b PUBLIC -D__declspec\(x\)= -fno-strict-aliasing PRIVATE -w -O2)
  add_executable(w311 src/w311port.c ${W16ID}/host.c ${W16ID}/identity.c ${W16ID}/drv16.c)
  target_compile_definitions(w311 PRIVATE W311_SDL)
  target_link_libraries(w311 PRIVATE w16b PkgConfig::SDL2 m)
  return()
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "the host must be 32-bit MSVC: use build.cmd")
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

# w311p: the portable host (pcrecomp runtime/win16/identity/host.c, RECOMP_W16_BASED), the
# code the 3DS build runs, here on a PC (headless; W16_SHOT for pictures). Not built by default:
#   cmake --build build --target w311p
#   build\w311p.exe --root work/root --sys work/w311/sys --image work/w16/mem_image.bin --secs 60
set(W16ID ${PCRECOMP}/runtime/win16/identity)
add_library(w16b STATIC EXCLUDE_FROM_ALL ${W16_SOURCES})
target_include_directories(w16b PUBLIC ${W16}/runtime ${PCRECOMP}/runtime/win16)
target_compile_definitions(w16b PUBLIC RECOMP_W16_IDENTITY RECOMP_W16_BASED _CRT_SECURE_NO_WARNINGS)
target_compile_options(w16b PRIVATE /w /bigobj)
add_executable(w311p EXCLUDE_FROM_ALL src/w311port.c ${W16ID}/host.c ${W16ID}/identity.c ${W16ID}/drv16.c)
target_link_libraries(w311p PRIVATE w16b)
target_link_options(w311p PRIVATE /STACK:0x1000000)
