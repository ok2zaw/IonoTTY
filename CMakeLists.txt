# IonoTTY — RTTY receiver with an MMTTY-compatible remote interface.
# Windows (Visual Studio 2022, or MinGW-w64): builds ionotty.exe and testhost.exe.
# Anywhere: builds the offline decoder test and the mkwav tool.
cmake_minimum_required(VERSION 3.16)
project(ionotty C)
set(CMAKE_C_STANDARD 11)

add_library(rttycore STATIC core/rtty_dec.c core/front.c core/spectrum.c core/words.c core/deeplex.c core/cty.c core/tx.c core/zoomfft.c core/resample.c core/lowcut.c core/iqrx.c)
target_include_directories(rttycore PUBLIC core)
if(NOT MSVC)
  target_link_libraries(rttycore PUBLIC m)
else()
  target_compile_definitions(rttycore PUBLIC _USE_MATH_DEFINES _CRT_SECURE_NO_WARNINGS)
endif()

# Decoder C: e04's DeepRTTY as IonoSpotter runs it (third_party/drtty,
# GPL-3.0-or-later; the weights MIT, deeprtty.NOTICE). GCC/Clang only:
# the weights go in with .incbin, the encoder per ISA.
if(NOT MSVC)
  option(IONOTTY_DEEP "build decoder C (DeepRTTY)" ON)
else()
  set(IONOTTY_DEEP OFF)
