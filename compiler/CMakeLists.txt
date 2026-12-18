cmake_minimum_required(VERSION 3.16)
project(iphc C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Enable strict warnings
add_compile_options(-Wall -Wextra)

# Build the iphc compiler executable
add_executable(iphc
    main.c
    clex/clex.c
    cparse/cparse.c
    codegen/codegen.c
)

# Allow files to include headers cleanly
target_include_directories(iphc PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/clex
    ${CMAKE_CURRENT_SOURCE_DIR}/cparse
    ${CMAKE_CURRENT_SOURCE_DIR}/codegen
)

# Copy runtime/iph_runtime.h into the build folder next to iphc
# so main.c's resolve_runtime_path() finds it automatically
add_custom_command(TARGET iphc POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:iphc>/runtime
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/iph_runtime.h
        $<TARGET_FILE_DIR:iphc>/runtime/iph_runtime.h
)
install(TARGETS iphc DESTINATION bin)
install(FILES runtime/iph_runtime.h DESTINATION include/iph)

# Copy built-in .h.iph standard headers into build/include/iph/ for local runs
add_custom_command(TARGET iphc POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:iphc>/include/iph
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_CURRENT_SOURCE_DIR}/std
        $<TARGET_FILE_DIR:iphc>/include/iph
)

# Install built-in .h.iph standard headers into /usr/local/include/iph/
install(DIRECTORY std/ DESTINATION include/iph FILES_MATCHING PATTERN "*.h.iph")
