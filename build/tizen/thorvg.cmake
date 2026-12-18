# DALi3 can embed a private ThorVG 1.x instance alongside EFL's 0.8.
OPTION(ENABLE_STATIC_THORVG "Embed and hide the ThorVG 1.x static archive" OFF)
SET(THORVG_PRIVATE_LDFLAGS "")
SET(THORVG_STATIC_SYMBOL_MAP "${CMAKE_CURRENT_LIST_DIR}/thorvg-static.map")
# Re-evaluate the SDK when reconfiguring the same build directory.
UNSET(__pkg_config_checked_THORVG CACHE)

IF(ENABLE_STATIC_THORVG)
  IF(NOT DALI_API_MAJOR EQUAL 3)
    MESSAGE(FATAL_ERROR "ENABLE_STATIC_THORVG requires DALI_API_MAJOR=3")
  ENDIF()
  IF(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    MESSAGE(FATAL_ERROR "ENABLE_STATIC_THORVG requires a Linux ELF target")
  ENDIF()

  # Missing or invalid static SDKs are errors; never fall back to shared ThorVG.
  PKG_CHECK_MODULES(THORVG REQUIRED "thorvg-1>=1.1.0")
  PKG_GET_VARIABLE(THORVG_ARCHIVE_DIR thorvg-1 libdir)
  SET(THORVG_ARCHIVE "${THORVG_ARCHIVE_DIR}/libthorvg.a")
  IF(NOT EXISTS "${THORVG_ARCHIVE}")
    MESSAGE(FATAL_ERROR "thorvg-1 static archive is missing: ${THORVG_ARCHIVE}")
  ENDIF()
  FILE(READ "${THORVG_ARCHIVE}" thorvg_archive_magic LIMIT 8 HEX)
  IF(NOT thorvg_archive_magic STREQUAL "213c617263683e0a")
    MESSAGE(FATAL_ERROR "thorvg-1 must provide a regular static archive")
  ENDIF()
  LIST(FIND THORVG_STATIC_LDFLAGS "${THORVG_ARCHIVE}" thorvg_archive_index)
  IF(thorvg_archive_index LESS 0)
    MESSAGE(FATAL_ERROR "thorvg-1.pc must link the absolute static archive path")
  ENDIF()

  SET(THORVG_CFLAGS ${THORVG_STATIC_CFLAGS})
  SET(THORVG_PRIVATE_LDFLAGS ${THORVG_STATIC_LDFLAGS})
  # The common flags are also used by plugins; only the adaptor owns the archive.
  SET(THORVG_LDFLAGS "")
  INCLUDE_DIRECTORIES(BEFORE ${THORVG_INCLUDE_DIRS})

  INCLUDE(CMakePushCheckState)
  INCLUDE(CheckCXXSourceCompiles)
  STRING(REPLACE "." ";" thorvg_version_parts "${THORVG_VERSION}")
  LIST(GET thorvg_version_parts 0 thorvg_major)
  LIST(GET thorvg_version_parts 1 thorvg_minor)
  LIST(GET thorvg_version_parts 2 thorvg_micro)
  CMAKE_PUSH_CHECK_STATE(RESET)
  SET(CMAKE_REQUIRED_INCLUDES ${THORVG_INCLUDE_DIRS})
  STRING(REPLACE ";" " " CMAKE_REQUIRED_FLAGS "${THORVG_STATIC_CFLAGS_OTHER}")
  SET(CMAKE_REQUIRED_DEFINITIONS -DTVG_STATIC)
  SET(CMAKE_REQUIRED_LIBRARIES ${THORVG_PRIVATE_LDFLAGS})
  UNSET(THORVG_STATIC_LINKS CACHE)
  CHECK_CXX_SOURCE_COMPILES("
    #include <thorvg.h>
    #if TVG_VERSION_MAJOR != ${thorvg_major} || TVG_VERSION_MINOR != ${thorvg_minor} || TVG_VERSION_MICRO != ${thorvg_micro}
    #error ThorVG header and package versions differ
    #endif
    int main()
    {
      const auto result = tvg::Initializer::init(0);
      auto shape = tvg::Shape::gen();
      tvg::Paint::rel(shape);
      tvg::Initializer::term();
      return result == tvg::Result::Success ? 0 : 1;
    }
  " THORVG_STATIC_LINKS)
  CMAKE_POP_CHECK_STATE()
  IF(NOT THORVG_STATIC_LINKS)
    MESSAGE(FATAL_ERROR "thorvg-1 static headers, archive or private dependencies do not link")
  ENDIF()
  SET(thorvg_support ON)
  SET(thorvg_support_ENABLED ON)
ELSE()
  CHECK_MODULE_AND_SET(THORVG thorvg thorvg_support)
  IF(THORVG_FOUND)
    INCLUDE_DIRECTORIES(BEFORE ${THORVG_INCLUDE_DIRS})
  ENDIF()
ENDIF()

FUNCTION(LINK_PRIVATE_THORVG TARGET_NAME)
  IF(ENABLE_STATIC_THORVG)
    # Hide only ThorVG; the adaptor's own visibility (e.g. ENABLE_EXPORTALL for
    # debug builds and UTCs) is left unchanged. --exclude-libs localizes the
    # archive definitions, and the version script localizes ThorVG inline and
    # template instances emitted by adaptor translation units.
    TARGET_COMPILE_DEFINITIONS(${TARGET_NAME} PRIVATE TVG_STATIC)
    SET_PROPERTY(TARGET ${TARGET_NAME} APPEND PROPERTY LINK_LIBRARIES ${THORVG_PRIVATE_LDFLAGS})
    # No -Wl,--no-undefined: the adaptor relies on libraries that are only
    # reachable through its dependencies (e.g. tizen-extension-client, ttrace).
    # THORVG_STATIC_LINKS above already verifies the archive's own dependencies.
    SET_PROPERTY(TARGET ${TARGET_NAME} APPEND PROPERTY LINK_DEPENDS "${THORVG_STATIC_SYMBOL_MAP}")
    SET_PROPERTY(TARGET ${TARGET_NAME} APPEND_STRING PROPERTY LINK_FLAGS
      " -Wl,--exclude-libs,libthorvg.a -Wl,--version-script=\"${THORVG_STATIC_SYMBOL_MAP}\"")
  ENDIF()
ENDFUNCTION()
