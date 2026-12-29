add_library(brasa_log STATIC)

target_sources(brasa_log PRIVATE
    brasa_log/logger.cpp
    brasa_log/sinks/console_sink.cpp
)

target_sources(brasa_log PUBLIC
    FILE_SET HEADERS
    BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}"
    FILES
        brasa_log/brasa.hpp
        brasa_log/brasa_log.hpp
        brasa_log/logger.hpp
        brasa_log/macros.hpp
        brasa_log/sinks/console_sink.hpp
)

if(WIN32)
    target_compile_definitions(brasa_log PRIVATE NOMINMAX)
endif()

target_sources(brasa_log PRIVATE brasa_log/ansi/ansi_detector.hpp brasa_log/sinks/stack_trace_format.hpp)

brasa_apply_module(log)
