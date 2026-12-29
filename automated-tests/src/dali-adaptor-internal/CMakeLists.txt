SET(PKG_NAME "dali-adaptor-internal")

SET(EXEC_NAME "tct-${PKG_NAME}-core")
SET(RPM_NAME "core-${PKG_NAME}-tests")

MESSAGE(STATUS "ENABLE_VULKAN: ${ENABLE_VULKAN}")

SET(CAPI_LIB "dali-adaptor-internal")

SET(TC_SOURCES
    utc-Dali-AddOns.cpp
    utc-Dali-ApplicationController.cpp
    utc-Dali-AsyncTaskWorker.cpp
    utc-Dali-BmpLoader.cpp
    utc-Dali-CommandLineOptions.cpp
    utc-Dali-CompressedTextures.cpp
    utc-Dali-EntityData.cpp
    utc-Dali-FontClient.cpp
    utc-Dali-GifLoader.cpp
    utc-Dali-HeicLoader.cpp
    utc-Dali-IcoLoader.cpp
    utc-Dali-ImageOperations.cpp
    utc-Dali-Internal-PixelBuffer.cpp
    utc-Dali-LegacyPlatformAbstraction.cpp
    utc-Dali-Lifecycle-Controller.cpp
    utc-Dali-Locale.cpp
    utc-Dali-LRUCacheContainer.cpp
    utc-Dali-PngLoader.cpp
    utc-Dali-SocketFactory.cpp
    utc-Dali-TiltSensor.cpp
    utc-Dali-TtsPlayer-internal.cpp
    utc-Dali-WbmpLoader.cpp
    utc-Dali-WebEngineDirectRendering.cpp
)

IF(WIN32)
  LIST(APPEND TC_SOURCES
    windows/utc-Dali-WindowsKeyboardRepeat.cpp
  )
ENDIF()

IF(ENABLE_VULKAN)
ELSE()
  LIST(APPEND TC_SOURCES
    utc-Dali-GlImplementation.cpp
    utc-Dali-GlesImplementation.cpp
  )
ENDIF()

# The built-in ThorVG vector animation renderer is compiled into dali-adaptor only with thorvg >= 1.0.0
PKG_CHECK_MODULES(THORVG thorvg>=1.0.0)
IF(THORVG_FOUND)
  LIST(APPEND TC_SOURCES
    utc-Dali-VectorAnimationRendererNative.cpp
  )
ENDIF()

# Ubuntu bridge tests compile the production bridge sources directly into the
# test executable; the installed adaptor keeps its platform input backend.
IF(NOT WIN32)
  LIST(APPEND TC_SOURCES
    utc-Dali-ImeBridge.cpp
    utc-Dali-ImeBridgeContext.cpp
    utc-Dali-Translation.cpp
  )
ENDIF()

SET(TC_SOURCE_LIST ${TC_SOURCES} CACHE STRING "List of test sources" FORCE)

LIST(APPEND TC_SOURCES
    image-loaders.cpp
    ../../../dali/internal/web-engine/common/web-engine-direct-rendering-connection-impl.cpp
    ../dali-adaptor/dali-test-suite-utils/mesh-builder.cpp
    ../dali-adaptor/dali-test-suite-utils/dali-test-suite-utils.cpp
    ../dali-adaptor/dali-test-suite-utils/test-actor-utils.cpp
    ../dali-adaptor/dali-test-suite-utils/test-harness.cpp
    ../dali-adaptor/dali-test-suite-utils/test-application.cpp
    ../dali-adaptor/dali-test-suite-utils/test-gl-abstraction.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-sync-impl.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-sync-object.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-buffer.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-command-buffer.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-controller.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-framebuffer.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-texture.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-pipeline.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-reflection.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-sampler.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-shader.cpp
    ../dali-adaptor/dali-test-suite-utils/test-graphics-program.cpp
    ../dali-adaptor/dali-test-suite-utils/test-native-image.cpp
    ../dali-adaptor/dali-test-suite-utils/test-platform-abstraction.cpp
    ../dali-adaptor/dali-test-suite-utils/test-render-controller.cpp
    ../dali-adaptor/dali-test-suite-utils/test-render-surface.cpp
    ../dali-adaptor/dali-test-suite-utils/test-trace-call-stack.cpp
    ../dali-adaptor/dali-test-suite-utils/adaptor-test-adaptor-impl.cpp
    ../dali-adaptor/dali-test-suite-utils/adaptor-environment-variable.cpp
)

