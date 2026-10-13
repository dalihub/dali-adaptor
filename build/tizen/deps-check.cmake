INCLUDE( common.cmake )

# Options
#           OPTION, VARIABLE, LIST_OF_VALUES, DESCRIPTION
ARG_ENABLE( ENABLE_EXPORTALL enable_exportall 1 "Enables the exporting of all the symbols in the library" )
ARG_ENABLE( ENABLE_DEBUG enable_debug ${ENABLE_VAL} "Turns on debugging" )
ARG_ENABLE( ENABLE_SHADERBINCACHE enable_shaderbincache ${ENABLE_VAL} "Enables shader binary cache" )
ARG_ENABLE( ENABLE_NETWORK_LOGGING enable_network_logging ${ENABLE_VAL} "Enables network for debug tool" )

# Currently, dali-adaptor requires appfw on Tizen
# and does not require it on Ubuntu.
# So we should be able to enable/disable this option for dali-adaptor.
ARG_ENABLE( ENABLE_APPFW enable_appfw ${ENABLE_VAL} "Builds with Tizen App framework libraries, off by default" )

# Tizen Profile option
ARG_ENABLE( ENABLE_PROFILE enable_profile "${ENABLE_VAL};UBUNTU" "Select the variant of tizen" )

# Graphics Backend option
ARG_ENABLE( ENABLE_GRAPHICS_BACKEND enable_graphics_backend "${ENABLE_VAL}" "Select the graphics backend to use (DYNAMIC/GLES/VULKAN)" )
ARG_ENABLE( ENABLE_VULKAN enable_vulkan "${ENABLE_VAL}" "Enables Vulkan build (Deprecated)") # Keep for backwards compatibility

# Tizen Major version
ARG_ENABLE( ENABLE_TIZEN_MAJOR_VERSION enable_tizen_major_version "${ENABLE_VAL};0" "Specify the Tizen Major version for backwards compatibility" )

ARG_ENABLE( ENABLE_FEEDBACK enable_feedback 1 "Enable feedback plugin" )
ARG_ENABLE( ENABLE_APPMODEL enable_appmodel 1 "Enable appmodel" )

ARG_ENABLE( ENABLE_WAYLAND enable_wayland "${ENABLE_VAL}" "Build on Wayland" )
ARG_ENABLE( ENABLE_RENAME_SO enable_rename_so "${ENABLE_VAL};1" "Specify whether so file is renamed or not" )
ARG_ENABLE( ENABLE_COVERAGE enable_coverage "${ENABLE_VAL}" "Enables coverage" )

# help option
ARG_ENABLE( PRINT_HELP print_help "${ENABLE_VAL}" "Prints help" )

IF( print_help )
  MESSAGE( STATUS ${HELP_ENABLES} )
  EXIT()
ENDIF()

IF( NOT enable_profile )
  IF( ANDROID )
    SET( enable_profile ANDROID )
  ELSE()
    SET( enable_profile UBUNTU )
  ENDIF()
ENDIF()

# Test for profile and exit if something wrong
SET( VALID_PROFILES TIZEN UBUNTU ANDROID WINDOWS MACOS LIBUV_X11 GLIB_X11)
LIST( FIND VALID_PROFILES ${enable_profile} RESULT )
IF( RESULT EQUAL -1 )
  MESSAGE( FATAL_ERROR "Invalid profile '${enable_profile}'. Valid profiles: ${VALID_PROFILES}" )
ENDIF()

# Defines profile specific variable
SET( ${enable_profile}_PROFILE 1 )

IF( LIBUV_X11_PROFILE OR GLIB_X11_PROFILE )
  SET( X11_REQUIRED 1 )
ENDIF()

IF( UBUNTU_PROFILE OR MACOS_PROFILE OR X11_REQUIRED )
  SET( DESKTOP_PROFILE 1 )
ELSE()
  SET( DEVICE_PROFILE 1 )
ENDIF()

IF( NOT enable_graphics_backend )
  IF( ANDROID_PROFILE OR MACOS_PROFILE OR WINDOWS_PROFILE )
    SET( enable_graphics_backend GLES )
  ELSE()
    SET( enable_graphics_backend DYNAMIC )
  ENDIF()
ENDIF()

IF(enable_vulkan AND NOT MACOS_PROFILE AND NOT WINDOWS_PROFILE )
  SET(enable_graphics_backend VULKAN)
ENDIF()

# Test for graphics backend and exit if something wrong
SET( VALID_GRAPHICS_BACKENDS VULKAN GLES DYNAMIC)
LIST( FIND VALID_GRAPHICS_BACKENDS ${enable_graphics_backend} RESULT_GRAPHICS_BACKEND )
IF( RESULT_GRAPHICS_BACKEND EQUAL -1 )
  MESSAGE( FATAL_ERROR "Invalid graphics backend!" )
ENDIF()

# TODO check what version we really need for Android
IF( ANDROID_PROFILE )
  SET( FREETYPE_REQUIRED 6.16.0 )
  SET( FREETYPE_BITMAP_SUPPORT_VERSION 6.16.0 )
