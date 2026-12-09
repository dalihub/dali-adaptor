SET(PKG_NAME "dali-adaptor")

SET(EXEC_NAME "tct-${PKG_NAME}-core")
SET(RPM_NAME "core-${PKG_NAME}-tests")

MESSAGE(STATUS "ENABLE_VULKAN: ${ENABLE_VULKAN}")

SET(CAPI_LIB "dali-adaptor")

SET(TC_SOURCES
    utc-Dali-AdaptorExtension.cpp
    utc-Dali-Application.cpp
    utc-Dali-Accessibility.cpp
    utc-Dali-AsyncTaskManager.cpp
    utc-Dali-ClipboardData.cpp
    utc-Dali-CanvasRenderer.cpp
    utc-Dali-Constexpr.cpp
    utc-Dali-DragData.cpp
    utc-Dali-DragAndDrop.cpp
    utc-Dali-EncodedImageBuffer.cpp
    utc-Dali-EventThreadCallback.cpp
    utc-Dali-UiContext.cpp
    utc-Dali-MouseInOutEvent.cpp
    utc-Dali-MouseInputState.cpp
    utc-Dali-WindowData.cpp
    utc-Dali-FileLoader.cpp
    utc-Dali-GifLoading.cpp
    utc-Dali-WebpLoading.cpp
    utc-Dali-ImageLoading.cpp
    utc-Dali-InputMethodContext.cpp
    utc-Dali-Key.cpp
    utc-Dali-KeyExtension.cpp
    utc-Dali-Keyboard.cpp
    utc-Dali-NativeImage.cpp
    utc-Dali-PixelBufferOperations.cpp
    utc-Dali-TextLanguage.cpp
    utc-Dali-TextScript.cpp
    utc-Dali-Timer.cpp
    utc-Dali-TtsPlayer.cpp
    utc-Dali-VectorImageRenderer.cpp
    utc-Dali-WidgetApplication.cpp
    utc-Dali-Widget.cpp
    utc-Dali-WidgetEngine.cpp
    utc-Dali-Window.cpp
    utc-Dali-WindowExtension.cpp
    utc-Dali-WindowSystem.cpp
)

IF(WIN32)
  LIST(APPEND TC_SOURCES windows/utc-Dali-WindowsMouseInput.cpp)
ENDIF()

IF(ENABLE_VULKAN)
ELSE()
  LIST(APPEND TC_SOURCES
    utc-Dali-Gl-Window.cpp
    utc-Dali-Capture.cpp
)
ENDIF()

SET(TC_SOURCE_LIST ${TC_SOURCES} CACHE STRING "List of test sources" FORCE)

LIST(APPEND TC_SOURCES
    dali-test-suite-utils/mesh-builder.cpp
    dali-test-suite-utils/dali-test-suite-utils.cpp
    dali-test-suite-utils/test-actor-utils.cpp
    dali-test-suite-utils/test-addon-manager.cpp
    dali-test-suite-utils/test-harness.cpp
    dali-test-suite-utils/test-application.cpp
    dali-test-suite-utils/test-gesture-generator.cpp
    dali-test-suite-utils/test-gl-abstraction.cpp
    dali-test-suite-utils/test-graphics-sync-impl.cpp
    dali-test-suite-utils/test-graphics-sync-object.cpp
    dali-test-suite-utils/test-graphics-buffer.cpp
    dali-test-suite-utils/test-graphics-command-buffer.cpp
    dali-test-suite-utils/test-graphics-controller.cpp
    dali-test-suite-utils/test-graphics-framebuffer.cpp
    dali-test-suite-utils/test-graphics-pipeline.cpp
    dali-test-suite-utils/test-graphics-reflection.cpp
    dali-test-suite-utils/test-graphics-texture.cpp
    dali-test-suite-utils/test-graphics-sampler.cpp
    dali-test-suite-utils/test-graphics-shader.cpp
    dali-test-suite-utils/test-graphics-program.cpp
    dali-test-suite-utils/test-native-image.cpp
    dali-test-suite-utils/test-platform-abstraction.cpp
    dali-test-suite-utils/test-render-controller.cpp
    dali-test-suite-utils/test-render-surface.cpp
    dali-test-suite-utils/test-trace-call-stack.cpp
    dali-test-suite-utils/adaptor-test-adaptor-impl.cpp
    dali-test-suite-utils/adaptor-environment-variable.cpp
)

IF(DALI_TEST_SOURCE_LIST_ONLY)
  RETURN()
ENDIF()

PKG_CHECK_MODULES(${CAPI_LIB} REQUIRED
    dali3-core
    dali3-adaptor
    ecore
    ecore-x
)

ADD_COMPILE_OPTIONS( -O0 -ggdb --coverage -Wall -Werror )
ADD_COMPILE_OPTIONS( ${${CAPI_LIB}_CFLAGS_OTHER} )

# Ignore some warning options
# TODO : Why it is not be ignored at root CMakeLists.txt?
INCLUDE(CheckCXXCompilerFlag)

CHECK_CXX_COMPILER_FLAG(-Wno-self-assign-overloaded HAVE_NO_SELF_ASSIGN_OVERLOADED)
IF (HAVE_NO_SELF_ASSIGN_OVERLOADED)
  ADD_COMPILE_OPTIONS( -Wno-self-assign-overloaded )
ENDIF()

ADD_DEFINITIONS(-DTEST_RESOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}/../../resources\" )

FOREACH(directory ${${CAPI_LIB}_LIBRARY_DIRS})
    SET(CMAKE_CXX_LINK_FLAGS "${CMAKE_CXX_LINK_FLAGS} -L${directory}")
ENDFOREACH(directory ${CAPI_LIB_LIBRARY_DIRS})

INCLUDE_DIRECTORIES(
  ../../../
  ../../../dali/integration-api/adaptor-framework
  ${${CAPI_LIB}_INCLUDE_DIRS}
  dali-test-suite-utils
)

ADD_EXECUTABLE(${EXEC_NAME} ${EXEC_NAME}.cpp ${TC_SOURCES})

ADD_LIBRARY(widget-engine-test-plugin SHARED
    dali-test-suite-utils/test-widget-engine-plugin.cpp
)
TARGET_LINK_LIBRARIES(widget-engine-test-plugin
    ${${CAPI_LIB}_LDFLAGS}
    --coverage
)
SET_TARGET_PROPERTIES(widget-engine-test-plugin PROPERTIES
    PREFIX "lib"
    OUTPUT_NAME "dali2-widget-engine-test-plugin"
)

ADD_DEPENDENCIES(${EXEC_NAME} widget-engine-test-plugin)
TARGET_COMPILE_DEFINITIONS(${EXEC_NAME} PRIVATE
    TEST_WIDGET_ENGINE_PLUGIN_PATH="$<TARGET_FILE:widget-engine-test-plugin>"
)
TARGET_LINK_LIBRARIES(${EXEC_NAME}
  ${${CAPI_LIB}_LIBRARIES}
  -ldl --coverage
)

INSTALL(PROGRAMS ${EXEC_NAME}
    DESTINATION ${BIN_DIR}/${EXEC_NAME}
)
