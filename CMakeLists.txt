cmake_minimum_required(VERSION 3.20)

set(COMPUTER_CENTER_VERSION "" CACHE STRING "Project version; auto-detected from a git tag (vX.Y.Z) when empty")
set(_cc_default_version "1.1.0")
set(_cc_version "${COMPUTER_CENTER_VERSION}")
if(_cc_version STREQUAL "")
	find_package(Git QUIET)
	if(Git_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
		execute_process(
			COMMAND ${GIT_EXECUTABLE} describe --tags --exact-match HEAD
			WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
			OUTPUT_VARIABLE _cc_version
			ERROR_QUIET
			OUTPUT_STRIP_TRAILING_WHITESPACE
		)
	endif()
endif()
string(REGEX MATCH "[0-9]+(\\.[0-9]+)*" _cc_version "${_cc_version}")
if(_cc_version STREQUAL "")
	set(_cc_version "${_cc_default_version}")
endif()

project(computer-center VERSION ${_cc_version} DESCRIPTION "System overview, sensors and disk analysis for the Linux desktop" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
option(COMPUTER_CENTER_WERROR "Treat compiler warnings as errors" OFF)
option(COMPUTER_CENTER_BUILD_TESTS "Build the tests" ON)

# polkit only reads actions below /usr/share, so /usr is the useful default
if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
	set(CMAKE_INSTALL_PREFIX "/usr" CACHE PATH "Installation prefix" FORCE)
endif()
include(GNUInstallDirs)
find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
find_package(SDL3 REQUIRED CONFIG)
find_package(nlohmann_json 3.9 REQUIRED)
pkg_check_modules(DBUS REQUIRED IMPORTED_TARGET dbus-1)

add_library(cc_warnings INTERFACE)
target_compile_options(cc_warnings INTERFACE
	-Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor -Woverloaded-virtual -Wformat=2)
if(COMPUTER_CENTER_WERROR)
	target_compile_options(cc_warnings INTERFACE -Werror)
endif()

set(CC_HELPER_INSTALL_DIR "${CMAKE_INSTALL_FULL_LIBEXECDIR}/computer-center")
set(CC_HELPER_PATH "${CC_HELPER_INSTALL_DIR}/computer-center-helper")

file(GLOB_RECURSE CC_CORE_SOURCES CONFIGURE_DEPENDS
	src/collectors/*.cpp src/models/*.cpp src/platform/*.cpp src/recording/*.cpp src/sensors/*.cpp
	src/storage/*.cpp src/sysinfo/*.cpp src/utils/*.cpp
)
add_library(cc_core STATIC ${CC_CORE_SOURCES} src/app/cli.cpp src/app/config.cpp src/app/history_store.cpp src/app/sampler.cpp src/app/state.cpp)
target_include_directories(cc_core PUBLIC src)
target_link_libraries(cc_core
	PUBLIC Threads::Threads
	PRIVATE PkgConfig::DBUS nlohmann_json::nlohmann_json ${CMAKE_DL_LIBS} cc_warnings
)
target_compile_definitions(cc_core
	PUBLIC COMPUTER_CENTER_VERSION="${PROJECT_VERSION}"
	PRIVATE COMPUTER_CENTER_HELPER_PATH="${CC_HELPER_PATH}"
)
file(GLOB_RECURSE CC_UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/pages/*.cpp)
add_library(cc_ui STATIC ${CC_UI_SOURCES})
target_link_libraries(cc_ui PUBLIC cc_core SDL3::SDL3 PRIVATE cc_warnings)

file(GLOB CC_APP_SOURCES CONFIGURE_DEPENDS src/app/app*.cpp src/app/settings*.cpp src/main.cpp)
add_executable(computer-center ${CC_APP_SOURCES})
target_link_libraries(computer-center PRIVATE cc_ui cc_core cc_warnings)
add_executable(computer-center-helper helper/main.cpp)
target_link_libraries(computer-center-helper PRIVATE cc_warnings)
configure_file(packaging/polkit/io.github.lukasbecvar.computer-center.policy.in io.github.lukasbecvar.computer-center.policy @ONLY)
install(TARGETS computer-center RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS computer-center-helper RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/computer-center)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.lukasbecvar.computer-center.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
install(FILES packaging/desktop/computer-center.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# no dash in the name: KDE shortens unknown names at dashes and would show the "computer" icon of its theme
install(FILES packaging/icons/computercenter.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES packaging/icons/computercenter-symbolic.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/symbolic/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME copyright)
find_program(GZIP_PROGRAM gzip)
if(GZIP_PROGRAM)
	set(COMPUTER_CENTER_MAN ${CMAKE_CURRENT_BINARY_DIR}/computer-center.1.gz)
	add_custom_command(OUTPUT ${COMPUTER_CENTER_MAN}
		COMMAND ${GZIP_PROGRAM} -9nc ${CMAKE_CURRENT_SOURCE_DIR}/packaging/man/computer-center.1 > ${COMPUTER_CENTER_MAN} DEPENDS packaging/man/computer-center.1 VERBATIM)
	add_custom_target(computer-center-man ALL DEPENDS ${COMPUTER_CENTER_MAN})
else()
	set(COMPUTER_CENTER_MAN packaging/man/computer-center.1)
endif()
install(FILES ${COMPUTER_CENTER_MAN} DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)

include(CTest)
if(BUILD_TESTING AND COMPUTER_CENTER_BUILD_TESTS)
	find_package(GTest REQUIRED)
	add_subdirectory(tests)
endif()

set(CPACK_PACKAGE_NAME "computer-center")
set(CPACK_PACKAGE_VENDOR "Computer Center")
set(CPACK_PACKAGE_CONTACT "Computer Center <https://github.com/lukasbecvar/computer-center>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_DESCRIPTION "Shows CPU, memory, disks, temperatures, hardware and the operating
system in one window, with history, space analysis and SMART data.
It only reads and runs without administrator rights.")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/lukasbecvar/computer-center")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_STRIP_FILES ON)
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Computer Center <noreply@github.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "smartmontools, dmidecode, pkexec | policykit-1, hwdata, xdg-utils")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_RPM_PACKAGE_LICENSE "MIT")
set(CPACK_RPM_PACKAGE_GROUP "Applications/System")
set(CPACK_RPM_PACKAGE_RECOMMENDS "smartmontools, dmidecode, polkit, hwdata, xdg-utils")
set(CPACK_RPM_PACKAGE_AUTOREQ ON)
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
# directories owned by other packages
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION
	/usr/share/icons /usr/share/icons/hicolor /usr/share/icons/hicolor/scalable /usr/share/icons/hicolor/scalable/apps
	/usr/share/icons/hicolor/symbolic /usr/share/icons/hicolor/symbolic/apps
	/usr/share/applications /usr/share/doc /usr/share/man /usr/share/man/man1 /usr/share/polkit-1 /usr/share/polkit-1/actions /usr/libexec)
set(CPACK_GENERATOR "")
include(CPack)