ELSE()
  SET( FREETYPE_REQUIRED 9.16.3 )
  SET( FREETYPE_BITMAP_SUPPORT_VERSION 17.1.11 )
ENDIF()

# checking all possibly used modules (required and optionals)
CHECK_MODULE_AND_SET( EXIF exif exif_available )
CHECK_MODULE_AND_SET( FREETYPE freetype2>=${FREETYPE_REQUIRED} freetype_available )
CHECK_MODULE_AND_SET( FREETYPE_BITMAP_SUPPORT freetype2>=${FREETYPE_BITMAP_SUPPORT_VERSION} freetype_bitmap_support)
CHECK_MODULE_AND_SET( FONTCONFIG fontconfig fontconfig_available )
CHECK_MODULE_AND_SET( PNG libpng [] )
CHECK_MODULE_AND_SET( WEBP libwebp webp_available )
CHECK_MODULE_AND_SET( WEBP_DEMUX libwebpdemux [] )
CHECK_MODULE_AND_SET( LIBEXIF libexif [] )
CHECK_MODULE_AND_SET( LIBDRM libdrm [] )
CHECK_MODULE_AND_SET( HARFBUZZ harfbuzz [] )
CHECK_MODULE_AND_SET( HYPHEN libhyphen [] )
CHECK_MODULE_AND_SET( FRIBIDI fribidi [] )
CHECK_MODULE_AND_SET( CAIRO cairo [] )
CHECK_MODULE_AND_SET( EVAS evas [] )
CHECK_MODULE_AND_SET( TTRACE ttrace ENABLE_TTRACE )
CHECK_MODULE_AND_SET( ECORE ecore [] )
CHECK_MODULE_AND_SET( ECORE_IPC ecore-ipc [] )
# IMF: ECORE → ecore-imf, TCORE → tizen-core-imf
IF( USE_TCORE_BACKEND )
  CHECK_MODULE_AND_SET( TIZEN_CORE_IMF tizen-core-imf tizen_core_imf_available )
  IF( NOT tizen_core_imf_available )
    MESSAGE( FATAL_ERROR "TCORE backend requires tizen-core-imf. Please install tizen-core-imf development package." )
  ENDIF()
ELSE()
  CHECK_MODULE_AND_SET( ECORE_IMF ecore-imf [] )
ENDIF()
CHECK_MODULE_AND_SET( TPKP_CURL tpkp-curl tpkp_curl_available )
CHECK_MODULE_AND_SET( UTILX utilX utilx_available )
CHECK_MODULE_AND_SET( DLOG dlog dlog_available )
CHECK_MODULE_AND_SET( TTS tts [] )
CHECK_MODULE_AND_SET( VCONF vconf [] )
CHECK_MODULE_AND_SET( LIBUV libuv [] )
CHECK_MODULE_AND_SET( GLIB glib-2.0 [] )
CHECK_MODULE_AND_SET( GIO gio-2.0 gio_available )
CHECK_MODULE_AND_SET( X11 x11 [] )
CHECK_MODULE_AND_SET( XCB x11-xcb [] )
CHECK_MODULE_AND_SET( XDAMAGE xdamage [] )
CHECK_MODULE_AND_SET( XFIXES xfixes [] )
CHECK_MODULE_AND_SET( XINPUT xi [] )
CHECK_MODULE_AND_SET( XRENDER xrender [] )
CHECK_MODULE_AND_SET( CAPI_SYSTEM_INFO capi-system-info [] )
CHECK_MODULE_AND_SET( CAPI_SYSTEM_SENSOR capi-system-sensor capi_system_sensor_support )
CHECK_MODULE_AND_SET( CAPI_SYSTEM_SYSTEM_SETTINGS capi-system-system-settings [] )
CHECK_MODULE_AND_SET( CAPI_APPFW_APPLICATION capi-appfw-application [] )
IF( USE_TCORE_BACKEND )
  CHECK_MODULE_AND_SET( COMPONENT_BASED_CORE_BASE component-based-core-base-tcore [] )
ELSE()
  CHECK_MODULE_AND_SET( COMPONENT_BASED_CORE_BASE component-based-core-base [] )
ENDIF()
CHECK_MODULE_AND_SET( ELEMENTARY elementary [] )
CHECK_MODULE_AND_SET( BUNDLE bundle [] )
IF( USE_TCORE_BACKEND )
  CHECK_MODULE_AND_SET( SCREEN_CONNECTOR_PROVIDER screen_connector_provider_tcore [] )
ELSE()
  CHECK_MODULE_AND_SET( SCREEN_CONNECTOR_PROVIDER screen_connector_provider [] )
ENDIF()

IF(NOT DEFINED APP_CORE_UI_CPP_PKG)
  # Fallback: keep old behavior if the variable was not set by the caller.
  IF(USE_TCORE_BACKEND)
    SET(APP_CORE_UI_CPP_PKG "app-core-tcore-cpp")
  ELSE()
    SET(APP_CORE_UI_CPP_PKG "app-core-ui-cpp")
  ENDIF()
