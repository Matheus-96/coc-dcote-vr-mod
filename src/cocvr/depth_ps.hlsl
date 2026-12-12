// Sonda 8a: le uma textura de profundidade (INTZ) e a escreve como cinza.
// Compilar: fxc /nologo /T ps_2_0 /E main /Vn g_depthPS /Fh depth_ps.h depth_ps.hlsl
sampler z : register(s0);
float4 main(float2 uv : TEXCOORD0) : COLOR {
    float d = tex2D(z, uv).r;
    return float4(d, d, d, 1);
}
