# The bridge needs the Webots controller library, so it is only built where
# Webots is installed (WEBOTS_HOME set), i.e. on the Mac, not on the VM.
set(WEBOTS_HOME_DIR "$ENV{WEBOTS_HOME}")
if(WEBOTS_HOME_DIR AND EXISTS "${WEBOTS_HOME_DIR}/include/controller/cpp/webots/Robot.hpp")
  find_library(WEBOTS_CPP_CONTROLLER CppController PATHS "${WEBOTS_HOME_DIR}/lib/controller" NO_DEFAULT_PATH)
  find_library(WEBOTS_C_CONTROLLER Controller PATHS "${WEBOTS_HOME_DIR}/lib/controller" NO_DEFAULT_PATH)
  add_executable(edgepilot_webots_bridge src/main.cpp)
  target_include_directories(edgepilot_webots_bridge PRIVATE
    "${WEBOTS_HOME_DIR}/include/controller/cpp" "${WEBOTS_HOME_DIR}/include/controller/c")
  target_link_libraries(edgepilot_webots_bridge PRIVATE
    ${WEBOTS_CPP_CONTROLLER} ${WEBOTS_C_CONTROLLER} edgepilot_protocol edgepilot_net)
  # Webots libraries are named @rpath/Contents/lib/controller/..., so the rpath
  # must point at the Webots.app folder (the parent of WEBOTS_HOME).
  get_filename_component(WEBOTS_APP_DIR "${WEBOTS_HOME_DIR}" DIRECTORY)
  set_target_properties(edgepilot_webots_bridge PROPERTIES
    BUILD_RPATH "${WEBOTS_APP_DIR};${WEBOTS_HOME_DIR}/lib/controller")
  message(STATUS "EdgePilot RT: building Webots bridge (WEBOTS_HOME=${WEBOTS_HOME_DIR})")
else()
  message(STATUS "EdgePilot RT: WEBOTS_HOME not set - skipping the Webots bridge")
endif()
