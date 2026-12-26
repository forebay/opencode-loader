spisor_bound_tests()

# The host proof kit links Threads::Threads, which the library finds for its own folders alone.
find_package(Threads REQUIRED)

add_executable(home_test home_test.c)
target_link_libraries(home_test PRIVATE opencode_loader_objects spisor_program spisor_allocator_counting naula)
target_include_directories(home_test PRIVATE ${spisor_library_SOURCE_DIR}/test)
target_compile_definitions(home_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/home-test")
set_target_properties(home_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(home_test)
add_test(NAME home_test COMMAND home_test)

spisor_add_host_proof(NAME entry_test SOURCES entry_test.c ${PROJECT_SOURCE_DIR}/src/entry.c ${generated}/entry_script.c)
target_include_directories(entry_test PRIVATE ${PROJECT_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR})
target_compile_definitions(entry_test PRIVATE STANDARD_PATH="${PROJECT_SOURCE_DIR}/standard.json")

spisor_add_host_proof(NAME register_test SOURCES register_test.c)
target_compile_definitions(register_test PRIVATE LOADER_PATH="$<TARGET_FILE:opencode-loader>"
    LOADER_MANIFEST_PATH="${PROJECT_SOURCE_DIR}/host.json" STANDARD_PATH="${PROJECT_SOURCE_DIR}/standard.json"
    WEIVEL_CORE_PATH="$<TARGET_FILE:weivel_core_shared>" WEIVEL_CORE_NAME="$<TARGET_FILE_NAME:weivel_core_shared>"
    RUNTIME_PATH="$<TARGET_FILE:runtime>" RUNTIME_DECLARATION_PATH="${spisor_library_SOURCE_DIR}/runtime/library.json")
target_compile_definitions(register_test PRIVATE STOPPED_LOADER_PATH="$<TARGET_FILE:stopped_loader>"
    ENTRY_FILE_PATH="$<TARGET_FILE:entry_file>")
set_tests_properties(register_test PROPERTIES TIMEOUT 600)
add_dependencies(register_test opencode-loader stopped_loader entry_file weivel_core_shared runtime)

# The program with the frame's two files that tell a test how far they came, which win over those in the archive.
add_executable(stopped_loader stopped_loader.c ${PROJECT_SOURCE_DIR}/src/main.c ${PROJECT_SOURCE_DIR}/src/register.c
    ${spisor_library_SOURCE_DIR}/program/program.c ${spisor_library_SOURCE_DIR}/program/register.c)
target_compile_definitions(stopped_loader PRIVATE SPISOR_PROGRAM_TEST_HOOKS)
target_include_directories(stopped_loader PRIVATE ${spisor_library_SOURCE_DIR}/program ${spisor_library_SOURCE_DIR}/src
    ${spisor_library_SOURCE_DIR}/runtime/src)
target_link_libraries(stopped_loader PRIVATE opencode_loader_objects spisor_program spisor_allocator naula)
set_target_properties(stopped_loader PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(stopped_loader)

# Writes the entry as the program does, for the tests that run it in a JavaScript runtime and in OpenCode.
add_executable(entry_file entry_file.c)
target_link_libraries(entry_file PRIVATE opencode_loader_objects spisor_program spisor_allocator naula)
set_target_properties(entry_file PROPERTIES OUTPUT_NAME entry-file SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(entry_file)
