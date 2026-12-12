// Gamma do jogo (rampa de SetGammaRamp) aplicada por olho, igual ao passe do patch HD.
// Compilar: fxc /nologo /T ps_2_0 /E main /Vn g_gammaPS /Fh gamma_ps.h gamma_ps.hlsl
sampler img : register(s0);
sampler lut : register(s1);
float4 main(float2 uv : TEXCOORD0) : COLOR {
    float3 c = tex2D(img, uv).rgb * (255.0 / 256.0) + 0.5 / 256.0;
    return float4(tex2D(lut, float2(c.r, 0.5)).r, tex2D(lut, float2(c.g, 0.5)).g, tex2D(lut, float2(c.b, 0.5)).b, 1);
}