ENDIF()

CHECK_MODULE_AND_SET( CAPI_APP_CORE_UI_CPP ${APP_CORE_UI_CPP_PKG} [] )
CHECK_MODULE_AND_SET( CAPI_APP_COMMON appcore-common [] )
# Widget base package differs by backend:
# - TCORE: appcore-widget-base-tcore
# - ECORE: appcore-widget-base (provides widget_base.h)
IF( USE_TCORE_BACKEND )
  SET(APPFW_WIDGET_BASE_PKG "appcore-widget-base-tcore")
ELSE()
  SET(APPFW_WIDGET_BASE_PKG "appcore-widget-base")
ENDIF()
CHECK_MODULE_AND_SET( CAPI_APPFW_WIDGET_BASE ${APPFW_WIDGET_BASE_PKG} [] )
CHECK_MODULE_AND_SET( CAPI_APPFW_COMMON capi-appfw-app-common [] )
CHECK_MODULE_AND_SET( CAPI_APPFW_CONTROL capi-appfw-app-control [] )

CHECK_MODULE_AND_SET( DALICORE ${core_name} [] )

# Check tizen-core and tizen-core-wl dependencies only for the TCORE backend.
IF( USE_TCORE_BACKEND )
  CHECK_MODULE_AND_SET( TIZEN_CORE tizen-core tizen_core_available )
  CHECK_MODULE_AND_SET( TIZEN_CORE_WL tizen-core-wl tizen_core_wl_available )
  IF( NOT tizen_core_available OR NOT tizen_core_wl_available )
    MESSAGE( FATAL_ERROR "TCORE backend requires tizen-core and tizen-core-wl. Please install tizen-core and tizen-core-wl development packages." )
  ENDIF()
ENDIF()

CHECK_MODULE_AND_SET( THORVG thorvg thorvg_support )

# A GLES-only build neither compiles nor links the Vulkan backend, so the
# vulkan/glslang/SPIRV-Tools packages must not be required in that configuration.
IF(enable_graphics_backend STREQUAL "GLES")
  SET(VULKAN_ENABLED OFF)
  SET(GLSLANG_ENABLED OFF)
  SET(SPIRVTOOLS_ENABLED OFF)
ELSE()
  CHECK_MODULE_AND_SET( VULKAN vulkan VULKAN )
  IF(VULKAN_ENABLED)
    CHECK_MODULE_AND_SET( GLSLANG glslang GLSLANG )
    CHECK_MODULE_AND_SET( SPIRVTOOLS SPIRV-Tools SPIRVTOOLS )
  ELSE()
    FIND_PACKAGE(Vulkan)
    IF(Vulkan_FOUND)
      SET(VULKAN_ENABLED ON)
      SET(GLSLANG_ENABLED ON)
      SET(SPIRVTOOLS_ENABLED ON)
    ELSE()
      SET(GLSLANG_ENABLED OFF)
      SET(SPIRVTOOLS_ENABLED OFF)
      SET(enable_graphics_backend GLES)
    ENDIF()
  ENDIF()
ENDIF()

CHECK_MODULE_AND_SET( OPENGLES20 glesv2 [] )
CHECK_MODULE_AND_SET( EGL egl [] )

IF( thorvg_support )
  SET( THORVG_VERSION ${THORVG_VERSION_STRING} )
  ADD_DEFINITIONS( -DTHORVG_SUPPORT )
  IF( THORVG_VERSION VERSION_LESS "1.0.0" )
    ADD_DEFINITIONS( -DTHORVG_VERSION_0 )
  ELSE()
    ADD_DEFINITIONS( -DTHORVG_VERSION_1 )
  ENDIF()
ELSE()
  SET( THORVG_VERSION OFF )
ENDIF()

# Prefer the Tizen API when available, including on non-Tizen profiles.
# Otherwise use upstream libheif on any profile, including Tizen.
SET( HEIF_DECODER_BACKEND STUB )
PKG_CHECK_MODULES( HEIF QUIET heif )
IF( HEIF_FOUND )
  SET( HEIF_DECODER_BACKEND TIZEN )
ELSE()
  # The upstream decoder uses transformation-property APIs introduced in libheif 1.17.
  PKG_CHECK_MODULES( HEIF QUIET libheif>=1.17.0 )
  IF( HEIF_FOUND )
    SET( HEIF_DECODER_BACKEND LIBHEIF )
  ENDIF()
ENDIF()

IF( NOT HEIF_DECODER_BACKEND STREQUAL "STUB" )
  SET( ENABLE_HEIF_LOADER ON )
  ADD_DEFINITIONS( -DHEIF_LOADER_ENABLED )
ELSE()
  SET( ENABLE_HEIF_LOADER OFF )
ENDIF()
MESSAGE( STATUS "HEIF decoder backend: ${HEIF_DECODER_BACKEND}" )

