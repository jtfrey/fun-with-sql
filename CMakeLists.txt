cmake_minimum_required(VERSION 3.12)

#
# Define the project:
#
project(database
    VERSION 0.0.1
    DESCRIPTION "Fun with SQL"
    LANGUAGES C)

#
# We'll use standard GNU directory layouts:
#
include(GNUInstallDirs)

#
# Collect compile definitions:
#
set(COMPILE_DEFINITIONS "")

#
# We need support for getopt:
#
include(CheckSymbolExists)
check_symbol_exists(getopt_long "unistd.h" HAVE_GETOPT_LONG_UNISTD_H)
if (HAVE_GETOPT_LONG_UNISTD_H)
    list(APPEND COMPILE_DEFINITIONS "HAVE_GETOPT_LONG_UNISTD_H")
else()
    check_symbol_exists(getopt_long "getopt.h" HAVE_GETOPT_LONG_GETOPT_H)
    if (HAVE_GETOPT_LONG_GETOPT_H)
        list(APPEND COMPILE_DEFINITIONS "HAVE_GETOPT_LONG_GETOPT_H")
    else()
        message(FATAL "Could not find getopt_long() support.")
    endif()
endif()

#
# Check for necessary baseline headers:
#
include(CheckIncludeFile)
check_include_file(stdbool.h HAVE_STDBOOL_H)
if (HAVE_STDBOOL_H)
    list(APPEND COMPILE_DEFINITIONS "HAVE_STDBOOL_H")
endif()

#
# Check for the SQLite package:
#
find_package(SQLite3 REQUIRED)
include(CheckLibraryExists)
set(CMAKE_REQUIRED_INCLUDES ${SQLite3_INCLUDE_DIRS})
set(CMAKE_REQUIRED_LIBRARIES ${SQLite3_LIBRARIES})
check_symbol_exists(sqlite3_open_v2 "sqlite3.h" HAVE_SQLITE3_OPEN_V2)
if (HAVE_SQLITE3_OPEN_V2)
    list(APPEND COMPILE_DEFINITIONS "HAVE_SQLITE3_OPEN_V2")
endif()

#
# We want to build an executable from the source:
#
add_executable(dbmaster dbmaster.c)
target_compile_definitions(dbmaster PUBLIC ${COMPILE_DEFINITIONS})
target_link_libraries(dbmaster PRIVATE SQLite::SQLite3)
install(TARGETS dbmaster RUNTIME)
