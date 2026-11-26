#include "shared/rt64_render_params.h"
#include "shared/rt64_f3d_defines.h"
void RasterVS(const RenderParams rp, in float4 position, in float2 uv, in float4 color,
              out float4 transformed, out float2 textureUV, out float4 smoothColor, out float4 flatColor);
[shader("vertex")]
void VSMain(in float4 position : POSITION, in float2 uv : TEXCOORD, in float4 color : COLOR,
            out float4 transformed : SV_POSITION, out float2 textureUV : TEXCOORD,
            out float4 smoothColor : COLOR0, noperspective out float linearAlpha : TEXCOORD1
#if !JFG_SMOOTH
            ,out float4 flatColor : COLOR1
#endif
) {
#if JFG_SMOOTH
    float4 flatColor;
#endif
    // RasterVS reads only rectangle geometry and the effective depth source.
    RenderParams rp = (RenderParams)0;
    rp.flags = JFG_RECT;
    rp.omL = JFG_PRIM_DEPTH ? G_ZS_PRIM : G_ZS_PIXEL;
    RasterVS(rp, position, uv, color, transformed, textureUV, smoothColor, flatColor);
    linearAlpha = smoothColor.a;
}
