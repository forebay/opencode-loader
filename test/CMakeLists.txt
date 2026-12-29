spisor_bound_tests()

add_executable(home_test home_test.c)
target_link_libraries(home_test PRIVATE opencode_loader_objects spisor_allocator_counting)
target_include_directories(home_test PRIVATE ${spisor_library_SOURCE_DIR}/test)
target_compile_definitions(home_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/home-test")
set_target_properties(home_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(home_test)
add_test(NAME home_test COMMAND home_test)

add_executable(default_model_test default_model_test.c)
target_link_libraries(default_model_test PRIVATE opencode_loader_objects spisor_allocator_counting)
target_include_directories(default_model_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/runtime/test
    ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(default_model_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/default-model-test")
set_target_properties(default_model_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(default_model_test)
add_test(NAME default_model_test COMMAND default_model_test)

add_executable(opencode_config_test opencode_config_test.c)
target_link_libraries(opencode_config_test PRIVATE opencode_loader_objects spisor_allocator_counting)
target_include_directories(opencode_config_test PRIVATE ${spisor_library_SOURCE_DIR}/test
    ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(opencode_config_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/opencode-config-test")
set_target_properties(opencode_config_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(opencode_config_test)
add_test(NAME opencode_config_test COMMAND opencode_config_test)

add_executable(models_page_test models_page_test.c)
target_link_libraries(models_page_test PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator_counting)
target_include_directories(models_page_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(models_page_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/models-page-test")
set_target_properties(models_page_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(models_page_test)
add_test(NAME models_page_test COMMAND models_page_test)

add_executable(start_model_test start_model_test.c)
target_link_libraries(start_model_test PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator)
target_include_directories(start_model_test PRIVATE ${spisor_library_SOURCE_DIR}/test)
spisor_strict_warnings(start_model_test)
add_test(NAME start_model_test COMMAND start_model_test)

add_executable(start_words_test start_words_test.c)
target_link_libraries(start_words_test PRIVATE opencode_loader_objects spisor_allocator)
target_include_directories(start_words_test PRIVATE ${spisor_library_SOURCE_DIR}/test)
spisor_strict_warnings(start_words_test)
add_test(NAME start_words_test COMMAND start_words_test)

add_executable(start_page_test start_page_test.c)
target_link_libraries(start_page_test PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator_counting)
target_include_directories(start_page_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src
    ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(start_page_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/start-page-test"
    OPENCODE_PATH="$<TARGET_FILE:told_application>")
add_dependencies(start_page_test told_application)
set_target_properties(start_page_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(start_page_test)
add_test(NAME start_page_test COMMAND start_page_test)

add_executable(sign_ins_page_test sign_ins_page_test.c)
target_link_libraries(sign_ins_page_test PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator_counting)
target_include_directories(sign_ins_page_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src
    ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(sign_ins_page_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/sign-ins-page-test"
    OPENCODE_PATH="$<TARGET_FILE:told_application>")
add_dependencies(sign_ins_page_test told_application)
set_target_properties(sign_ins_page_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(sign_ins_page_test)
add_test(NAME sign_ins_page_test COMMAND sign_ins_page_test)

add_executable(opencode_models_page_test opencode_models_page_test.c)
target_link_libraries(opencode_models_page_test PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator_counting)
target_include_directories(opencode_models_page_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src
    ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(opencode_models_page_test PRIVATE
    SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/opencode-models-page-test" OPENCODE_PATH="$<TARGET_FILE:told_application>")
add_dependencies(opencode_models_page_test told_application)
set_target_properties(opencode_models_page_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(opencode_models_page_test)
add_test(NAME opencode_models_page_test COMMAND opencode_models_page_test)

add_executable(home_page_test home_page_test.c)
target_link_libraries(home_page_test PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator_counting)
target_include_directories(home_page_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src
    ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(home_page_test PRIVATE
    SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}/home-page-test" OPENCODE_PATH="$<TARGET_FILE:told_application>")
add_dependencies(home_page_test told_application)
set_target_properties(home_page_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(home_page_test)
add_test(NAME home_page_test COMMAND home_page_test)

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
        TOLD_APPLICATION_PATH="$<TARGET_FILE:told_application>")
    set_tests_properties(${name} PROPERTIES TIMEOUT 900 SKIP_RETURN_CODE 77)
    add_dependencies(${name} opencode-loader weivel_core_shared runtime forebay_library told_application)
endfunction()

add_loader_proof(register_test)
target_compile_definitions(register_test PRIVATE STANDARD_PATH="${PROJECT_SOURCE_DIR}/standard.json"
    STOPPED_LOADER_PATH="$<TARGET_FILE:stopped_loader>" ENTRY_FILE_PATH="$<TARGET_FILE:entry_file>")
add_dependencies(register_test stopped_loader entry_file)

add_loader_proof(keeper_test)
target_compile_definitions(keeper_test PRIVATE KEEPING_LOADER_PATH="$<TARGET_FILE:keeping_loader>")
add_dependencies(keeper_test keeping_loader)

add_loader_proof(start_test)
target_compile_definitions(start_test PRIVATE KEEPING_LOADER_PATH="$<TARGET_FILE:keeping_loader>")
add_dependencies(start_test keeping_loader)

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
        TERMINAL_LIBRARY_DECLARATION_PATH="${spisor_library_SOURCE_DIR}/host/test/stand_in_terminal.json"
        SCREENS_PATH="${CMAKE_CURRENT_BINARY_DIR}/screens")
endif()

set_property(SOURCE ${PROJECT_SOURCE_DIR}/src/launch.c APPEND PROPERTY INCLUDE_DIRECTORIES ${spisor_library_SOURCE_DIR}/runtime/src)

# The program that takes a test's word for it that a terminal is attached.
add_executable(drawing_loader ${loader_program_sources} ${PROJECT_SOURCE_DIR}/src/layers.c
    $<TARGET_OBJECTS:cli_terminal_attached_test_hook>)
target_link_libraries(drawing_loader PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator)
set_target_properties(drawing_loader PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(drawing_loader)

# The program with layers of no provider, which do what files tell them, and waits that end late where a variable says so.
add_executable(keeping_loader ${loader_program_sources} stand_in_layers.c late_waits.c)
target_compile_definitions(keeping_loader PRIVATE spisor_program_wait_for_asker=wait_late_for_asker)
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
