cmake_minimum_required(VERSION 3.10)

if(NOT "$ENV{VS_VERSION}" STREQUAL "")
	if(DEFINED ENV{VCPKG_ROOT_DIR})
		if(NOT DEFINED ENV{VCPKG_TARGET_TRIPLET})
			message(FATAL_ERROR "Environment variable VCPKG_TARGET_TRIPLET missing")
		endif()
		set(CMAKE_TOOLCHAIN_FILE $ENV{VCPKG_ROOT_DIR}/scripts/buildsystems/vcpkg.cmake)
		set(VCPKG_TARGET_TRIPLET $ENV{VCPKG_TARGET_TRIPLET})
	endif()
endif()

set(CMAKE_CXX_COMPILER_WORKS TRUE)
project(ExifStats LANGUAGES CXX)

if("$ENV{HEIF_PLUGIN_ENABLE}" STREQUAL "true" AND NOT DEFINED ENV{VCPKG_ROOT_DIR})
	message(FATAL_ERROR "You must set the environment variables VCPKG_ROOT_DIR and VCPKG_TARGET_TRIPLET to enable the HEIF plugin")
endif()

if("$ENV{QT_STATIC}" STREQUAL "true" AND NOT ANDROID)
	set(QT_STATIC ON)
else()
	set(QT_STATIC OFF)
endif()
if("$ENV{HEIF_PLUGIN_ENABLE}" STREQUAL "true" AND NOT ANDROID)
	set(HEIF_PLUGIN_ENABLE ON)
else()
	set(HEIF_PLUGIN_ENABLE OFF)
endif()
if("$ENV{TURBOJPEG_PLUGIN_ENABLE}" STREQUAL "true" AND NOT ANDROID)
	set(TURBOJPEG_PLUGIN_ENABLE ON)
else()
	set(TURBOJPEG_PLUGIN_ENABLE OFF)
endif()
if("$ENV{IMAGETAGGER_ENABLE}" STREQUAL "true")
	set(IMAGETAGGER_ENABLE ON)
else()
	set(IMAGETAGGER_ENABLE OFF)
endif()
if("$ENV{HNSWLIB_ENABLE}" STREQUAL "true")
	set(HNSWLIB_ENABLE ON)
else()
	set(HNSWLIB_ENABLE OFF)
endif()
if("$ENV{AVX2_ENABLE}" STREQUAL "true")
	set(AVX2_ENABLE ON)
else()
	set(AVX2_ENABLE OFF)
endif()

set_property( GLOBAL PROPERTY USE_FOLDERS ON)
set_property (DIRECTORY PROPERTY VS_STARTUP_PROJECT "$ENV{SLN_NAME}") 

set(GEN_DIR $ENV{GENERATED_PATH})
set(PROJECT_SRC_DIR ${CMAKE_SOURCE_DIR})
set(EXTERNALS_DIR ${PROJECT_SRC_DIR}/Externals)

if(MSVC)
	set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${GEN_DIR}/bin")
	set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${GEN_DIR}/bin")
endif()
set(CMAKE_INCLUDE_CURRENT_DIR ON)

# C++ conf
set(CPP_DEFINES "")
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /Qpar /Qpar-report:1 /W4 /MP -std:c++latest /wd4127 /Wv:18 /bigobj")
	if(HEIF_PLUGIN_ENABLE)
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} /wd5054 /wd26812")
	endif()
	if(QT_STATIC)
		set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} /MTd")
		set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /MT")
	endif()
	set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /GL /O2 /Oy- /Zi") # /Oy- /Zi for debug info crash callstacks
	set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELEASE}")
	if(AVX2_ENABLE)
		set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} /arch:AVX2")
		set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /arch:AVX2")
	endif()
	# Edit and Continu Disabled because of a bug with windeployqt
	#set(CMAKE_CXX_FLAGS_DEBUG "/ZI /Od")
	set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "${CMAKE_CXX_FLAGS_RELWITHDEBINFO} /Zi")
	set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /INCREMENTAL:NO /LTCG /SUBSYSTEM:WINDOWS /DEBUG /OPT:REF /OPT:ICF") # /DEBUG /OPT:REF /OPT:ICF => backward crash callstacks
	set(CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO "${CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO} /INCREMENTAL:NO /LTCG /SUBSYSTEM:WINDOWS")
	set(CMAKE_EXE_LINKER_FLAGS_DEBUG "${CMAKE_EXE_LINKER_FLAGS_DEBUG} /INCREMENTAL")
