# Cross-compile for QNX 8.0 on x86_64 (the QEMU target).
# Requires: source ~/qnx800/qnxsdp-env.sh
if(NOT DEFINED ENV{QNX_HOST} OR NOT DEFINED ENV{QNX_TARGET})
  message(FATAL_ERROR "QNX environment not set. Run: source ~/qnx800/qnxsdp-env.sh")
endif()
set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(QNX_ARCH gcc_ntox86_64)
set(CMAKE_C_COMPILER qcc)
set(CMAKE_C_COMPILER_TARGET ${QNX_ARCH})
set(CMAKE_CXX_COMPILER q++)
set(CMAKE_CXX_COMPILER_TARGET ${QNX_ARCH})
