# The pinned raster source has already passed the fog patch's digest check.
function(jfg_specialize_d3d12_raster variable)
    set(text "${${variable}}")
    set(start "            RasterShaderText shaderText = generateShaderText(desc, useMSAA);")
    set(last "            blobVS->Release();")
    string(FIND "${text}" "${start}" begin)
    string(FIND "${text}" "${last}" end)
    if(begin LESS 0 OR end LESS begin)
        message(FATAL_ERROR "Unrecognized pinned D3D12 specialization path")
    endif()
    string(LENGTH "${last}" last_size)
    math(EXPR end "${end} + ${last_size}")
    string(SUBSTRING "${text}" 0 ${begin} before)
    string(SUBSTRING "${text}" ${end} -1 after)
    set(text "${before}            createSpecializedDxil(device, desc, useMSAA, *shaderCompiler,
                generateShaderText(desc, useMSAA).pixelShader, vertexShader, pixelShader);${after}")
    string(REPLACE [=[#include "rt64_render_target.h"]=] [=[#include "rt64_render_target.h"
#ifdef _WIN32
#include "rt64_raster_dxil.hpp"
#endif]=] text "${text}")
    set(${variable} "${text}" PARENT_SCOPE)
endfunction()

# All RT64 consumers must see the same ShaderCompiler class layout.
set(header "src/render/rt64_shader_compiler.h")
file(READ "${jfg_capacity_original_root}/${header}" contents)
string(REPLACE "\r\n" "\n" contents "${contents}")
string(SHA256 digest "${contents}")
if(NOT digest STREQUAL "f6337185da0e79c3297bbe398d170025c6624f0442444ce19836a53d94d4037a")
    message(FATAL_ERROR "Pinned RT64 shader compiler header changed")
endif()
string(REPLACE [=[#include "common/rt64_plume.h"]=] [=[#include "common/rt64_plume.h"
#include "rt64_dxil_cache.hpp"]=] contents "${contents}")
string(REPLACE "    struct ShaderCompiler {" "    struct ShaderCompiler {
        mutable jfg::renderer::DxilPixelCache pixelCache;" contents "${contents}")
file(CONFIGURE OUTPUT "${jfg_capacity_source}/${header}" CONTENT "${contents}" @ONLY)
configure_file("${CMAKE_CURRENT_LIST_DIR}/../../src/renderer/d3d12/rt64_dxil_cache.hpp"
    "${jfg_capacity_source}/src/render/rt64_dxil_cache.hpp" COPYONLY)
