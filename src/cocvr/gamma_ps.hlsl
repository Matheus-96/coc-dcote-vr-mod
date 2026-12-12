// Gamma do jogo (rampa de SetGammaRamp) aplicada por olho, igual ao passe do patch HD, mais a curva de escurecimento (fase 8a)
// e o feixe da lanterna (fase 8b), que le a profundidade da cena (INTZ).
// Compilar: fxc /nologo /T ps_2_0 /E main /Vn g_gammaPS /Fh gamma_ps.h gamma_ps.hlsl
// c0: x = expoente - 1 (0 = sem escurecimento), y = 1 / ponto de corte, z = 1 mostra a profundidade em cinza (diagnostico), w = feixe ligado (0/1)
// c1: x = P22, y = P32 da projecao (z linear = P32 / (d + P22)), z = 1 / distancia do cinza de diagnostico, w = 1 / alcance
// c2: xyz = posicao da luz no espaco do olho (unidades do jogo; -Z = frente), w = cos do cone externo
// c3: xyz = direcao do feixe (unitaria), w = 1 / (cos interno - cos externo)
// c4: rgb = cor do feixe, w = piso (luz minima sobre o pixel iluminado)
// c5: x = ganho sobre a cor da cena, z = saturacao da cor da cena dentro do feixe (1 = igual, >1 = mais colorido), y = expoente do realce de sombras (0 = so ganho; 0,5 = a luz leva o pixel perto de raiz da luminancia, preservando matiz e textura)
sampler img : register(s0);
sampler lut : register(s1);
sampler dep : register(s2);
float4 c0 : register(c0);
float4 c1 : register(c1);
float4 c2 : register(c2);
float4 c3 : register(c3);
float4 c4 : register(c4);
float4 c5 : register(c5);
float4 main(float2 uv : TEXCOORD0, float2 rxy : TEXCOORD1) : COLOR {
    float3 c = tex2D(img, uv).rgb * (255.0 / 256.0) + 0.5 / 256.0;
    float3 o = float3(tex2D(lut, float2(c.r, 0.5)).r, tex2D(lut, float2(c.g, 0.5)).g, tex2D(lut, float2(c.b, 0.5)).b);
    float l = dot(o, float3(0.299, 0.587, 0.114));
    float3 dk = o * pow(saturate(l * c0.y), c0.x);
    float d = tex2D(dep, uv).r;
    float zl = c1.y / (d + c1.x);
    float3 P = float3(rxy * zl, -zl);
    float3 V = P - c2.xyz;
    float dist = max(length(V), 0.001);
    float k = saturate((dot(V, c3.xyz) / dist - c2.w) * c3.w);
    k = k * k * (3.0 - 2.0 * k);
    float att = saturate(1.0 - dist * c1.w);
    float f = k * att * att * c0.w * (d < 0.99999 ? 1.0 : 0.0);
    float lift = pow(max(l, 0.01), -c5.y);                       // realce hue-preserving: sombras fundas sobem mais, mas mantem o contraste da textura
    float3 os = saturate(l + (o - l) * c5.z);                    // reforco de saturacao: realca a cor que a cena ja tem
    float3 lit = saturate(c4.rgb * (os * lift * c5.x + c4.w));
    float3 outc = lerp(dk, max(lit, dk), f);
    float g = saturate(zl * c1.z);
    return float4(lerp(outc, float3(g, g, g), c0.z), 1);
}
