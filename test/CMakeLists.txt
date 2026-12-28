spisor_bound_tests()

add_executable(home_test home_test.c)
target_link_libraries(home_test PRIVATE opencode_loader_objects spisor_allocator_counting)
target_include_directories(home_test PRIVATE ${spisor_library_SOURCE_DIR}/test)
target_compile_definitions(home_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/home-test")
set_target_properties(home_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(home_test)
add_test(NAME home_test COMMAND home_test)

spisor_add_host_proof(NAME entry_test SOURCES entry_test.c ${PROJECT_SOURCE_DIR}/src/entry.c ${generated}/entry_script.c)
target_include_directories(entry_test PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(entry_test PRIVATE spisor_program)
target_compile_definitions(entry_test PRIVATE STANDARD_PATH="${PROJECT_SOURCE_DIR}/standard.json")

function(add_loader_proof name)
    spisor_add_host_proof(NAME ${name} SOURCES ${name}.c)
    target_compile_definitions(${name} PRIVATE LOADER_PATH="$<TARGET_FILE:opencode-loader>"
        LOADER_MANIFEST_PATH="${PROJECT_SOURCE_DIR}/host.json"
        WEIVEL_CORE_PATH="$<TARGET_FILE:weivel_core_shared>" WEIVEL_CORE_NAME="$<TARGET_FILE_NAME:weivel_core_shared>"
        RUNTIME_PATH="$<TARGET_FILE:runtime>"
        RUNTIME_DECLARATION_PATH="${spisor_library_SOURCE_DIR}/runtime/library.json"
        FOREBAY_LIBRARY_PATH="$<TARGET_FILE:forebay_library>"
        FOREBAY_LIBRARY_NAME="$<TARGET_FILE_NAME:forebay_library>"
        FOREBAY_LIBRARY_DECLARATION_PATH="${forebay_library_SOURCE_DIR}/library.json"
        STAND_IN_TERMINAL_PATH="$<TARGET_FILE:stand-in-terminal>"
        STAND_IN_TERMINAL_NAME="$<TARGET_FILE_NAME:stand-in-terminal>"
        STAND_IN_TERMINAL_DECLARATION_PATH="${CMAKE_CURRENT_SOURCE_DIR}/stand_in_terminal.json")
    set_tests_properties(${name} PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
    add_dependencies(${name} opencode-loader weivel_core_shared runtime forebay_library stand-in-terminal)
endfunction()

add_library(stand-in-terminal SHARED stand_in_terminal.c)
target_include_directories(stand-in-terminal PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${spisor_library_SOURCE_DIR}/include)
target_compile_definitions(stand-in-terminal PRIVATE $<$<PLATFORM_ID:Windows>:_CRT_SECURE_NO_WARNINGS>)
set_target_properties(stand-in-terminal PROPERTIES SPISOR_TEST_ONLY TRUE C_VISIBILITY_PRESET hidden)
spisor_strict_warnings(stand-in-terminal)
weivel_contract(stand-in-terminal terminal.pages.0 DEFINITION terminal_pages ANSWERED_BY terminal_pages_table
    HEADERS ${spisor_library_SOURCE_DIR}/include/spisor/status.h ${spisor_library_SOURCE_DIR}/include/terminal/pages.h
    STATUS spisor_status REFUSAL spisor_refusal)
weivel_carry_contracts(stand-in-terminal FUNCTION terminal_pages_contracts
    EXPORT STAND_IN_TERMINAL_API INCLUDE stand_in_terminal.h)

add_loader_proof(register_test)
target_compile_definitions(register_test PRIVATE STANDARD_PATH="${PROJECT_SOURCE_DIR}/standard.json"
    STOPPED_LOADER_PATH="$<TARGET_FILE:stopped_loader>" ENTRY_FILE_PATH="$<TARGET_FILE:entry_file>")
add_dependencies(register_test stopped_loader entry_file)

add_loader_proof(keeper_test)
target_compile_definitions(keeper_test PRIVATE KEEPING_LOADER_PATH="$<TARGET_FILE:keeping_loader>")
add_dependencies(keeper_test keeping_loader)

add_loader_proof(pages_test)
target_compile_definitions(pages_test PRIVATE DRAWING_LOADER_PATH="$<TARGET_FILE:drawing_loader>")
add_dependencies(pages_test drawing_loader)

# The library that draws is no part of this build, so only a build told where it stands sees the pages in a terminal.
set(SPISOR_TERMINAL_LIBRARY "" CACHE FILEPATH "The library answering terminal.pages.0, for pages_terminal_test")
if(SPISOR_TERMINAL_LIBRARY)
    get_filename_component(terminal_library_name ${SPISOR_TERMINAL_LIBRARY} NAME)
    add_loader_proof(pages_terminal_test)
    target_compile_definitions(pages_terminal_test PRIVATE TERMINAL_LIBRARY_PATH="${SPISOR_TERMINAL_LIBRARY}"
        TERMINAL_LIBRARY_NAME="${terminal_library_name}"
        TERMINAL_LIBRARY_DECLARATION_PATH="${CMAKE_CURRENT_SOURCE_DIR}/stand_in_terminal.json"
        SCREENS_PATH="${CMAKE_CURRENT_BINARY_DIR}/screens")
endif()

# The program that takes a test's word for it that a terminal is attached.
add_executable(drawing_loader ${loader_program_sources} ${PROJECT_SOURCE_DIR}/src/layers.c
    $<TARGET_OBJECTS:cli_terminal_attached_test_hook>)
target_link_libraries(drawing_loader PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator)
set_target_properties(drawing_loader PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(drawing_loader)

# The program with layers of no provider, which do what files tell them.
add_executable(keeping_loader ${loader_program_sources} stand_in_layers.c)
target_link_libraries(keeping_loader PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator)
target_include_directories(keeping_loader PRIVATE ${spisor_library_SOURCE_DIR}/runtime/src)
set_target_properties(keeping_loader PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(keeping_loader)

# The frame that ends the program at a step goes before the objects, which name the one that is shipped.
add_executable(stopped_loader ${loader_program_sources} ${PROJECT_SOURCE_DIR}/src/layers.c)
target_link_libraries(stopped_loader PRIVATE spisor_program_test_hooks opencode_loader_objects opencode_loader_pages spisor_allocator)
set_target_properties(stopped_loader PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(stopped_loader)

# Writes the entry as the program does, for the tests that run it in a JavaScript runtime and in OpenCode.
add_executable(entry_file entry_file.c)
target_link_libraries(entry_file PRIVATE opencode_loader_objects spisor_allocator)
set_target_properties(entry_file PROPERTIES OUTPUT_NAME entry-file SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(entry_file)
