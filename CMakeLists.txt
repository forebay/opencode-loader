cmake_minimum_required(VERSION 3.19)
project(opencode_loader C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(opencode_loader_forebay ${CMAKE_CURRENT_SOURCE_DIR}/siblings/forebay-library)
set(opencode_loader_library ${opencode_loader_forebay}/siblings/library)
if(NOT EXISTS ${opencode_loader_library}/CMakeLists.txt)
    message(FATAL_ERROR "siblings/forebay-library and its nested library are missing: run naula siblings")
endif()
include(${opencode_loader_library}/cmake/sanitizers.cmake)
option(OPENCODE_LOADER_TESTS "Build the tests, and the host proof kit they run on" ON)
set(SPISOR_HOST_PROOF_KIT ${OPENCODE_LOADER_TESTS})
set(SPISOR_PROGRAM ON)
add_subdirectory(${opencode_loader_forebay} ${PROJECT_BINARY_DIR}/siblings/forebay-library EXCLUDE_FROM_ALL)
include(${opencode_loader_library}/cmake/allocation_check.cmake)
include(${opencode_loader_library}/cmake/link_graph.cmake)
spisor_refuse_plain_allocation(${CMAKE_CURRENT_SOURCE_DIR}/src)

# The program holds the entry as text, so no install can lose the file it writes.
set(entry_script ${CMAKE_CURRENT_SOURCE_DIR}/entry/spisor.js)
set(generated ${CMAKE_CURRENT_BINARY_DIR}/generated)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${entry_script})
file(READ ${entry_script} entry_script_bytes HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," entry_script_bytes "${entry_script_bytes}")
file(CONFIGURE OUTPUT ${generated}/entry_script.c
    CONTENT "#include \"entry_script.h\"\n\nconst char ENTRY_SCRIPT[] = {@entry_script_bytes@0x00};\n" @ONLY)

add_library(opencode_loader_objects OBJECT src/default_model.c src/entry.c src/desktop_app.c src/find_command.c src/home.c
    src/opencode_config.c src/others.c src/start_words.c src/version.c ${generated}/entry_script.c)
target_include_directories(opencode_loader_objects PUBLIC src)
target_link_libraries(opencode_loader_objects PUBLIC spisor_program)
spisor_strict_warnings(opencode_loader_objects)
# The JSON editor of runtime, which spisor_program holds and no public header offers yet.
set_property(SOURCE src/default_model.c src/opencode_config.c APPEND PROPERTY INCLUDE_DIRECTORIES ${opencode_loader_library}/runtime/src)

# What opens a page in a terminal, apart from what this program keeps for OpenCode.
add_library(opencode_loader_pages OBJECT src/front_door_provider.c src/home_page.c src/models_page.c src/open_pages.c
    src/opencode_answers.c src/opencode_models.c src/opencode_models_page.c src/page_change.c src/page_news.c src/page_question.c src/page_reply.c
    src/session_words.c src/sessions_page.c src/shared_pages.c src/sign_ins.c src/sign_ins_page.c src/start_model.c src/start_page.c
    src/start_wish.c src/recent_models.c)
target_include_directories(opencode_loader_pages PUBLIC src ${opencode_loader_forebay}/include)
target_link_libraries(opencode_loader_pages PUBLIC spisor_program)
spisor_strict_warnings(opencode_loader_pages)

# The clock no change of the time moves, of runtime too.
set_property(SOURCE src/launch.c APPEND PROPERTY INCLUDE_DIRECTORIES ${opencode_loader_library}/runtime/src)
set(loader_program_sources main.c open.c launch.c register.c keeper.c need.c)
list(TRANSFORM loader_program_sources PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/src/)
add_executable(opencode-loader ${loader_program_sources} src/layers.c)
target_link_libraries(opencode-loader PRIVATE opencode_loader_objects opencode_loader_pages spisor_allocator)
spisor_strict_warnings(opencode-loader)

if(OPENCODE_LOADER_TESTS)
    set(opencode_loader_bundle ${PROJECT_BINARY_DIR}/bundles/opencode-loader)
    # The kit has what stages it.
    add_custom_target(opencode_loader_bundle
        COMMAND stage_bundle native-host ${opencode_loader_bundle} ${CMAKE_CURRENT_SOURCE_DIR}/host.json
            $<TARGET_FILE:opencode-loader> $<TARGET_FILE:weivel_core_shared> $<TARGET_FILE:weivel_standard_shared>
        VERBATIM)
    add_dependencies(opencode_loader_bundle stage_bundle opencode-loader weivel_core_shared weivel_standard_shared)
    # A catalog offers a program with pages only beside a library that draws.
    add_custom_target(drawing_bundle
        COMMAND stage_bundle library ${PROJECT_BINARY_DIR}/bundles/terminal-pages
            ${opencode_loader_library}/host/test/stand_in_terminal.json $<TARGET_FILE:stand_in_terminal>
        VERBATIM)
    add_dependencies(drawing_bundle stage_bundle stand_in_terminal)
endif()

if(OPENCODE_LOADER_TESTS AND CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    enable_testing()
    include(${opencode_loader_library}/cmake/test_timeouts.cmake)
    spisor_refuse_unbounded_tests("${CMAKE_CURRENT_SOURCE_DIR}")
    add_subdirectory(test)
    # Visual Studio builds by name only what this folder declares.
    add_custom_target(test_programs)
    add_dependencies(test_programs spisor_host stage_bundle spisor_host_bundles typescript_host_bundle runtime_testing entry_file
        opencode_loader_bundle drawing_bundle)
endif()

spisor_refuse_test_only_links("${CMAKE_CURRENT_SOURCE_DIR}")
