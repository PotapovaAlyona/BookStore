cmake_minimum_required(VERSION 3.16)

project(BookStore LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

file(GLOB_RECURSE BOOKSTORE_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)

file(GLOB_RECURSE BOOKSTORE_HEADERS
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
)

add_executable(BookStore
    ${BOOKSTORE_SOURCES}
    ${BOOKSTORE_HEADERS}
)

target_include_directories(BookStore PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(BookStore PRIVATE
    Qt6::Widgets
)

target_compile_options(BookStore PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

include(GNUInstallDirs)

install(TARGETS BookStore
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "bookstore")
set(CPACK_PACKAGE_VERSION "1.0.1")
set(CPACK_PACKAGE_CONTACT "BookStore")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Учёт технической литературы")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_PACKAGE_FILE_NAME "BookStore_1.0.1_amd64")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "BookStore")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)

include(CPack)