PKG_CHECK_MODULES(${CAPI_LIB} REQUIRED
    dali3-core
    dali3-adaptor
    freetype2>=9.16.3
    fontconfig
    harfbuzz
    ecore
    ecore-x
    glesv2
)

ADD_COMPILE_OPTIONS( -O0 -ggdb --coverage -Wall -Werror )
ADD_COMPILE_OPTIONS( ${${CAPI_LIB}_CFLAGS_OTHER} )

ADD_DEFINITIONS(-DTEST_IMAGE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/../../images\" )
ADD_DEFINITIONS(-DTEST_RESOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/../../resources\" )
ADD_DEFINITIONS(-DADDON_LIBS_PATH=\"${CMAKE_CURRENT_BINARY_DIR}\" )


FOREACH(directory ${${CAPI_LIB}_LIBRARY_DIRS})
    SET(CMAKE_CXX_LINK_FLAGS "${CMAKE_CXX_LINK_FLAGS} -L${directory}")
ENDFOREACH(directory ${CAPI_LIB_LIBRARY_DIRS})

# Adaptor directories are included in order of most-specific to least specific:
INCLUDE_DIRECTORIES(
    ../../../
    ../../../third-party/image-resampler
  ../../../dali/integration-api/adaptor-framework
    ${${CAPI_LIB}_INCLUDE_DIRS}
    ${THORVG_INCLUDE_DIRS}
    ../dali-adaptor/dali-test-suite-utils
)

FIND_LIBRARY(GLES_GRAPHICS_LIB_FOUND NAMES dali3-adaptor-gles PATHS ${${CAPI_LIB}_LIBRARY_DIRS})
IF(GLES_GRAPHICS_LIB_FOUND)
    SET(GLES_GRAPHICS_LIB "-ldali3-adaptor-gles")
ENDIF()

ADD_EXECUTABLE(${EXEC_NAME} ${EXEC_NAME}.cpp ${TC_SOURCES})
IF(NOT WIN32)
  TARGET_SOURCES(${EXEC_NAME} PRIVATE
    ../../../dali/internal/input/windows/bridge/ime-bridge.cpp
    ../../../dali/internal/input/windows/bridge/input-method-context-impl-bridge.cpp
    ../dali-adaptor/dali-test-suite-utils/adaptor-test-ecore-x.cpp
  )
ENDIF()
TARGET_LINK_LIBRARIES(${EXEC_NAME}
    ${${CAPI_LIB}_LIBRARIES}
    ${GLES_GRAPHICS_LIB}
    ${THORVG_LDFLAGS}
    -lpthread --coverage -rdynamic
)

INSTALL(PROGRAMS ${EXEC_NAME}
    DESTINATION ${BIN_DIR}/${EXEC_NAME}
)

# build addons
MESSAGE( STATUS "BINDIR: ${CMAKE_CURRENT_BINARY_DIR}")
SET(ADDON_NAME SampleAddOn )
SET(ADDON_SOURCES addons/test-sample-addon.cpp )
ADD_LIBRARY( ${ADDON_NAME} SHARED ${ADDON_SOURCES} )
TARGET_LINK_LIBRARIES(${ADDON_NAME}
        -lpthread -ldl --coverage -rdynamic
        )

INSTALL( TARGETS ${ADDON_NAME} DESTINATION ${BIN_DIR} )

# store AddOn list
FILE( WRITE ${CMAKE_CURRENT_BINARY_DIR}/addons.txt lib${ADDON_NAME}.so )
