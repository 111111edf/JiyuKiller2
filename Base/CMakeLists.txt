project(base)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_definitions(-DUNICODE -D_UNICODE -DNOMINMAX)
if(MSVC)
    add_compile_options(/utf-8)
endif()

include_directories(${CMAKE_CURRENT_LIST_DIR}/../)
include_directories(${CMAKE_CURRENT_LIST_DIR}/third_party/zlib)
include_directories(${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng)
include_directories(${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/compat)
include_directories(${CMAKE_CURRENT_LIST_DIR}/third_party/json)

# Vendored OpenSSL: static libraries for each platform/configuration.
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(OPENSSL_ARCH x64)
else()
    set(OPENSSL_ARCH Win32)
endif()
set(OPENSSL_ROOT ${CMAKE_CURRENT_LIST_DIR}/third_party/openssl/dist/${OPENSSL_ARCH})
set(OPENSSL_DEBUG_DIR ${OPENSSL_ROOT}/debug)
set(OPENSSL_RELEASE_DIR ${OPENSSL_ROOT}/release)

aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/encrypt ENCRYPT_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/file FILE_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/framework FRAMEWORK_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/hardware HARDWARE_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/memory MEMORY_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/network NETWORK_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/synchronization SYNCHRONIZATION_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/third_party/convert_utf CONVERT_UTF)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/third_party/zlib ZLIB_SRC)
set(MINIZIP_SRC
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_zip.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm_mem.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm_zlib.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm_pkcrypt.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm_wzaes.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_crypt.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_crypt_openssl.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_os.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/compat/ioapi.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/compat/unzip.c
	${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/compat/zip.c)
if(WIN32)
	list(APPEND MINIZIP_SRC
		${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_os_win32.c
		${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm_os_win32.c)
else()
	list(APPEND MINIZIP_SRC
		${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_os_posix.c
		${CMAKE_CURRENT_LIST_DIR}/third_party/minizip-ng/mz_strm_os_posix.c)
endif()
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/thread THREAD_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/time TIME_SRC)
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/util UTIL_SRC)
list(FILTER UTIL_SRC EXCLUDE REGEX ".*_unittest\\.cpp$")
aux_source_directory(${CMAKE_CURRENT_LIST_DIR}/win32 WIN32_SRC)

add_library(base 
	${ENCRYPT_SRC} 
	${FILE_SRC} 
	${FRAMEWORK_SRC} 
	${HARDWARE_SRC} 
	${MEMORY_SRC} 
	${NETWORK_SRC} 
	${SYNCHRONIZATION_SRC} 
	${CONVERT_UTF} 
	${ZLIB_SRC}
	${MINIZIP_SRC}
	${THREAD_SRC} 
	${TIME_SRC} 
	${UTIL_SRC} 
	${WIN32_SRC}
)

target_compile_definitions(base PRIVATE
	HAVE_ZLIB ZLIB_COMPAT HAVE_PKCRYPT HAVE_WZAES _CRT_SECURE_NO_WARNINGS)

target_include_directories(base PRIVATE
	$<$<CONFIG:Debug>:${OPENSSL_DEBUG_DIR}/include>
	$<$<NOT:$<CONFIG:Debug>>:${OPENSSL_RELEASE_DIR}/include>)
target_link_directories(base INTERFACE
	$<$<CONFIG:Debug>:${OPENSSL_DEBUG_DIR}/lib>
	$<$<NOT:$<CONFIG:Debug>>:${OPENSSL_RELEASE_DIR}/lib>)
target_link_libraries(base INTERFACE
	libssl.lib libcrypto.lib
	ws2_32.lib crypt32.lib advapi32.lib user32.lib gdi32.lib bcrypt.lib)
