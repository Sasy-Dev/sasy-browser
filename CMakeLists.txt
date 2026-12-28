cmake_minimum_required(VERSION 3.16)
project(sasy-browser VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(GTK3 REQUIRED gtk+-3.0)
pkg_check_modules(WEBKIT REQUIRED webkit2gtk-4.1)
pkg_check_modules(SOUP REQUIRED libsoup-3.0)
pkg_check_modules(SQLITE REQUIRED sqlite3)
pkg_check_modules(CRYPTO REQUIRED libcrypto)

add_executable(sasy-browser
    src/main.cpp
    src/utils.cpp
    src/json.cpp
    src/mini_css.cpp
    src/config.cpp
    src/db.cpp
    src/search.cpp
    src/live_search.cpp
    src/blocker.cpp
    src/userdata.cpp
    src/passwords.cpp
    src/site_prefs.cpp
    src/downloads.cpp
    src/notify.cpp
    src/local_ai.cpp
    src/extensions.cpp
    src/backup.cpp
    src/mini_engine.cpp
    src/mini_parser.cpp
    src/pages.cpp
    src/browser_theme.cpp
    src/browser_bridge.cpp
    src/browser_extra_pages.cpp
    src/browser_tabs.cpp
    src/browser_ui.cpp
)

target_include_directories(sasy-browser PRIVATE
    src
    ${GTK3_INCLUDE_DIRS}
    ${WEBKIT_INCLUDE_DIRS}
    ${SOUP_INCLUDE_DIRS}
    ${SQLITE_INCLUDE_DIRS}
    ${CRYPTO_INCLUDE_DIRS}
)

target_link_libraries(sasy-browser PRIVATE
    ${GTK3_LIBRARIES}
    ${WEBKIT_LIBRARIES}
    ${SOUP_LIBRARIES}
    ${SQLITE_LIBRARIES}
    ${CRYPTO_LIBRARIES}
)

target_compile_options(sasy-browser PRIVATE -Wall -Wextra -O2)

include(GNUInstallDirs)
install(TARGETS sasy-browser RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/sasy-browser.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/sasy-browser.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/io.github.sasydev.SasyBrowser.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)

set(CPACK_PACKAGE_NAME "sasy-browser")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Lightweight Dual-Engine Web Browser for Linux")
set(CPACK_PACKAGE_CONTACT "Sasy-Browser Project")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SECTION "web")
include(CPack)