IF( ANDROID_PROFILE )
  INCLUDE_DIRECTORIES( ${ANDROID_NDK} )
  INCLUDE_DIRECTORIES( ${ANDROID_NDK}/sources )
  INCLUDE_DIRECTORIES( ${ANDROID_NDK}/sources/android )
  INCLUDE_DIRECTORIES( ${ANDROID_NDK}/sources/android/native_app_glue )
  INCLUDE_DIRECTORIES( ${CMAKE_SYSROOT}/usr )
  INCLUDE_DIRECTORIES( ${CMAKE_SYSROOT}/usr/include/android )
ENDIF()

IF( enable_wayland )
# The window backend references tizen_policy_interface and tizen_display_policy_interface.
  IF( USE_TCORE_BACKEND )
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    PKG_CHECK_MODULES(TIZEN_EXTENSION_CLIENT REQUIRED tizen-extension-client)
    PKG_CHECK_MODULES(WAYLAND tizen-core-wl tizen-core egl wayland-egl wayland-egl-tizen wayland-client>=1.2.0 input-method-client xkbcommon libtbm tizen-extension-client )
else()
    PKG_CHECK_MODULES(WAYLAND tizen-core-wl tizen-core egl wayland-egl wayland-egl-tizen wayland-client>=1.2.0 input-method-client xkbcommon libtbm )
endif()
  ELSE()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    PKG_CHECK_MODULES(TIZEN_EXTENSION_CLIENT REQUIRED tizen-extension-client)
    PKG_CHECK_MODULES(WAYLAND ecore-wl2 egl wayland-egl wayland-egl-tizen wayland-client>=1.2.0 input-method-client xkbcommon libtbm tizen-extension-client )
else()
    PKG_CHECK_MODULES(WAYLAND ecore-wl2 egl wayland-egl wayland-egl-tizen wayland-client>=1.2.0 input-method-client xkbcommon libtbm )
endif()
  ENDIF()
  SET(WAYLAND 1)
ELSE()
  CHECK_MODULE_AND_SET( ECORE_X ecore-x DALI_USE_ECORE_X11 [] )
  CHECK_MODULE_AND_SET( X11 x11 DALI_USE_X11 [] )
ENDIF()

CHECK_MODULE_AND_SET( WAYLAND_EXTENSION xdg-shell-client text-client input-method-client [] )

# GBM allocates the CPU-mappable dma_bufs that back NativeImageQueue on the
# ubuntu-x11 backend, the only one that uses it. Optional: without it the queue
# reports itself unsupported, rather than falling back on a mechanism that would
# behave differently from the target.
IF( UBUNTU_PROFILE )
  CHECK_MODULE_AND_SET( GBM gbm DALI_USE_GBM [] )
  IF( DALI_USE_GBM )
    ADD_DEFINITIONS( -DDALI_USE_GBM )
  ELSE()
    MESSAGE( STATUS "gbm not found: NativeImageQueue offscreen rendering will be unavailable" )
  ENDIF()
ENDIF()

# BUILD CONDITIONS
IF( webp_available )
  SET(DALI_WEBP_AVAILABLE 1)
  ADD_DEFINITIONS( -DDALI_WEBP_AVAILABLE )
ENDIF()

ADD_DEFINITIONS( -DPLATFORM_TIZEN )

IF( DEVICE_PROFILE )
  CHECK_MODULE_AND_SET( CYNARA_CLIENT cynara-client cynara_client_available )
  CHECK_MODULE_AND_SET( CYNARA_CREDS_SELF cynara-creds-self cynara_creds_self_available )
  IF( cynara_client_available AND cynara_creds_self_available )
    ADD_DEFINITIONS( -DDALI_PRIVILEGE_CHECK_AVAILABLE )
  ENDIF()
ENDIF()

IF( enable_debug )
  ADD_DEFINITIONS( -DDEBUG_ENABLED )
  SET( ENABLE_EXPORTALL ON )
ENDIF()

IF( NOT ${ENABLE_EXPORTALL} )
  ADD_DEFINITIONS( "-fvisibility=hidden -DHIDE_DALI_INTERNALS" )
ENDIF()

IF( enable_shaderbincache )
  ADD_DEFINITIONS( -DSHADERBIN_CACHE_ENABLED )
ENDIF()

IF( enable_network_logging )
  ADD_DEFINITIONS( -DNETWORK_LOGGING_ENABLED )
ENDIF()

IF( capi_system_sensor_support AND (NOT UBUNTU_PROFILE) )
  ADD_DEFINITIONS( -DCAPI_SYSTEM_SENSOR_SUPPORT )
ENDIF()

IF( enable_appfw AND (enable_tizen_major_version EQUAL 3) )
  ADD_DEFINITIONS( -DWIDGET_AVAILABLE )
ENDIF()

IF( freetype_bitmap_support )
  ADD_DEFINITIONS( -DFREETYPE_BITMAP_SUPPORT )
ENDIF()

IF( ENABLE_COVERAGE OR "$ENV{CXXFLAGS}" MATCHES --coverage )
  ADD_COMPILE_OPTIONS( --coverage )
  SET(ENABLE_COVERAGE ON)
  SET(COVERAGE --coverage)
