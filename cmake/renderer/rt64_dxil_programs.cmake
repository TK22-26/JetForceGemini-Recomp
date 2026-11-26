# Registered in RT64's directory so the linked library and the variant headers
# belong to the same CMake build graph.
function(jfg_build_d3d12_raster_programs)
    set(source "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../../src/renderer/d3d12")
    set(dxc_dir "${CMAKE_CURRENT_SOURCE_DIR}/src/contrib/dxc/bin/x64")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/jfg-dxil")
    set(library "${CMAKE_BINARY_DIR}/src/shaders/RasterVSLibrary.hlsl.dxil")
    file(MAKE_DIRECTORY "${output}")
    foreach(variant RANGE 0 7)
        math(EXPR rect "${variant} & 1")
        math(EXPR depth "(${variant} >> 1) & 1")
        math(EXPR smooth "(${variant} >> 2) & 1")
        set(name "jfg_raster_vertex_${variant}")
        set(entry "${output}/${name}.lib")
        set(header "${output}/${name}.hpp")
        add_custom_command(OUTPUT "${header}" BYPRODUCTS "${entry}" "${output}/${name}.dxil"
            COMMAND "${dxc_dir}/dxc.exe" "${source}/raster_vertex.hlsl"
                -I "${CMAKE_CURRENT_SOURCE_DIR}/src" -E VSMain -T lib_6_3
                -Qstrip_debug -Qstrip_reflect -D "JFG_RECT=${rect}"
                -D "JFG_PRIM_DEPTH=${depth}" -D "JFG_SMOOTH=${smooth}" -Fo "${entry}"
            COMMAND "${dxc_dir}/dxc.exe" -link "${entry};${library}" -E VSMain -T vs_6_3
                -Fo "${output}/${name}.dxil" -Fh "${header}" -Vn "${name}"
            DEPENDS "${library}" "${source}/raster_vertex.hlsl" "${dxc_dir}/dxc.exe"
                "${dxc_dir}/dxcompiler.dll" "${dxc_dir}/dxil.dll"
            VERBATIM)
        target_sources(rt64 PRIVATE "${header}")
    endforeach()
    # DXIL is portable across devices. Invalidate it when the compiler, validator,
    # compilation options or link routine changes. Shader sources are keyed per entry.
    set(fingerprint "")
    foreach(input IN ITEMS "${dxc_dir}/dxcompiler.dll" "${dxc_dir}/dxil.dll"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/render/rt64_shader_compiler.cpp"
            "${source}/rt64_raster_dxil.hpp" "${source}/rt64_dxil_cache.cpp")
        file(SHA256 "${input}" digest)
        string(APPEND fingerprint "${digest}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${input}")
    endforeach()
    string(SHA256 digest "${fingerprint}")
    string(SUBSTRING "${digest}" 0 16 version)
    target_sources(rt64 PRIVATE "${source}/rt64_dxil_cache.cpp")
    set_source_files_properties("${source}/rt64_dxil_cache.cpp" PROPERTIES
        COMPILE_DEFINITIONS "JFG_DXIL_CACHE_VERSION=0x${version}ULL")
    target_include_directories(rt64 PRIVATE "${source}" "${output}"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/contrib/plume/contrib/D3D12MemoryAllocator/include")
endfunction()
cmake_language(DEFER CALL jfg_build_d3d12_raster_programs)
