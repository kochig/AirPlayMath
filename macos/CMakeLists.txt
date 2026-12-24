cmake_minimum_required(VERSION 3.20)
project(AirPlayMath VERSION 1.1.0 LANGUAGES C CXX)
if(NOT APPLE)
  message(FATAL_ERROR "Use build_math.py on Windows")
endif()
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(SDK "${ROOT}/build/sdk")
set(GST "${SDK}/gst")
set(UX "${ROOT}/source/libuxplay")
# Qt 6.8 imported targets explicitly link the retired AGL framework. The
# raster QWidget frontend needs only the public Qt and macOS frameworks.
set(QTLIB "${SDK}/qt/lib")
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
file(GLOB AIRPLAY_SOURCES CONFIGURE_DEPENDS
  "${UX}/lib/*.c" "${UX}/lib/playfair/*.c" "${UX}/lib/llhttp/*.c"
  "${UX}/lib/dns_sd/dns_sd.c" "${UX}/renderers/*.c")
add_executable(AirPlayMath MACOSX_BUNDLE
  "${ROOT}/source/src/math.cpp" "${UX}/uxplay.cpp" runtime.cpp ${AIRPLAY_SOURCES})
set_target_properties(AirPlayMath PROPERTIES
  MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/Info.plist.in"
  BUILD_WITH_INSTALL_RPATH YES
  INSTALL_RPATH "@executable_path/../Frameworks")
target_compile_definitions(AirPlayMath PRIVATE
  AIRPLAY_MATH NOHOLD PLIST_210 PLIST_230 OPENSSL_API_COMPAT=0x10101000L
  "$<$<COMPILE_LANGUAGE:C>:STANDALONE;TARGET_POSIX;_REENTRANT>")
target_compile_options(AirPlayMath PRIVATE -Wno-deprecated-declarations)
target_include_directories(AirPlayMath PRIVATE
  "${ROOT}/source/src" "${UX}" "${UX}/lib/playfair" "${UX}/lib/llhttp"
  "${SDK}/plist/include" "${GST}/include/gstreamer-1.0"
  "${GST}/include/glib-2.0" "${GST}/lib/glib-2.0/include")
foreach(qtlib QtWidgets QtGui QtCore)
  target_include_directories(AirPlayMath SYSTEM PRIVATE "${QTLIB}/${qtlib}.framework/Headers")
endforeach()
target_compile_options(AirPlayMath PRIVATE "-F${QTLIB}")
target_compile_definitions(AirPlayMath PRIVATE QT_CORE_LIB QT_GUI_LIB QT_WIDGETS_LIB)
target_link_options(AirPlayMath PRIVATE -Wl,-headerpad_max_install_names "-F${QTLIB}")
target_link_libraries(AirPlayMath PRIVATE "-framework QtWidgets" "-framework QtGui"
  "-framework QtCore" "-framework AppKit" OpenSSL::Crypto
  "-framework Carbon" "-framework ApplicationServices" "-framework CoreFoundation"
  "${SDK}/plist/lib/libplist-2.0.dylib" z)
foreach(lib gstapp-1.0 gstvideo-1.0 gstbase-1.0 gstreamer-1.0 gobject-2.0 glib-2.0)
  target_link_libraries(AirPlayMath PRIVATE "${GST}/lib/lib${lib}.dylib")
endforeach()