ENDIF()

# The data directories come from -D (cached, so a re-run of cmake inside the
# build directory keeps them even if the environment changed since) or,
# failing that, from the environment.
IF( NOT DALI_DATA_RW_DIR AND DEFINED ENV{DALI_DATA_RW_DIR} )
  SET( DALI_DATA_RW_DIR $ENV{DALI_DATA_RW_DIR} )
ENDIF()
IF( DALI_DATA_RW_DIR )
  SET( dataReadWriteDir ${DALI_DATA_RW_DIR} )
ELSE()
  SET( dataReadWriteDir ${CMAKE_INSTALL_PREFIX}/share/${DALI_DATA_DIR_NAME}/ )
ENDIF()

IF( NOT DALI_DATA_RO_DIR AND DEFINED ENV{DALI_DATA_RO_DIR} )
  SET( DALI_DATA_RO_DIR $ENV{DALI_DATA_RO_DIR} )
ENDIF()
IF( DALI_DATA_RO_DIR )
  SET( dataReadOnlyDir ${DALI_DATA_RO_DIR} )
ELSE()
  SET( dataReadOnlyDir ${CMAKE_INSTALL_PREFIX}/share/${DALI_DATA_DIR_NAME}/ )
ENDIF()

IF( DEFINED ENV{TIZEN_PLATFORM_CONFIG_SUPPORTED} )
  SET( tizenPlatformConfigSupported $ENV{TIZEN_PLATFORM_CONFIG_SUPPORTED} )
  SET( TIZEN_PLATFORM_CONFIG_SUPPORTED_LOGMSG "YES" )
ELSE()
  SET( tizenPlatformConfigSupported 0 )
  SET( TIZEN_PLATFORM_CONFIG_SUPPORTED_LOGMSG "NO" )
ENDIF()

IF( DEFINED ENV{FONT_CONFIGURATION_FILE} )
  SET( fontConfigurationFile $ENV{FONT_CONFIGURATION_FILE} )
ENDIF()

IF( DESKTOP_PROFILE )
  SET( cachePath $ENV{HOME} )
ELSEIF(ANDROID_PROFILE)
  SET( cachePath ${CMAKE_INSTALL_PREFIX}/share/${DALI_DATA_DIR_NAME}/.cache )
ELSE()
  SET( cachePath /home/owner )
ENDIF()

IF( enable_appfw AND (enable_tizen_major_version GREATER_EQUAL 8) )
  ADD_DEFINITIONS( -DUI_THREAD_AVAILABLE )
ENDIF()

IF( enable_appfw )
  ADD_DEFINITIONS( -DUSE_APPFW -DCOMPONENT_APPLICATION_SUPPORT)
ENDIF()

#######################################################

ADD_DEFINITIONS( -DDALI_PROFILE_${enable_profile})
SET( DALI_PROFILE_CFLAGS -DDALI_PROFILE_${enable_profile} )

# Platforms with highp shader support can use vector based text
IF( NOT DEFINED ENABLE_VECTOR_BASED_TEXT_RENDERING )
  SET(ENABLE_VECTOR_BASED_TEXT_RENDERING ON)
ENDIF()

IF( ENABLE_VECTOR_BASED_TEXT_RENDERING )
  ADD_DEFINITIONS( "-DENABLE_VECTOR_BASED_TEXT_RENDERING" )
ENDIF()

CONDITIONAL( WAYLAND enable_wayland )

# set lowercase profile name
STRING( REPLACE "_" "-" PROFILE_DASH ${ENABLE_PROFILE})
STRING( TOLOWER ${PROFILE_DASH} PROFILE_LCASE )

##########################################################
# Default CFLAGS of packages
#
SET( DALI_CFLAGS
  ${DALI_ADAPTOR_CFLAGS}
  ${DALICORE_CFLAGS}
  ${OPENGLES20_CFLAGS}
  ${FREETYPE_CFLAGS}
  ${FONTCONFIG_CFLAGS}
  ${CAIRO_CFLAGS}
  ${THORVG_CFLAGS}
  ${PNG_CFLAGS}
  ${HEIF_CFLAGS}
  ${WEBP_CFLAGS}
  ${WEBP_DEMUX_CFLAGS}
  ${DLOG_CFLAGS}
  ${VCONF_CFLAGS}
  ${EXIF_CFLAGS}
  ${MMFSOUND_CFLAGS}
  ${TTS_CFLAGS}
  ${CAPI_SYSTEM_SENSOR_CFLAGS}
  ${LIBDRM_CFLAGS}
  ${LIBEXIF_CFLAGS}
  ${UTILX_CFLAGS}
  ${VULKAN_CFLAGS}
  ${GIO_CFLAGS}
  -Wall
)

