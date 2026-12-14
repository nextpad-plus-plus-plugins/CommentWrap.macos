cmake_minimum_required(VERSION 3.20)

# Universal binary for macOS 11+, the same floor as Nextpad++ itself.
# Both must be set before project().
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")

project(CommentWrap VERSION 1.0.0 LANGUAGES CXX OBJCXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# The wrapping logic, shared by the plugin and the tests.
set(CW_CORE_SOURCES
    src/core/CommentWrapCore.cpp
    src/core/IniSettings.cpp
    src/core/LanguageCommentStyle.cpp
    src/core/ScintillaUtils.cpp
    src/core/StringUtils.cpp
    src/core/Wrapper.cpp
)

# The plugin. The host loads plugins/<Folder>/<Folder>.dylib, so the file
# must be named exactly CommentWrap.dylib.
add_library(CommentWrap SHARED src/Plugin.mm ${CW_CORE_SOURCES})
# vendor/ holds the host's plugin interface header and Scintilla/Lexilla
# headers, unmodified.
target_include_directories(CommentWrap PRIVATE vendor src)
target_compile_options(CommentWrap PRIVATE -Wall -Wextra -fvisibility=hidden -fobjc-arc)
target_link_libraries(CommentWrap PRIVATE "-framework Cocoa")
set_target_properties(CommentWrap PROPERTIES PREFIX "" SUFFIX ".dylib")
# Plugins Admin reads the installed version from the dylib's current_version.
target_link_options(CommentWrap PRIVATE "-Wl,-current_version,${PROJECT_VERSION}")

# cmake --install build: copies the plugin into Nextpad++. Quit the editor first.
install(TARGETS CommentWrap
        DESTINATION "$ENV{HOME}/Library/Application Support/Nextpad++/plugins/CommentWrap")

# Core tests (pure C++, no host needed): ctest --test-dir build
# The second build runs the same tests under UndefinedBehaviorSanitizer.
# (AddressSanitizer hangs on the development Mac; for heap overruns run
# DYLD_INSERT_LIBRARIES=/usr/lib/libgmalloc.dylib build/cw-core-tests.)
enable_testing()
foreach(variant IN ITEMS cw-core-tests cw-core-tests-ubsan)
    add_executable(${variant} tests/test_core.cpp ${CW_CORE_SOURCES})
    target_include_directories(${variant} PRIVATE vendor src)
    target_compile_options(${variant} PRIVATE -Wall -Wextra)
    set_target_properties(${variant} PROPERTIES OSX_ARCHITECTURES "${CMAKE_HOST_SYSTEM_PROCESSOR}")
    add_test(NAME ${variant} COMMAND ${variant})
endforeach()
target_compile_options(cw-core-tests-ubsan PRIVATE -fsanitize=undefined -fno-sanitize-recover=undefined -g)
target_link_options(cw-core-tests-ubsan PRIVATE -fsanitize=undefined)
