cmake_minimum_required(VERSION 3.16)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/project.conf" NFLOW_META_LINES)
foreach(_line IN LISTS NFLOW_META_LINES)
  if(_line MATCHES "^([A-Z_]+)=(.*)$")
    set("NFLOW_META_${CMAKE_MATCH_1}" "${CMAKE_MATCH_2}")
  endif()
endforeach()
project(nflow VERSION ${NFLOW_META_VERSION} LANGUAGES C CXX)
add_compile_definitions(
  NFLOW_VERSION_STR="${PROJECT_VERSION}"
  NFLOW_COMPANY_NAME="${NFLOW_META_COMPANY_NAME}"
  NFLOW_PRODUCT_NAME="${NFLOW_META_PRODUCT_NAME}"
  NFLOW_COPYRIGHT="${NFLOW_META_COPYRIGHT}"
  NFLOW_LICENSE_NAME="${NFLOW_META_LICENSE}"
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(NFLOW_ENABLE_SANITIZERS "Enable ASan + UBSan" OFF)
option(NFLOW_ENABLE_TSAN "Enable ThreadSanitizer" OFF)
option(NFLOW_ENABLE_TLS "Enable OpenSSL TLS support for https:// upstreams" OFF)
option(NFLOW_ENABLE_SQLITE "Enable optional SQLite/WAL persistent trace storage" OFF)
option(NFLOW_BUILD_TESTS "Build C11 unit & integration tests" ON)
option(NFLOW_BUILD_STUDIO "Build native desktop nflow-studio (GTK3 on Linux, Win32 on Windows)" OFF)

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
if(WIN32)
  set_target_properties(nflowd PROPERTIES WIN32_EXECUTABLE TRUE)
  target_link_libraries(nflowd PRIVATE winhttp bcrypt shell32)
  if(MSVC)
    target_link_options(nflowd PRIVATE /SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup)
  else()
    target_compile_definitions(nflow_static PUBLIC __USE_MINGW_ANSI_STDIO=1)
    target_compile_definitions(nflowd PRIVATE __USE_MINGW_ANSI_STDIO=1)
  endif()
endif()

add_executable(nflow-cli apps/nflow_cli.c)
target_compile_options(nflow-cli PRIVATE ${NFLOW_COMMON_FLAGS})
target_link_libraries(nflow-cli PRIVATE nflow_static)

add_executable(nflow-mcp apps/nflow_mcp.c)
target_compile_options(nflow-mcp PRIVATE ${NFLOW_COMMON_FLAGS})
target_link_libraries(nflow-mcp PRIVATE nflow_static)

if(NFLOW_BUILD_STUDIO AND NOT ANDROID)
  set(NFLOW_NUI_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../nui/include" CACHE PATH "Path to N2FlowJS/nui include directory")
  set(NFLOW_HAS_NUI FALSE)
  if(EXISTS "${NFLOW_NUI_INCLUDE_DIR}/nui_tokens.h")
    set(NFLOW_HAS_NUI TRUE)
  endif()
  if(WIN32)
    add_executable(nflow_studio WIN32 apps/nflow_studio.cpp)
    set_target_properties(nflow_studio PROPERTIES OUTPUT_NAME nflow-studio)
    target_include_directories(nflow_studio PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/apps)
    target_link_libraries(nflow_studio PRIVATE nflow_static comdlg32 gdi32 user32 shell32 comctl32 ws2_32 winhttp bcrypt)
  else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK3 REQUIRED gtk+-3.0 fontconfig)
    add_executable(nflow_studio apps/nflow_studio.cpp)
    set_target_properties(nflow_studio PROPERTIES OUTPUT_NAME nflow-studio)
    target_include_directories(nflow_studio PRIVATE ${GTK3_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}/apps)
    target_link_libraries(nflow_studio PRIVATE nflow_static ${GTK3_LIBRARIES})
    target_compile_options(nflow_studio PRIVATE ${GTK3_CFLAGS_OTHER})
  endif()
  if(NFLOW_HAS_NUI)
    target_include_directories(nflow_studio PRIVATE ${NFLOW_NUI_INCLUDE_DIR})
    target_compile_definitions(nflow_studio PRIVATE NFLOW_HAS_NUI=1)
    message(STATUS "nflow-studio: using shared nui headers from ${NFLOW_NUI_INCLUDE_DIR}")
  endif()
elseif(NFLOW_BUILD_STUDIO AND ANDROID)
  message(STATUS "nflow-studio: skipped on Android target (desktop GTK3/Win32 only)")
endif()

if(WIN32)
  set(NFLOW_WIN_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/assets/nflow.ico")
  set(NFLOW_WIN_FILEDESC "nflow AI Gateway, Semantic Cache & Eval Daemon")
  set(NFLOW_WIN_INTERNALNAME "nflowd")
  set(NFLOW_WIN_ORIGNAME "nflowd.exe")
  configure_file(packaging/windows/nflow.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nflowd.rc @ONLY)
  target_sources(nflowd PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nflowd.rc)

  set(NFLOW_WIN_FILEDESC "nflow CLI Client & Eval Gate")
  set(NFLOW_WIN_INTERNALNAME "nflow-cli")
  set(NFLOW_WIN_ORIGNAME "nflow-cli.exe")
  configure_file(packaging/windows/nflow.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nflow_cli.rc @ONLY)
  target_sources(nflow-cli PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nflow_cli.rc)

  set(NFLOW_WIN_FILEDESC "nflow MCP Stdio Server for AI Agents")
  set(NFLOW_WIN_INTERNALNAME "nflow-mcp")
  set(NFLOW_WIN_ORIGNAME "nflow-mcp.exe")
  configure_file(packaging/windows/nflow.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nflow_mcp.rc @ONLY)
  target_sources(nflow-mcp PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nflow_mcp.rc)

  if(NFLOW_BUILD_STUDIO AND NOT ANDROID)
    set(NFLOW_WIN_FILEDESC "nflow Studio Desktop Application")
    set(NFLOW_WIN_INTERNALNAME "nflow-studio")
    set(NFLOW_WIN_ORIGNAME "nflow-studio.exe")
    configure_file(packaging/windows/nflow.rc.in ${CMAKE_CURRENT_BINARY_DIR}/nflow_studio.rc @ONLY)
    target_sources(nflow_studio PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/nflow_studio.rc)
  endif()
endif()

if(NFLOW_BUILD_TESTS)
  enable_testing()
  add_executable(test_nflow tests/test_nflow.c)
  target_compile_options(test_nflow PRIVATE ${NFLOW_COMMON_FLAGS})
  target_link_libraries(test_nflow PRIVATE nflow_static)
  add_test(NAME nflow_suite COMMAND test_nflow)
  add_executable(test_studio_cli tests/test_studio_cli.cpp)
  target_include_directories(test_studio_cli PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/apps)
  target_compile_options(test_studio_cli PRIVATE ${NFLOW_COMMON_FLAGS})
  target_link_libraries(test_studio_cli PRIVATE nflow_static)
  add_test(NAME nflow_studio_cli_suite COMMAND test_studio_cli)
  add_test(
    NAME nflow_mcp_smoke
    COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:nflow-mcp> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflow_mcp.cmake
  )
  add_test(
    NAME nflow_cli_smoke
    COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:nflow-cli> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflow_cli.cmake
  )
  add_test(
    NAME nflowd_smoke
    COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:nflowd> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflowd.cmake
  )
  if(NOT WIN32)
    add_test(
      NAME nflow_mcp_live
      COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflow_mcp_live.sh $<TARGET_FILE:nflowd> $<TARGET_FILE:nflow-mcp>
    )
    add_test(
      NAME nflow_cli_live
      COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflow_cli_live.sh $<TARGET_FILE:nflowd> $<TARGET_FILE:nflow-cli>
    )
    if(NFLOW_BUILD_STUDIO AND NOT ANDROID)
      add_test(
        NAME nflow_studio_smoke
        COMMAND ${CMAKE_COMMAND} -DPROG=$<TARGET_FILE:nflow_studio> -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflow_studio.cmake
      )
      add_test(
        NAME nflow_studio_live
        COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_nflow_studio_live.sh $<TARGET_FILE:nflowd> $<TARGET_FILE:nflow_studio>
      )
    endif()
  endif()
  find_program(NFLOW_NODE_EXE node)
  if(NFLOW_NODE_EXE)
    add_test(NAME nflow_vscode_ext COMMAND ${NFLOW_NODE_EXE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_vscode_extension.js)
  endif()
endif()

install(TARGETS nflowd nflow-cli nflow-mcp nflow_static
  RUNTIME DESTINATION bin
  ARCHIVE DESTINATION lib
)
if(NFLOW_BUILD_STUDIO AND NOT ANDROID)
  install(TARGETS nflow_studio RUNTIME DESTINATION bin)
  if(NOT WIN32)
    install(FILES packaging/linux/nflow-studio.desktop DESTINATION share/applications)
    install(FILES assets/fonts/Prompt-Regular.ttf assets/fonts/Prompt-Bold.ttf DESTINATION share/nflow/fonts)
  endif()
endif()
install(FILES include/nflow.h DESTINATION include)
install(FILES providers.conf.example DESTINATION share/nflow)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/studio-web/dist")
  install(DIRECTORY studio-web/dist/ DESTINATION share/nflow/studio)
endif()
install(FILES README.md docs/mcp.md DESTINATION share/doc/nflow)
if(WIN32)
  install(FILES assets/nflow.ico DESTINATION share/nflow)
else()
  install(FILES packaging/nflowd.service DESTINATION lib/systemd/system)
  install(FILES assets/n2flowjs.png DESTINATION share/icons/hicolor/256x256/apps RENAME nflow.png)
endif()

set(CPACK_PACKAGE_NAME "nflow")
set(CPACK_PACKAGE_VENDOR "n2flowjs")
set(CPACK_PACKAGE_CONTACT "n2flowjs <opensource@n2flowjs.dev>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Pure C11 AI Gateway, Semantic Cache, MCP Server & Eval Control Plane")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "nflow-${PROJECT_VERSION}-${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
if(WIN32)
  set(CPACK_GENERATOR "ZIP")
else()
  set(CPACK_GENERATOR "TGZ;DEB;RPM")
  set(CPACK_DEBIAN_PACKAGE_MAINTAINER "n2flowjs <opensource@n2flowjs.dev>")
  set(CPACK_DEBIAN_PACKAGE_SECTION "net")
  set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  file(COPY
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/postinst"
    "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/prerm"
    DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/packaging/linux"
    FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE
  )
  set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
    "${CMAKE_CURRENT_BINARY_DIR}/packaging/linux/postinst;${CMAKE_CURRENT_BINARY_DIR}/packaging/linux/prerm")
  set(CPACK_RPM_PACKAGE_LICENSE "MIT")
  set(CPACK_RPM_PACKAGE_GROUP "Applications/Internet")
  set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE "${CMAKE_CURRENT_BINARY_DIR}/packaging/linux/postinst")
  set(CPACK_RPM_PRE_UNINSTALL_SCRIPT_FILE "${CMAKE_CURRENT_BINARY_DIR}/packaging/linux/prerm")
endif()
include(CPack)
