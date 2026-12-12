// Gamma do jogo (rampa de SetGammaRamp) aplicada por olho, igual ao passe do patch HD, mais a curva de escurecimento (fase 8a).
// Compilar: fxc /nologo /T ps_2_0 /E main /Vn g_gammaPS /Fh gamma_ps.h gamma_ps.hlsl
// curve.x = expoente - 1 (0 = sem escurecimento), curve.y = 1 / ponto de corte (0..1 da luminancia): abaixo dele a cor e multiplicada por (l/corte)^expoente
sampler img : register(s0);
sampler lut : register(s1);
float4 curve : register(c0);
float4 main(float2 uv : TEXCOORD0) : COLOR {
    float3 c = tex2D(img, uv).rgb * (255.0 / 256.0) + 0.5 / 256.0;
    float3 o = float3(tex2D(lut, float2(c.r, 0.5)).r, tex2D(lut, float2(c.g, 0.5)).g, tex2D(lut, float2(c.b, 0.5)).b);
    float l = dot(o, float3(0.299, 0.587, 0.114));
    o *= pow(saturate(l * curve.y), curve.x);
    return float4(o, 1);
}
