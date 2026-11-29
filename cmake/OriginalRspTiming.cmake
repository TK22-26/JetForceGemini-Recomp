# Optional original-microcode pipeline used to qualify physical device timing.
set(JFG_CEN64_SOURCE_DIR "" CACHE PATH "Pinned CEN64 source for original RSP timing measurements")
set(JFG_RSP_NATIVE_PROGRAM "" CACHE FILEPATH "Private graphics microcode used for native RSP block compilation")
set(JFG_RSP_NATIVE_AUDIO_PROGRAM "" CACHE FILEPATH "Optional private audio microcode for native RSP block compilation")
if(JFG_CEN64_SOURCE_DIR)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
       NOT CMAKE_C_COMPILER_ARCHITECTURE_ID MATCHES "^(x64|X64|AMD64)$")
        message(FATAL_ERROR "The original RSP timing backend currently supports MSVC x64")
    endif()
    find_package(Git REQUIRED)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${JFG_CEN64_SOURCE_DIR}" OUTPUT_VARIABLE cen64_revision
        OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(NOT cen64_revision STREQUAL "e0641c8452a3ae8edcd2bf4e46794bb4eaafc076")
        message(FATAL_ERROR "Unqualified original RSP pipeline revision")
    endif()
    execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=all
        WORKING_DIRECTORY "${JFG_CEN64_SOURCE_DIR}" OUTPUT_VARIABLE cen64_changes
        OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    if(cen64_changes)
        message(FATAL_ERROR "Use a clean checkout of the pinned CEN64 timing source")
    endif()
    set(cen "${JFG_CEN64_SOURCE_DIR}")
    configure_file("${cen}/common.h.in" "${CMAKE_CURRENT_BINARY_DIR}/original-rsp/common.h")
    file(GLOB rsp_sources CONFIGURE_DEPENDS "${cen}/rsp/*.c" "${cen}/arch/x86_64/rsp/*.c")
    set(rsp_includes "${CMAKE_CURRENT_BINARY_DIR}/original-rsp" "${cen}" "${cen}/arch/x86_64"
        "${cen}/os/common" "${cen}/os/winapi" "${cen}/os/windows/x86_64")
    set(rsp_definitions __SSSE3__ __SSE4_1__ __builtin_bswap64=_byteswap_uint64 _CRT_SECURE_NO_WARNINGS)
    if(JFG_RSP_NATIVE_PROGRAM OR JFG_BUILD_TESTS)
        add_executable(jfg_rsp_native_codegen EXCLUDE_FROM_ALL scripts/build/rsp_native_codegen.c "${cen}/rsp/decoder.c")
        target_include_directories(jfg_rsp_native_codegen PRIVATE src/boot/rcp ${rsp_includes})
        target_compile_definitions(jfg_rsp_native_codegen PRIVATE ${rsp_definitions})
    endif()
    function(jfg_compile_rsp_program output program folder)
        set(header "${folder}/jfg_rsp_native_kernels.inc")
        add_custom_command(OUTPUT "${header}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${folder}"
            COMMAND jfg_rsp_native_codegen "${program}" "${header}.tmp" ${ARGN}
            COMMAND "${CMAKE_COMMAND}" -E rename "${header}.tmp" "${header}"
            DEPENDS jfg_rsp_native_codegen "${program}" ${ARGN} VERBATIM)
        set(${output} "${header}" PARENT_SCOPE)
    endfunction()
    if(JFG_RSP_NATIVE_PROGRAM)
        set(rsp_native_dir "${CMAKE_CURRENT_BINARY_DIR}/original-rsp/native")
        jfg_compile_rsp_program(rsp_kernel_header "${JFG_RSP_NATIVE_PROGRAM}" "${rsp_native_dir}" ${JFG_RSP_NATIVE_AUDIO_PROGRAM})
        # The native executor shares private stages with the pinned pipeline.
        list(REMOVE_ITEM rsp_sources "${cen}/rsp/pipeline.c")
        list(APPEND rsp_sources src/boot/rcp/rsp_native_block.c "${rsp_kernel_header}")
    endif()
    add_library(jfg_original_rsp STATIC ${rsp_sources} "${cen}/common/reciprocal.c"
        "${cen}/common/one_hot.c" src/boot/rcp/original_rsp.c src/boot/rcp/display_work.c
        src/boot/rcp/raster_memory.c)
    # The instruction pipeline crosses several C translation units per cycle.
    # Let the release linker inline these calls within the pinned RSP library.
    set_property(TARGET jfg_original_rsp PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    set_source_files_properties("${cen}/rsp/cp0.c" PROPERTIES COMPILE_DEFINITIONS
        "RSP_MFC0=jfg_cen64_mfc0;RSP_MTC0=jfg_cen64_mtc0")
    target_include_directories(jfg_original_rsp PRIVATE ${rsp_includes})
    target_compile_definitions(jfg_original_rsp PRIVATE ${rsp_definitions})
    if(JFG_RSP_NATIVE_PROGRAM)
        target_include_directories(jfg_original_rsp PRIVATE "${rsp_native_dir}")
        target_compile_definitions(jfg_original_rsp PRIVATE JFG_RSP_NATIVE_BLOCKS)
    endif()
endif()
