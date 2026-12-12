// Fase 8d-1: cor da textura do cenario estatico, sem a luz fixa do jogo. Roda com o vs_1_1 do proprio jogo (Static_Lightmapped*),
// que entrega oT0 = uv da textura base, oT1 = uv do detalhe, oT2 = uv do lightmap, oD0 = cor do vertice (luz embutida, ignorada).
// Amostradores do jogo: s0 = lmTexBase, s1 = lmTexDetail, s2 = lmTexLmap. Alfa = t0.a * v0.a, igual ao do jogo (teste de alfa igual).
// Compilar: fxc /nologo /T ps_2_0 /E mainBase /Vn g_albedoBasePS /Fh albedo_base_ps.h albedo_ps.hlsl
//           fxc /nologo /T ps_2_0 /E mainDetail /Vn g_albedoDetailPS /Fh albedo_detail_ps.h albedo_ps.hlsl
sampler base : register(s0);
sampler det : register(s1);
float4 mainBase(float2 t0 : TEXCOORD0, float4 v0 : COLOR0) : COLOR {
    float4 b = tex2D(base, t0);
    return float4(b.rgb, b.a * v0.a);
}
float4 mainDetail(float2 t0 : TEXCOORD0, float2 t1 : TEXCOORD1, float4 v0 : COLOR0) : COLOR {
    float4 b = tex2D(base, t0);
    float3 d = tex2D(det, t1).rgb;
    return float4(saturate(b.rgb * d * 2.0), b.a * v0.a);
}
