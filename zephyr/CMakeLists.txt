# tinyproto 的 Zephyr 构建：只编译 C 实现，不包含 C++ 封装
if(CONFIG_TINYPROTO)
  zephyr_library()
  zephyr_library_sources(
    ${CMAKE_CURRENT_LIST_DIR}/../src/hal/tiny_debug.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/hal/tiny_types.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/crc/tiny_crc.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd_frames_queue.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd_i_queue_control.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd_peers.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd_proto_logger.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd_service_queue.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/fd/tiny_fd_tx.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/hdlc/high_level/hdlc.c
    ${CMAKE_CURRENT_LIST_DIR}/../src/proto/hdlc/low_level/hdlc.c
  )
  zephyr_include_directories(${CMAKE_CURRENT_LIST_DIR}/../src)

  if (CONFIG_TINYPROTO_ENABLE_FD_LOGS)
    # 只给本模块库加编译宏，不能用 add_definitions()——那是目录级全局生效，
    # 会把 TINY_DEBUG 等宏带给同一目录下的所有目标，污染无关模块。
    # tiny_fd_defines_int.h 里的 LOG() 由 TINY_FD_DEBUG 控制，
    # tiny_debug.h 里的日志级别由 TINY_LOG_LEVEL_DEFAULT 决定。
    zephyr_library_compile_definitions("-DTINY_DEBUG=1")
    zephyr_library_compile_definitions("-DTINY_FD_DEBUG=1")
    zephyr_library_compile_definitions("-DTINY_LOG_LEVEL_DEFAULT=${CONFIG_TINYPROTO_LOG_LEVEL}")
  endif()

endif()
