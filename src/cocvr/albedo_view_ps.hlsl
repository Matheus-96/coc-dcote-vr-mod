// Fase 8d-1: vista de diagnostico do buffer de cor da textura (tecla [Light] AlbedoViewKey).
// Pixel cujo cenario gravado e a superficie visivel (profundidade do buffer == profundidade final do jogo): mostra a cor da textura gravada.
// Os outros (personagens, moveis, bracos, ceu, nada gravado): a imagem do jogo em azul escuro = caminho antigo do feixe.
// Compilar: fxc /nologo /T ps_2_0 /E main /Vn g_albedoViewPS /Fh albedo_view_ps.h albedo_view_ps.hlsl
// c0: x = tolerancia da comparacao de profundidade, y = 1 se o buffer foi gravado nesta passada
sampler img : register(s0);
sampler alb : register(s1);
sampler dgame : register(s2);
sampler dalb : register(s3);
float4 c0 : register(c0);
float4 main(float2 uv : TEXCOORD0) : COLOR {
    float3 c = tex2D(img, uv).rgb;
    float l = dot(c, float3(0.299, 0.587, 0.114));
    float dg = tex2D(dgame, uv).r;
    float da = tex2D(dalb, uv).r;
    float ok = (c0.y > 0.5 && abs(dg - da) <= c0.x && dg < 0.99999) ? 1.0 : 0.0;
    float3 a = tex2D(alb, uv).rgb;
    return float4(lerp(l * float3(0.25, 0.3, 0.6), a, ok), 1);
}
