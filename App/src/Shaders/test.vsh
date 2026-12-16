cbuffer Constants {
    float4x4 g_WorldView;
    float4x4 g_Proj;
    int g_ReversedWindingOrder;
    float3 g_Padding;
};

struct VSInput {
    float3 Pos : ATTRIB0;
};

struct PSInput {
    float4 Pos     : SV_POSITION;
    float3 ViewPos : POSITION0;
    int ReversedWinding : FLAG0;
};

void main(in VSInput VSIn, out PSInput PSIn) {
    float4 viewPos = mul(float4(VSIn.Pos, 1.0), g_WorldView);
    PSIn.ViewPos   = viewPos.xyz;
    PSIn.Pos       = mul(viewPos, g_Proj);
    PSIn.ReversedWinding = g_ReversedWindingOrder;
}