endif()
if(IONOTTY_DEEP)
  set(DR third_party/drtty)
  add_library(drtty_avx2 STATIC ${DR}/drtty_enc_avx2.c)
  target_include_directories(drtty_avx2 PRIVATE ${DR}/compat ${DR})
  # x86 by what the compiler targets, not CMAKE_SYSTEM_PROCESSOR: a MinGW
  # toolchain file often leaves that empty (1.0.0 preview: C printed nothing)
  include(CheckCSourceCompiles)
  check_c_source_compiles("#if !defined(__x86_64__) && !defined(__i386__)
#error not x86
#endif
int main(void) { return 0; }" IONOTTY_X86)
  if(APPLE AND CMAKE_OSX_ARCHITECTURES MATCHES "x86_64" AND CMAKE_OSX_ARCHITECTURES MATCHES "arm64")
    # a universal macOS build: AVX2 for the Intel slice only
    target_compile_options(drtty_avx2 PRIVATE -O2 -ffp-contract=off "SHELL:-Xarch_x86_64 -mavx2" "SHELL:-Xarch_x86_64 -mfma")
  elseif(IONOTTY_X86)
    target_compile_options(drtty_avx2 PRIVATE -O2 -mavx2 -mfma -ffp-contract=off)
  else()
    target_compile_options(drtty_avx2 PRIVATE -O2 -ffp-contract=off)  # a stub off x86
  endif()
  add_library(drtty STATIC ${DR}/drtty_front.c ${DR}/drtty_kernel.c ${DR}/drtty_merge.c
              ${DR}/drtty_enc_generic.c ${DR}/drtty_enc_sse.c ${DR}/glue.c core/deep.c)
  target_include_directories(drtty PUBLIC ${DR}/compat ${DR} core)
  target_compile_options(drtty PRIVATE -O2 -ffp-contract=off)
  target_compile_definitions(drtty PRIVATE DRTTY_BLOB_PATH=${CMAKE_CURRENT_SOURCE_DIR}/${DR}/deeprtty.bin)
  set_source_files_properties(${DR}/glue.c PROPERTIES OBJECT_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${DR}/deeprtty.bin)
  target_link_libraries(drtty PUBLIC drtty_avx2 rttycore)
  if(NOT WIN32)
    target_link_libraries(drtty PUBLIC m)
  endif()
endif()

add_executable(test_dec tests/test_dec.c)
target_link_libraries(test_dec rttycore)
enable_testing()
add_test(NAME decoder COMMAND test_dec)
add_executable(test_tx tests/test_tx.c)
target_link_libraries(test_tx rttycore)
add_test(NAME transmitter COMMAND test_tx)
add_executable(test_db tests/test_db.c)
target_link_libraries(test_db rttycore)
add_test(NAME callsign_databases COMMAND test_db)
add_executable(test_resample tests/test_resample.c)
target_link_libraries(test_resample rttycore)
add_test(NAME resampler COMMAND test_resample)
add_executable(test_lowcut tests/test_lowcut.c)
target_link_libraries(test_lowcut rttycore)
add_test(NAME low_cut COMMAND test_lowcut)

# STEREO RX: two coherent receivers combined (core/diversity.c, with
# IonoSpotter's phase2x2.h). C99 complex: GCC/Clang only, like decoder C.
if(NOT MSVC)
  add_library(divcore STATIC core/diversity.c)
  target_include_directories(divcore PUBLIC core)
  target_link_libraries(divcore PUBLIC m)
  add_executable(test_div tests/test_div.c)
  target_link_libraries(test_div divcore)
  add_test(NAME stereo_rx COMMAND test_div)
endif()

add_executable(test_iqrx tests/test_iqrx.c)
target_link_libraries(test_iqrx rttycore)
add_test(NAME sdr_iq COMMAND test_iqrx)

add_executable(mkwav tools/mkwav.c)
target_link_libraries(mkwav rttycore)

if(WIN32)
  enable_language(RC)
  add_executable(ionotty WIN32 win/main.c win/fsk.c win/wk.c win/tci.c win/hpsdr.c win/n1mm.c win/dxlog.c win/dxwf.c win/ionotty.rc)
  target_compile_definitions(ionotty PRIVATE UNICODE _UNICODE)
  target_link_libraries(ionotty rttycore gdi32 user32 shell32 ole32 urlmon wininet comdlg32 ws2_32 comctl32)
  if(IONOTTY_DEEP)
    target_link_libraries(ionotty drtty)
    target_compile_definitions(ionotty PRIVATE IONOTTY_DEEP=1)
  endif()
  if(NOT MSVC)
    target_link_libraries(ionotty divcore comctl32)
    target_compile_definitions(ionotty PRIVATE IONOTTY_DIV=1)
  endif()
  if(MINGW)
    target_link_options(ionotty PRIVATE -municode -static)
  endif()
  add_executable(testhost win/testhost.c)
  target_link_libraries(testhost user32)
endif()

add_executable(decode_wav tools/decode_wav.c)
target_link_libraries(decode_wav rttycore)
if(IONOTTY_DEEP)
  target_link_libraries(decode_wav drtty)
  target_compile_definitions(decode_wav PRIVATE IONOTTY_DEEP=1)
endif()
if(NOT MSVC)
  target_link_libraries(decode_wav divcore)
  target_compile_definitions(decode_wav PRIVATE IONOTTY_DIV=1)
endif()

# macOS (and, for testing, any POSIX system): the receive engine without
# Win32 (mac/engine.c, port/plat.c for win/tci.c and win/dxlog.c), and on
# the Mac the Cocoa application IonoTTY.app (mac/main.m).
if(NOT WIN32)
  add_library(ionoeng STATIC mac/engine.c mac/scope.c port/plat.c win/tci.c win/hpsdr.c win/n1mm.c win/dxlog.c)
  target_include_directories(ionoeng PUBLIC mac core port)
  target_link_libraries(ionoeng PUBLIC rttycore divcore)
  target_compile_definitions(ionoeng PUBLIC IONOTTY_DIV=1)
  if(IONOTTY_DEEP)
    target_link_libraries(ionoeng PUBLIC drtty)
    target_compile_definitions(ionoeng PUBLIC IONOTTY_DEEP=1)
  endif()
  find_package(Threads REQUIRED)
  target_link_libraries(ionoeng PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
  add_executable(engtest mac/tools/engtest.c)
  target_link_libraries(engtest ionoeng)
  add_executable(sdr_rec tools/sdr_rec.c)
  target_link_libraries(sdr_rec ionoeng)
endif()

if(APPLE)
  enable_language(OBJC)
  set(IONOTTY_VERSION 1.4.0)
  configure_file(mac/Info.plist.in ${CMAKE_CURRENT_BINARY_DIR}/Info.plist @ONLY)
  set_source_files_properties(mac/IonoTTY.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  add_executable(IonoTTY MACOSX_BUNDLE mac/main.m mac/IonoTTY.icns)
  set_target_properties(IonoTTY PROPERTIES
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist
    OUTPUT_NAME IonoTTY)
  target_compile_options(IonoTTY PRIVATE -fobjc-arc -Wall)
  target_link_libraries(IonoTTY ionoeng "-framework Cocoa" "-framework CoreAudio"
                        "-framework AudioToolbox" "-framework AudioUnit" "-framework CoreFoundation")
endif()