IF (NOT APPLE)
  # Default set of linked libraries
  SET( DALI_LDFLAGS
    ${DALICORE_LDFLAGS}
    ${OPENGLES20_LDFLAGS}
    ${FREETYPE_LDFLAGS}
    ${FONTCONFIG_LDFLAGS}
    ${CAIRO_LDFLAGS}
    ${THORVG_LDFLAGS}
    ${PNG_LDFLAGS}
    ${HEIF_LDFLAGS}
    ${WEBP_LDFLAGS}
    ${WEBP_DEMUX_LDFLAGS}
    ${DLOG_LDFLAGS}
    ${VCONF_LDFLAGS}
    ${EXIF_LDFLAGS}
    ${TTS_LDFLAGS}
    ${CAPI_SYSTEM_SENSOR_LDFLAGS}
    ${LIBDRM_LDFLAGS}
    ${LIBEXIF_LDFLAGS}
    ${LIBCRYPTO_LDFLAGS}
    ${HARFBUZZ_LDFLAGS}
    ${UTILX_LDFLAGS}
    ${GIO_LDFLAGS}
    -lgif
    -lturbojpeg
    -ljpeg
  )

if( NOT ANDROID_PROFILE )
  SET( DALI_LDFLAGS ${DALI_LDFLAGS}
    -lhyphen
  )
ENDIF()

ENDIF()

# Android includes pthread with android lib
IF( NOT ANDROID_PROFILE )
  SET( DALI_LDFLAGS ${DALI_LDFLAGS}
    -lpthread
  )
ENDIF()

# You need to include manually private and Android libs deps in order to link for Android
IF( ANDROID_PROFILE )
  CHECK_MODULE_AND_SET( PIXMAN pixman-1 [] )
  CHECK_MODULE_AND_SET( EXPAT expat [] )

  SET( DALI_CFLAGS ${DALI_CFLAGS}
    ${PIXMAN_CFLAGS}
    ${EXPAT_CFLAGS}
    ${FRIBIDI_CFLAGS}
  )

  LIST( APPEND DALI_LDFLAGS
    ${FRIBIDI_LDFLAGS}
    ${FREETYPE_LDFLAGS}
    ${PNG_LDFLAGS}
    ${HEIF_LDFLAGS}
    ${PIXMAN_LDFLAGS}
    ${EXPAT_LDFLAGS}
    z
    android
    log
  )

  IF(NOT OPENGLES20_LDFLAGS)
    SET(OPENGLES20_LDFLAGS GLESv3)
  ENDIF()

  IF(NOT EGL_LDFLAGS)
    SET(EGL_LDFLAGS EGL)
  ENDIF()
ENDIF()


IF(X11_REQUIRED)

  SET( DALI_CFLAGS ${DALI_CFLAGS}
    ${X11_CFLAGS}
    ${XDAMAGE_CFLAGS}
    ${XFIXES_CFLAGS}
    ${XINPUT_CFLAGS}
    ${XRENDER_CFLAGS}
    )

  SET( DALI_LDFLAGS ${DALI_LDFLAGS}
    ${X11_LDFLAGS}
    ${XDAMAGE_LDFLAGS}
    ${XFIXES_LDFLAGS}
    ${XINPUT_LDFLAGS}
    ${XRENDER_LDFLAGS}
    )

ELSE()

  # EVAS used indicator
  SET( DALI_CFLAGS ${DALI_CFLAGS}
    ${EVAS_CFLAGS}
    ${ECORE_CFLAGS}
    ${ECORE_IPC_CFLAGS}
    )

  SET( DALI_LDFLAGS ${DALI_LDFLAGS}
    ${ECORE_IPC_LDFLAGS}
    )

  # APPFW
  IF( enable_appfw )
    # IMF: ECORE → ecore-imf, TCORE → tizen-core-imf
    IF( USE_TCORE_BACKEND )
      SET( IMF_CFLAGS ${TIZEN_CORE_IMF_CFLAGS} )
      SET( IMF_LDFLAGS ${TIZEN_CORE_IMF_LDFLAGS} )
    ELSE()
      SET( IMF_CFLAGS ${ECORE_IMF_CFLAGS} )
      SET( IMF_LDFLAGS ${ECORE_IMF_LDFLAGS} )
    ENDIF()
    SET( DALI_CFLAGS ${DALI_CFLAGS}
      ${CAPI_APPFW_APPLICATION_CFLAGS}
      ${CAPI_APP_CORE_UI_CPP_CFLAGS}
      ${CAPI_APP_COMMON_CFLAGS}
      ${CAPI_SYSTEM_SYSTEM_SETTINGS_CFLAGS}
      ${CAPI_SYSTEM_INFO_CFLAGS}
      ${CYNARA_CLIENT_CFLAGS}
      ${CYNARA_CREDS_SELF_CFLAGS}
      ${TTS_CFLAGS}
      ${SENSOR_CFLAGS}
      ${BUNDLE_CFLAGS}
      ${CAPI_APPFW_COMMON_CFLAGS}
      ${CAPI_APPFW_CONTROL_CFLAGS}
      ${CAPI_APPFW_WIDGET_BASE_CFLAGS}
      ${IMF_CFLAGS}
      ${FRIBIDI_CFLAGS}
      ${COMPONENT_BASED_CORE_BASE_CFLAGS}
      ${SCREEN_CONNECTOR_PROVIDER_CFLAGS}
      )

    SET( DALI_LDFLAGS ${DALI_LDFLAGS}
      ${CAPI_APPFW_APPLICATION_LDFLAGS}
      ${CAPI_APP_CORE_UI_CPP_LDFLAGS}
      ${CAPI_APP_COMMON_LDFLAGS}
      ${CAPI_SYSTEM_SYSTEM_SETTINGS_LDFLAGS}
      ${CAPI_SYSTEM_INFO_LDFLAGS}
      ${CYNARA_CLIENT_LDFLAGS}
      ${CYNARA_CREDS_SELF_LDFLAGS}
      ${TTS_LDFLAGS}
      ${SENSOR_LDFLAGS}
      ${BUNDLE_LDFLAGS}
      ${CAPI_APPFW_COMMON_LDFLAGS}
      ${CAPI_APPFW_CONTROL_LDFLAGS}
      ${CAPI_APPFW_WIDGET_BASE_LDFLAGS}
      ${IMF_LDFLAGS}
      ${FRIBIDI_LDFLAGS}
      ${COMPONENT_BASED_CORE_BASE_LDFLAGS}
      ${SCREEN_CONNECTOR_PROVIDER_LDFLAGS}
      )
  ELSE()
    SET( DALI_CFLAGS ${DALI_CFLAGS}
      ${ELEMENTARY_CFLAGS}
      )

    SET( DALI_LDFLAGS ${DALI_LDFLAGS}
      ${ELEMENTARY_LDFLAGS}
      )
  ENDIF()

