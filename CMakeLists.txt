cmake_minimum_required(VERSION 3.24)
project(NppAI VERSION 1.0.0 LANGUAGES CXX)

if(NOT WIN32)
  message(FATAL_ERROR "NppAI is a Windows-only Notepad++ plugin")
endif()
if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "NppAI supports Windows x64 only")
endif()
if(NOT MINGW)
  message(FATAL_ERROR "This build is configured for MSYS2 MinGW-w64 UCRT64 GCC")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(CURL REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

set(NPP_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/npp" CACHE PATH "Notepad++ plugin SDK headers")
set(WEBVIEW2_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/include" CACHE PATH "Directory containing WebView2.h")

foreach(h PluginInterface.h Notepad_plus_msgs.h Scintilla.h Sci_Position.h Docking.h)
  if(NOT EXISTS "${NPP_SDK_DIR}/${h}")
    message(FATAL_ERROR "Missing ${h}. Run .\\scripts\\setup.ps1 -DownloadSdk first.")
  endif()
endforeach()
if(NOT EXISTS "${WEBVIEW2_INCLUDE_DIR}/WebView2.h")
  message(FATAL_ERROR "WebView2.h not found. Run .\\scripts\\setup.ps1 -DownloadSdk first.")
endif()

add_library(NppAI SHARED
  src/DllMain.cpp
  src/Plugin.cpp
  src/UI/DockPanel.cpp
  src/UI/WebViewHost.cpp
  src/AI/AIClient.cpp
  src/AI/SSEParser.cpp
  src/Config/ConfigManager.cpp
  src/Editor/EditorContext.cpp
)

target_include_directories(NppAI PRIVATE include "${NPP_SDK_DIR}" "${WEBVIEW2_INCLUDE_DIR}")
target_link_libraries(NppAI PRIVATE CURL::libcurl nlohmann_json::nlohmann_json
  comctl32 shlwapi shell32 ole32 uuid user32 advapi32)
target_compile_definitions(NppAI PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(NppAI PRIVATE -Wall -Wextra -Wpedantic -Wno-unknown-pragmas -fms-extensions)
target_link_options(NppAI PRIVATE -static-libgcc -static-libstdc++)
set_target_properties(NppAI PROPERTIES
  OUTPUT_NAME "NppAI"
  PREFIX ""
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# WebView2Loader is loaded dynamically at runtime. No MSVC .lib is linked.
add_custom_command(TARGET NppAI POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:NppAI>/web"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/web" "$<TARGET_FILE_DIR:NppAI>/web"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/third_party/webview2/x64/WebView2Loader.dll" "$<TARGET_FILE_DIR:NppAI>/WebView2Loader.dll"
  VERBATIM
)
