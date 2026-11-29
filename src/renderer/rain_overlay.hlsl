struct RainConstants { uint2 extent; uint2 padding; };
[[vk::push_constant]] ConstantBuffer<RainConstants> params : register(b0);
Texture2D<float4> changedColor : register(t1);
Texture2D<uint> changedMask : register(t2);
// x holds the original before/after RGB5551 values. y identifies pixels
// whose pre-rain value was the native world image. z holds premultiplied rain.
StructuredBuffer<uint3> rain : register(t3);
struct BrushRect { float2 origin; float2 extent; uint rgb; };
StructuredBuffer<BrushRect> brushes : register(t4);
struct BrushVertex { float4 position : SV_Position; nointerpolation uint rgb : COLOR; };
BrushVertex BrushVS(uint vertex : SV_VertexID,uint instance : SV_InstanceID) {
    static const float2 corners[6]={float2(0,0),float2(1,0),float2(1,1),float2(0,0),float2(1,1),float2(0,1)};
    BrushRect rect=brushes[instance];
    float2 p=(rect.origin+rect.extent*corners[vertex])/float2(320,240);
    BrushVertex output;
    output.position=float4(p*float2(2,-2)+float2(-1,1),0,1);
    output.rgb=rect.rgb;
    return output;
}
float4 BrushPS(BrushVertex vertex) : SV_TARGET {
    uint rgb=vertex.rgb;
    return float4((rgb>>16)&31,(rgb>>8)&31,rgb&31,0)/31.0;
}
uint encode5551(float4 c) {
    uint4 v = uint4(round(saturate(c)*float4(31,31,31,1)));
    return (v.r<<11)|(v.g<<6)|(v.b<<1)|v.a;
}
float4 decode5551(uint v) {
    return float4((v>>11)&31,(v>>6)&31,(v>>1)&31,v&1)/float4(31,31,31,1);
}
uint2 nativePixel(float2 uv) {
    return min(uint2(uv*params.extent),params.extent-1);
}
float4 OverlayPS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_TARGET {
    uint2 xy = nativePixel(uv);
    if (changedMask.Load(int3(xy,0)) == 0) discard;
    float4 base = changedColor.Load(int3(xy,0));
    uint3 info = rain[xy.y*params.extent.x+xy.x];
    uint before = info.x & 65535, after = info.x >> 16;
    if (before == after || encode5551(base) != after) return base;
    if (info.y != 0) discard;
    return decode5551(before);
}
float4 DropPS(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_TARGET {
    uint2 xy = nativePixel(uv);
    uint3 info = rain[xy.y*params.extent.x+xy.x];
    if (info.z == 0) discard;
    if (changedMask.Load(int3(xy,0)) != 0) {
        uint before = info.x & 65535, after = info.x >> 16;
        if (before == after || encode5551(changedColor.Load(int3(xy,0))) != after) discard;
    }
    uint rgba = info.z;
    return float4(rgba>>24,(rgba>>16)&255,(rgba>>8)&255,rgba&255)/255.0;
}