ENDIF() # X11_REQUIRED

# WAYLAND
IF( WAYLAND )
  SET( DALI_CFLAGS ${DALI_CFLAGS}
    -DWL_EGL_PLATFORM
    ${WAYLAND_CFLAGS}
  )
  SET( DALI_LDFLAGS ${DALI_LDFLAGS}
    ${WAYLAND_LDFLAGS}
  )
ENDIF()

# TODO: Clang is a lot more strict with warnings, we should address
# those issues at some point.
# Matches "Clang" or "AppleClang"
IF( NOT "${CMAKE_CXX_COMPILER_ID}" MATCHES "Clang" )
  IF( ENABLE_WARNING_TO_ERROR )
    ADD_COMPILE_OPTIONS(-Werror)
  ENDIF()
ELSE()
  SET(ENABLE_WARNING_TO_ERROR "OFF" CACHE STRING "" )
ENDIF()

IF(VULKAN_ENABLED)
  ADD_DEFINITIONS( -DVULKAN_HPP_NO_EXCEPTIONS )
#gcc_flags = -Wno-return-local-addr -Wsuggest-final-types -Wsuggest-final-methods -Wsuggest-override \
#            -Wstack-usage=256 -Wunsafe-loop-optimizations -Wzero-as-null-pointer-constant -Wuseless-cast
# -Wfloat-equal causes issues with vulkan.hpp, removed for now
#cxx_more_warnings = -Wold-style-cast -Woverloaded-virtual -Wdouble-promotion -Wswitch-enum \
#                    -Wshadow \
#                    -Wcast-qual -Wcast-align \
#                    -Wconversion -Wsign-conversion
#-Wlarger-than=1024  # Conflicts with --coverage
# the following warnings should not be enforced
#cxx_warnings_to_remove = \
#                         -Wno-c++98-compat \
#                         -Wno-unused-parameter \
#                         -Wno-unknown-warning-option \
#                         -Wno-switch \
#                         -Wno-switch-enum \
#                         -Wno-error=switch \
#                         -Wno-error=switch-enum
#the following warnings should be added back when possible
#cxx_warnings_to_preserve = \
#                           -Wno-weak-vtables
  # Warnings that cause issues with vulkan.hpp. Double check when we upgrade.
  ADD_COMPILE_OPTIONS(-Wno-deprecated-declarations)
  INCLUDE(CheckCXXCompilerFlag)
  CHECK_CXX_COMPILER_FLAG(-Wno-class-memaccess HAVE_NO_CLASS_MEMACCESS)
  IF (HAVE_NO_CLASS_MEMACCESS)
    ADD_COMPILE_OPTIONS( $<$<COMPILE_LANGUAGE:CXX>:-Wno-class-memaccess>)
  ENDIF()
  CHECK_CXX_COMPILER_FLAG(-Wno-init-list-lifetime HAVE_NO_INIT_LIST_LIFETIME)
  IF (HAVE_NO_INIT_LIST_LIFETIME)
    ADD_COMPILE_OPTIONS( $<$<COMPILE_LANGUAGE:CXX>:-Wno-init-list-lifetime> )
  ENDIF()
  CHECK_CXX_COMPILER_FLAG(-Wno-nullability-completeness HAVE_NO_NULLABILITY_COMPLETENESS)
  IF (HAVE_NO_NULLABILITY_COMPLETENESS)
    ADD_COMPILE_OPTIONS( $<$<COMPILE_LANGUAGE:CXX>:-Wno-nullability-completeness> )
  ENDIF()
  IF(X11_REQUIRED)
    SET(DALI_CFLAGS ${DALI_CFLAGS} ${XCB_CFLAGS} )
    SET(DALI_LDFLAGS ${DALI_LDFLAGS} ${XCB_LDFLAGS} )
  ENDIF()
  SET(DALI_CFLAGS ${DALI_CFLAGS} ${VULKAN_CFLAGS} )

  IF(NOT VULKAN_LDFLAGS)
    SET(VULKAN_LDFLAGS vulkan)
  ENDIF()

  SET(DALI_LDFLAGS ${DALI_LDFLAGS} ${VULKAN_LDFLAGS} )

  # glsllang-dev package on Ubuntu seems to be broken and doesn't
  # provide valid cmake config files. On Tizen cmake files are valid
  # but there's no pkg-config files so we handle both ways of obtaining
  # package configuration.
  IF(NOT GLSLANG_LDFLAGS)
    FIND_PACKAGE(glslang)
    SET(GLSLANG_LDFLAGS glslang::glslang glslang::SPIRV glslang::glslang-default-resource-limits)
  ELSE()
    # On Ubuntu 22.04 glslang seems to be horribly broken, pc file doesn't include
    # all needed deps and SPIRV-Tools package is needed
    SET(GLSLANG_LDFLAGS ${GLSLANG_LDFLAGS} -lSPIRV ${SPIRVTOOLS_LDFLAGS} -lglslang-default-resource-limits)
  ENDIF()
