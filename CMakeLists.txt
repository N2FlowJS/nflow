cmake_minimum_required(VERSION 3.16)
project(nflow VERSION 2.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(NFLOW_ENABLE_SANITIZERS "Enable ASan + UBSan" OFF)
option(NFLOW_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(NFLOW_ENABLE_TLS "Enable OpenSSL TLS support for https:// upstreams" OFF)
option(NFLOW_ENABLE_SQLITE "Enable optional SQLite/WAL persistent trace storage" OFF)
option(NFLOW_BUILD_TESTS "Build C11 unit & integration tests" ON)

find_package(Threads REQUIRED)

set(NFLOW_COMMON_FLAGS "")
if(MSVC)
  list(APPEND NFLOW_COMMON_FLAGS /W4 /D_CRT_SECURE_NO_WARNINGS /experimental:c11atomics)
else()
  list(APPEND NFLOW_COMMON_FLAGS -Wall -Wextra -Wpedantic -Wshadow)
  if(NFLOW_ENABLE_SANITIZERS)
    list(APPEND NFLOW_COMMON_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
  endif()
  if(NFLOW_ENABLE_TSAN)
    list(APPEND NFLOW_COMMON_FLAGS -fsanitize=thread -fno-omit-frame-pointer)
  endif()
endif()

set(NFLOW_SOURCES
  src/json.c
  src/http.c
  src/config.c
  src/cache.c
  src/trace.c
  src/eval.c
  src/redact.c
  src/storage.c
  src/gateway.c
)

add_library(nflow_static STATIC ${NFLOW_SOURCES})
target_include_directories(nflow_static PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_options(nflow_static PRIVATE ${NFLOW_COMMON_FLAGS})
target_compile_definitions(nflow_static PUBLIC _POSIX_C_SOURCE=200809L)
target_link_libraries(nflow_static PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(nflow_static PUBLIC ws2_32)
else()
  target_link_libraries(nflow_static PUBLIC m)
endif()

if(NFLOW_ENABLE_TLS)
  find_package(OpenSSL REQUIRED)
  target_compile_definitions(nflow_static PUBLIC NFLOW_USE_TLS=1)
  target_link_libraries(nflow_static PUBLIC OpenSSL::SSL OpenSSL::Crypto)
endif()

if(NFLOW_ENABLE_SQLITE)
  find_package(SQLite3 REQUIRED)
  target_compile_definitions(nflow_static PUBLIC NFLOW_USE_SQLITE=1)
  target_link_libraries(nflow_static PUBLIC SQLite::SQLite3)
endif()

if(NFLOW_ENABLE_SANITIZERS AND NOT MSVC)
  target_link_options(nflow_static PUBLIC -fsanitize=address,undefined)
elseif(NFLOW_ENABLE_TSAN AND NOT MSVC)
  target_link_options(nflow_static PUBLIC -fsanitize=thread)
endif()

add_executable(nflowd apps/nflowd.c)
target_compile_options(nflowd PRIVATE ${NFLOW_COMMON_FLAGS})
target_link_libraries(nflowd PRIVATE nflow_static)

add_executable(nflow-cli apps/nflow_cli.c)
target_compile_options(nflow-cli PRIVATE ${NFLOW_COMMON_FLAGS})
target_link_libraries(nflow-cli PRIVATE nflow_static)

add_executable(nflow-mcp apps/nflow_mcp.c)
target_compile_options(nflow-mcp PRIVATE ${NFLOW_COMMON_FLAGS})
target_link_libraries(nflow-mcp PRIVATE nflow_static)

if(NFLOW_BUILD_TESTS)
  enable_testing()
  add_executable(test_nflow tests/test_nflow.c)
  target_compile_options(test_nflow PRIVATE ${NFLOW_COMMON_FLAGS})
  target_link_libraries(test_nflow PRIVATE nflow_static)
  add_test(NAME nflow_suite COMMAND test_nflow)
endif()

install(TARGETS nflowd nflow-cli nflow-mcp nflow_static
  RUNTIME DESTINATION bin
  ARCHIVE DESTINATION lib
)
install(FILES include/nflow.h DESTINATION include)