elseif(ANDROID)
	string(REPLACE "-Wa,--noexecstack" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
	SET(CMAKE_AR  "gcc-ar")
	set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -flto=full")
	set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -flto=full")
endif()

# Version setup # TODO Replace with Git
include(FindSubversion)
Subversion_WC_INFO(${PROJECT_SRC_DIR} MY IGNORE_SVN_FAILURE)
set(SVN_REV 0${MY_WC_REVISION})
configure_file(${PROJECT_SRC_DIR}/inc/version.h.in ${PROJECT_SRC_DIR}/inc/version.h @ONLY)

# List Project Files
file(GLOB_RECURSE INC_LIST ${PROJECT_SRC_DIR}/inc/*.h)
file(GLOB_RECURSE INL_LIST ${PROJECT_SRC_DIR}/inc/*.inl)
file(GLOB_RECURSE SRC_LIST ${PROJECT_SRC_DIR}/src/*.cpp)
file(GLOB_RECURSE QRC_LIST ${PROJECT_SRC_DIR}/rc/*.qrc)
if(MSVC)
	file(GLOB_RECURSE RC_LIST ${PROJECT_SRC_DIR}/rc/*.rc)
endif()

source_group("Resources" FILES ${QRC_LIST} ${RC_LIST})

# Qt
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR}/Scripts/CMake)
include(Qt)
set(QT6_PACKAGES Core;Quick;Qml;QuickControls2;Concurrent;Widgets;Location;Positioning)
if(NOT ANDROID)
	set(QT6_PACKAGES ${QT6_PACKAGES};ZlibPrivate)
endif()
message(STATUS "Qt6 Packages: ${QT6_PACKAGES}")
ADD_QT6_PACKAGES("${QT6_PACKAGES}")

# libheif
set(HEIF_PLUGIN_LIB "")
if(HEIF_PLUGIN_ENABLE)
	find_package(libde265 CONFIG REQUIRED)
	find_package(libheif CONFIG REQUIRED)
	file(GLOB_RECURSE HEIF_PLUGIN_INC ${PROJECT_SRC_DIR}/Plugins/Heif/*.h)
	file(GLOB_RECURSE HEIF_PLUGIN_SRC ${PROJECT_SRC_DIR}/Plugins/Heif/*.cpp)
	qt_add_plugin(QHeifPlugin STATIC ${HEIF_PLUGIN_INC} ${HEIF_PLUGIN_SRC})
	set(HEIF_PLUGIN_LIB "QHeifPlugin")
	list(APPEND CPP_DEFINES HEIF_PLUGIN_ENABLED)
endif()

# Turbojpeg
set(TURBOJPEG_PLUGIN_LIB "")
if(TURBOJPEG_PLUGIN_ENABLE)
	find_package(libjpeg-turbo CONFIG REQUIRED)
	file(GLOB_RECURSE TURBOJPEG_PLUGIN_INC ${PROJECT_SRC_DIR}/Plugins/TurboJpeg/*.h)
	file(GLOB_RECURSE TURBOJPEG_PLUGIN_SRC ${PROJECT_SRC_DIR}/Plugins/TurboJpeg/*.cpp)
	qt_add_plugin(QTurboJpegPlugin STATIC ${TURBOJPEG_PLUGIN_INC} ${TURBOJPEG_PLUGIN_SRC})
	if(QT_STATIC)
		set(TURBOJPEG_LIB libjpeg-turbo::turbojpeg-static)
	else()
		set(TURBOJPEG_LIB libjpeg-turbo::turbojpeg)
	endif()
	set(TURBOJPEG_PLUGIN_LIB QTurboJpegPlugin ${TURBOJPEG_LIB})
	list(APPEND CPP_DEFINES TURBOJPEG_PLUGIN_ENABLED)
endif()

# IMAGE TAGGER
set(IMAGETAGGER_LIBS "")
set(IMAGETAGGER_INCLUDE_DIRS "")
if(IMAGETAGGER_ENABLE)
	if(ANDROID)
		set(CMAKE_AR "${CMAKE_ANDROID_NDK}/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-ar.exe" CACHE FILEPATH "Archiver" FORCE)
		set(CMAKE_CXX_COMPILER_AR "${CMAKE_ANDROID_NDK}/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-ar.exe" CACHE FILEPATH "Archiver" FORCE)
		set(CMAKE_C_COMPILER_AR "${CMAKE_ANDROID_NDK}/toolchains/llvm/prebuilt/windows-x86_64/bin/llvm-ar.exe" CACHE FILEPATH "Archiver" FORCE)
	endif()

	set(TOKENZIER_CPP_PATH ${EXTERNALS_DIR}/tokenizers-cpp)
	add_subdirectory(${TOKENZIER_CPP_PATH} tokenizers EXCLUDE_FROM_ALL)
	
	if(ANDROID)
		set(ONNXRUNTIME_LIBS_PATH ${EXTERNALS_DIR}/onnxruntime-android/jni/${CMAKE_ANDROID_ARCH_ABI})
		set(IMAGETAGGER_INCLUDE_DIRS ${EXTERNALS_DIR}/onnxruntime-android/headers ${TOKENZIER_CPP_PATH}/include)
		set(IMAGETAGGER_LIBS ${ONNXRUNTIME_LIBS_PATH}/libonnxruntime.so tokenizers_cpp)
	else()
		set(IMAGETAGGER_INCLUDE_DIRS ${EXTERNALS_DIR}/onnxruntime/include ${TOKENZIER_CPP_PATH}/include)
		set(IMAGETAGGER_LIBS ${EXTERNALS_DIR}/onnxruntime/lib/onnxruntime.lib tokenizers_cpp Synchronization.lib)
	endif()
	
	list(APPEND CPP_DEFINES ONNX_ENABLED IMAGETAGGER_ENABLE ORT_NO_EXCEPTIONS)
endif()

# HNSW
set(HNSWLIB_INCLUDE_DIR "")
if(HNSWLIB_ENABLE)
	set(HNSWLIB_INCLUDE_DIR ${EXTERNALS_DIR}/hnswlib)
	list(APPEND CPP_DEFINES HNSWLIB_ENABLED)
endif()

# Quazip for android
set(QUAZIP_LIBS "")
if(ANDROID)
	find_package(ZLIB REQUIRED)
endif()
set(QUAZIP_ENABLE_TESTS OFF CACHE BOOL "Disable QuaZip tests" FORCE)
set(QUAZIP_BZIP2 OFF CACHE BOOL "Disable BZip2" FORCE)
if(NOT ANDROID)
	set(QUAZIP_QT_MAJOR_VERSION 6 CACHE STRING "" FORCE)
	# set(QUAZIP_USE_QT_ZLIB ON CACHE BOOL "" FORCE)
	set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
	list(APPEND QUAZIP_STATIC)
endif()
add_subdirectory(${EXTERNALS_DIR}/quazip)
set(QUAZIP_LIBS QuaZip::QuaZip)


# Backward-cpp
set(Backward_DIR ${EXTERNALS_DIR}/backward-cpp)
find_package(Backward)
set(BACKWARD_LIBS )
if(MSVC)
	set(BACKWARD_LIBS Dbghelp.lib Psapi.lib)
elseif(ANDROID)
	set(BACKWARD_LIBS dl)
endif()

# ReadOnly Mode
if(ANDROID)
	list(APPEND CPP_DEFINES EXIFSTATS_READONLY)
endif()

# Include Directories
include_directories(${PROJECT_SRC_DIR}/inc ${IMAGETAGGER_INCLUDE_DIRS} ${HNSWLIB_INCLUDE_DIR} ${Backward_DIR})

# Create Executable
list(APPEND ALL_SRC_LIST ${INC_LIST} ${INL_LIST} ${SRC_LIST} ${QRC_COMPILED} ${RC_LIST} ${MOC_CPP_LIST} ExifStats.natvis)
if(ANDROID)
	qt_add_executable($ENV{SLN_NAME} ${ALL_SRC_LIST})
else()
	add_executable($ENV{SLN_NAME} ${ALL_SRC_LIST})
endif()

# Defines
target_compile_definitions($ENV{SLN_NAME} PRIVATE ${CPP_DEFINES})

# For Static build
if(QT_STATIC)
	qt6_import_qml_plugins(${CMAKE_PROJECT_NAME})
endif()

# Link
if(HEIF_PLUGIN_ENABLE)
	target_link_libraries(QHeifPlugin PRIVATE Qt6::Core Qt6::Gui de265 heif)
endif()
if(TURBOJPEG_PLUGIN_ENABLE)
	target_link_libraries(QTurboJpegPlugin PRIVATE Qt6::Core Qt6::Gui ${TURBOJPEG_LIB})
endif()

target_link_libraries($ENV{SLN_NAME} PRIVATE ${LINK_LIB} ${QT_LINK_LIBS} ${HEIF_PLUGIN_LIB} ${TURBOJPEG_PLUGIN_LIB} ${IMAGETAGGER_LIBS} ${QUAZIP_LIBS} ${BACKWARD_LIBS})

source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${ALL_SRC_LIST})

if(MSVC)
	set_property(TARGET $ENV{SLN_NAME} PROPERTY VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:$ENV{SLN_NAME}>")
	target_compile_options($ENV{SLN_NAME} PRIVATE /WX)
	if(IMAGETAGGER_ENABLE)
		target_compile_options(sentencepiece-static PRIVATE /w)
	endif()
endif()

if(ANDROID)
    set_target_properties(ExifStats PROPERTIES QT_ANDROID_PACKAGE_SOURCE_DIR "${PROJECT_SRC_DIR}/rc/Android")
	set_property(TARGET ExifStats APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "${ONNXRUNTIME_LIBS_PATH}/libonnxruntime.so")
	
	if("$ENV{ANDROID_OPENSSL_DIR}" STREQUAL "")
		message(FATAL_ERROR "ANDROID_OPENSSL_DIR missing in the User.Setup.bat")
	endif()
	set(OPENSSL_VERSION "ssl_3") 
	set(OPENSSL_DIR "$ENV{ANDROID_OPENSSL_DIR}/${OPENSSL_VERSION}/${ANDROID_ABI}")
	set_property(TARGET ExifStats APPEND PROPERTY QT_ANDROID_EXTRA_LIBS "${OPENSSL_DIR}/libcrypto_3.so" "${OPENSSL_DIR}/libssl_3.so")

	message(STATUS "WARNING: In Projects/CMake/Current Configuration, set ANDROID_PLATFORM to android-24 (old ANDROID_NATIVE_API_LEVEL to 24)")
	message(STATUS "WARNING: In Projects/Build/Build Android APK, set the 'Android build platform SDK' to at least android-29")
	message(STATUS "WARNING: In Projects/Build/Build Android APK, sign the packet if you get a 	INSTALL_PARSE_FAILED_NO_CERTIFICATES error")
	message(STATUS "WARNING: Make sure you use at least the NDK version 26 or later")
endif()
