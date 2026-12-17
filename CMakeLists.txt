cmake_minimum_required(VERSION 3.21)
project(CurrencyConverter VERSION 0.5.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Network Sql Concurrent)

# All production modules live under src/; test programs use a separate tree.
file(GLOB_RECURSE app_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM app_sources "${CMAKE_CURRENT_SOURCE_DIR}/src/main.cpp")
# Object linkage keeps the Qt meta-object code and the embedded resource
# initializer available both to the real application and to UI tests.
add_library(currency_app STATIC ${app_sources})
target_compile_definitions(currency_app PUBLIC CURRENCY_CONVERTER_VERSION="${PROJECT_VERSION}")
qt_add_executable(
    CurrencyConverter
    src/main.cpp
    resources/currency.qrc
)
target_link_libraries(CurrencyConverter PRIVATE currency_app)
set_target_properties(CurrencyConverter PROPERTIES WIN32_EXECUTABLE ON)
target_link_libraries(currency_app PUBLIC Qt6::Widgets Qt6::Sql Qt6::Network Qt6::Concurrent)
option(CURRENCY_ENABLE_DBUS "Enable Linux desktop notifications over D-Bus" ON)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CURRENCY_ENABLE_DBUS)
    find_package(Qt6 QUIET COMPONENTS DBus)
    if(TARGET Qt6::DBus)
        target_link_libraries(currency_app PUBLIC Qt6::DBus)
        target_compile_definitions(currency_app PRIVATE CC_HAVE_DBUS)
        set(currency_dbus_enabled ON)
    endif()
endif()
foreach(source IN LISTS app_sources)
    get_filename_component(dir "${source}" DIRECTORY)
    list(APPEND source_dirs "${dir}")
endforeach()
list(REMOVE_DUPLICATES source_dirs)
target_include_directories(currency_app PUBLIC ${source_dirs})
if(MSVC)
    target_compile_options(currency_app PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:/utf-8>")
endif()

set(CPACK_PACKAGE_NAME "currency-converter")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_CONTACT "Currency Converter maintainers")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/dist")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Desktop currency converter with local rates and history")

if(WIN32)
    enable_language(RC)
    configure_file(packaging/icon.rc.in "${CMAKE_CURRENT_BINARY_DIR}/currency-icon.rc" @ONLY)
    target_sources(CurrencyConverter PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/currency-icon.rc")
    install(TARGETS CurrencyConverter RUNTIME DESTINATION ".")
    if(MSVC)
        # Portable ZIP: no interactive VC Redistributable installer required.
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ".")
        include(InstallRequiredSystemLibraries)
    endif()
    get_target_property(qmake_bin Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(qt_bin "${qmake_bin}" DIRECTORY)
    find_program(WINDEPLOYQT windeployqt HINTS "${qt_bin}" NO_DEFAULT_PATH REQUIRED)
    configure_file(packaging/deploy-windows.cmake.in deploy-windows.cmake @ONLY)
    install(SCRIPT "${CMAKE_CURRENT_BINARY_DIR}/deploy-windows.cmake")
    set(CPACK_GENERATOR ZIP)
    set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
    set(CPACK_PACKAGE_FILE_NAME "CurrencyConverter-${PROJECT_VERSION}-windows-${CMAKE_SYSTEM_PROCESSOR}")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    include(GNUInstallDirs)
    install(TARGETS CurrencyConverter RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES packaging/currency-converter.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
    install(FILES resources/icon.png DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps"
            RENAME currency-converter.png)
    set(CPACK_GENERATOR DEB)
    set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    set(CPACK_DEBIAN_PACKAGE_SECTION "utils")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    # Dynamically loaded Qt plugins are invisible to dpkg-shlibdeps.
    # Keep direct runtime requirements explicit even in stripped-down build
    # images without dpkg status metadata; t64 names are used by Ubuntu 24.04.
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libqt6widgets6 (>= ${Qt6_VERSION}) | libqt6widgets6t64 (>= ${Qt6_VERSION}), libqt6network6 (>= ${Qt6_VERSION}) | libqt6network6t64 (>= ${Qt6_VERSION}), libqt6concurrent6 (>= ${Qt6_VERSION}) | libqt6concurrent6t64 (>= ${Qt6_VERSION}), libqt6sql6-sqlite (>= ${Qt6_VERSION}), qt6-qpa-plugins (>= ${Qt6_VERSION}), ca-certificates")
    if(currency_dbus_enabled)
        string(APPEND CPACK_DEBIAN_PACKAGE_DEPENDS
            ", libqt6dbus6 (>= ${Qt6_VERSION}) | libqt6dbus6t64 (>= ${Qt6_VERSION})")
    endif()
endif()
include(CTest)
if(BUILD_TESTING)
    add_executable(
    test_deploy_resources
    tests/deploy_resources.cpp
    resources/currency.qrc
)
    target_link_libraries(test_deploy_resources PRIVATE currency_app)
    add_test(NAME deploy_resources_sqlite COMMAND test_deploy_resources)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Test)
    add_executable(test_validation tests/validation_tests.cpp)
    target_link_libraries(test_validation PRIVATE currency_app Qt6::Test)
    add_test(NAME validation COMMAND test_validation)
    add_executable(test_ui_smoke tests/ui_smoke.cpp)
    target_link_libraries(test_ui_smoke PRIVATE currency_app Qt6::Test)
    add_test(NAME ui_smoke COMMAND test_ui_smoke)
    set_tests_properties(deploy_resources_sqlite validation ui_smoke PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
endif()

include(CPack)
