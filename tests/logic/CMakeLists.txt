# The logic tier's programs (tests/README.md): the device's own sources built as CLI programs for
# vamos on the host, never installed (emu68-common's emu68_logic_program()). Each includes the
# source under test, so its static functions are in reach.
emu68_logic_program(LogicTree
    SOURCES tree.c
    INCLUDES ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/vchiq/include
    LIBRARIES GIC400::gic400_headers InterruptLibrary::interrupt_headers
    OPTIONS -Wall -Wextra -Wconversion -Wsign-conversion -Wshadow -Wmissing-prototypes -Wstrict-prototypes)
# The device's headers insist on them; no test reads them.
target_compile_definitions(LogicTree PRIVATE
    DEVICE_IDSTRING="LogicTree"
    DEVICE_VERSION=${CMAKE_PROJECT_VERSION_MAJOR}
    DEVICE_REVISION=${CMAKE_PROJECT_VERSION_MINOR})
