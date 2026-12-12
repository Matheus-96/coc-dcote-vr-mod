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

// Fase 8e-4 (normal de vertice dos NPCs): com o buffer de angulo (2o alvo, COLOR1), todos os desenhos repetidos gravam tambem COLOR1.
// Cenario e moveis: COLOR1 = 0 (a luz acha a normal pela profundidade). NPC: COLOR1 = (N.L, 0, 0, 1), com L vindo do vs do proprio jogo
// (Skinning_*: oD0 = direcao da luz no espaco do relevo x 0,5 + 0,5; o mod troca c86/c87/c89/c91/c93 para que essa luz seja a lanterna)
// e N do mapa de relevo como no ps do jogo (s1 = lmTexDetail, n = t1.rgb + t1.a x c3 "deswizzle", em _bx2). Sem mapa de relevo: N = (0,0,1).
//   fxc /nologo /T ps_2_0 /E mainBase2 /Vn g_albedoBase2PS /Fh albedo_base2_ps.h albedo_ps.hlsl
//   fxc /nologo /T ps_2_0 /E mainDetail2 /Vn g_albedoDetail2PS /Fh albedo_detail2_ps.h albedo_ps.hlsl
//   fxc /nologo /T ps_2_0 /E mainNpcBump /Vn g_albedoNpcBumpPS /Fh albedo_npcbump_ps.h albedo_ps.hlsl
//   fxc /nologo /T ps_2_0 /E mainNpcFlat /Vn g_albedoNpcFlatPS /Fh albedo_npcflat_ps.h albedo_ps.hlsl
float3 deswizzle : register(c3);
struct Out2 { float4 c : COLOR0; float4 n : COLOR1; };
Out2 mainBase2(float2 t0 : TEXCOORD0, float4 v0 : COLOR0) { Out2 o; o.c = mainBase(t0, v0); o.n = 0; return o; }
Out2 mainDetail2(float2 t0 : TEXCOORD0, float2 t1 : TEXCOORD1, float4 v0 : COLOR0) { Out2 o; o.c = mainDetail(t0, t1, v0); o.n = 0; return o; }
Out2 mainNpcBump(float2 t0 : TEXCOORD0, float2 t1 : TEXCOORD1, float4 v0 : COLOR0) {
    Out2 o; o.c = mainBase(t0, v0);
    float4 nm = tex2D(det, t1);
    float3 N = normalize((nm.rgb + nm.a * deswizzle) * 2.0 - 1.0);
    float3 L = normalize(v0.rgb * 2.0 - 1.0);
    o.n = float4(saturate(dot(N, L)), 0, 0, 1);
    return o;
}
Out2 mainNpcFlat(float2 t0 : TEXCOORD0, float4 v0 : COLOR0) {
    Out2 o; o.c = mainBase(t0, v0);
    float3 L = normalize(v0.rgb * 2.0 - 1.0);
    o.n = float4(saturate(L.z), 0, 0, 1);
    return o;
}