ENDIF()

IF(LIBUV_X11_PROFILE)
  SET(DALI_CFLAGS ${DALI_CFLAGS} ${LIBUV_CFLAGS})
  SET(DALI_LDFLAGS ${DALI_LDFLAGS} ${LIBUV_LDFLAGS})
ELSEIF(GLIB_X11_PROFILE)
  SET(DALI_CFLAGS ${DALI_CFLAGS} ${GLIB_CFLAGS})
  SET(DALI_LDFLAGS ${DALI_LDFLAGS} ${GLIB_LDFLAGS})
ENDIF()


# UBUNTU PROFILE
IF( UBUNTU_PROFILE )
  SET( DALI_CFLAGS ${DALI_CFLAGS} -fPIC )
  SET( DALI_LDFLAGS ${DALI_LDFLAGS} -ljpeg)
ENDIF()

# Appended here rather than where gbm is detected, because DALI_LDFLAGS is only
# assembled further down and would otherwise overwrite this.
IF( DALI_USE_GBM )
  SET( DALI_CFLAGS ${DALI_CFLAGS} ${GBM_CFLAGS} )
  SET( DALI_LDFLAGS ${DALI_LDFLAGS} ${GBM_LDFLAGS} )
ENDIF()

# Dali depends on shm_open, but librt is usually included from framework (ecore, libuv etc)
IF( GLIB_X11_PROFILE)
  SET( DALI_LDFLAGS ${DALI_LDFLAGS} -lrt)
ENDIF()

# had to do it here for Android by some reason, even if it is set above already
IF( ANDROID_PROFILE )
  SET( daliReadOnlyDir $ENV{DALI_DATA_RO_DIR} )
  SET( daliReadWriteDir $ENV{DALI_DATA_RW_DIR} )
ENDIF()

SET( daliDefaultThemeDir ${dataReadWriteDir}/theme/ )
SET( fontPreloadedPath $ENV{FONT_PRELOADED_PATH} )
SET( fontDownloadedPath $ENV{FONT_DOWNLOADED_PATH} )
SET( fontApplicationPath $ENV{FONT_APPLICATION_PATH} )

# Configure paths
ADD_DEFINITIONS(  -DDALI_DATA_RW_DIR="${daliReadWriteDir}"
                  -DDALI_DATA_RO_DIR="${daliReadOnlyDir}"
                  -DDALI_DEFAULT_FONT_CACHE_DIR="${daliDefaultFontCacheDir}"
                  -DDALI_USER_FONT_CACHE_DIR="${daliUserFontCacheDir}"
                  -DDALI_SHADERBIN_DIR="${daliShaderbinCacheDir}"
                  -DDALI_DEFAULT_THEME_DIR="${daliDefaultThemeDir}"
                  -DFONT_PRELOADED_PATH="${fontPreloadedPath}"
                  -DFONT_DOWNLOADED_PATH="${fontDownloadedPath}"
                  -DFONT_APPLICATION_PATH="${fontApplicationPath}"
                  -DFONT_CONFIGURATION_FILE="${fontConfigurationFile}"
                  -DTIZEN_PLATFORM_CONFIG_SUPPORTED=${tizenPlatformConfigSupported}
)


MESSAGE(STATUS "DALI_CFLAGS: ${DALI_CFLAGS}")
MESSAGE(STATUS "DALI_LDFLAGS: ${DALI_LDFLAGS}")
