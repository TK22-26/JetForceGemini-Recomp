#pragma once

#include <cstddef>
#include "jfg_raster_vertex_0.hpp"
#include "jfg_raster_vertex_1.hpp"
#include "jfg_raster_vertex_2.hpp"
#include "jfg_raster_vertex_3.hpp"
#include "jfg_raster_vertex_4.hpp"
#include "jfg_raster_vertex_5.hpp"
#include "jfg_raster_vertex_6.hpp"
#include "jfg_raster_vertex_7.hpp"

struct JfgVertexProgram {
    const unsigned char* data;
    std::size_t size;
};
// Rectangle, effective primitive depth and smooth shading occupy bits 0, 1 and 2.
static constexpr JfgVertexProgram jfg_raster_vertices[] = {
    {jfg_raster_vertex_0, sizeof(jfg_raster_vertex_0)},
    {jfg_raster_vertex_1, sizeof(jfg_raster_vertex_1)},
    {jfg_raster_vertex_2, sizeof(jfg_raster_vertex_2)},
    {jfg_raster_vertex_3, sizeof(jfg_raster_vertex_3)},
    {jfg_raster_vertex_4, sizeof(jfg_raster_vertex_4)},
    {jfg_raster_vertex_5, sizeof(jfg_raster_vertex_5)},
    {jfg_raster_vertex_6, sizeof(jfg_raster_vertex_6)},
    {jfg_raster_vertex_7, sizeof(jfg_raster_vertex_7)},
};
