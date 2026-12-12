// Fase 8d-2: passe de gamma com a luz nova da lanterna sobre a cor da textura (buffer da 8d-1). ps_3_0 exige vs_3_0, dai o vs de passagem.
// Pixel de cenario estatico visivel (buffer gravado e profundidade do buffer == final do jogo):
//     escurecido + cor da textura x cone x queda x N.L x cor da luz x BeamLight, com N reconstruida da profundidade do buffer (so cenario).
// Os outros pixels (personagens, moveis, bracos, ceu): o feixe aprovado da 8b/8c, copia fiel de gamma_ps.hlsl.
// Compilar: fxc /nologo /T vs_3_0 /E mainVS /Vn g_lightVS /Fh light_vs.h light.hlsl
//           fxc /nologo /T ps_3_0 /E mainPS /Vn g_lightPS /Fh light_ps.h light.hlsl
// c0..c5 iguais aos de gamma_ps.hlsl. Novos:
// c6: x = 1/largura, y = 1/altura, z = tanH, w = tanV (projecao simetrica do frame)
// c7: rgb = cor da luz x BeamLight, w = tolerancia da comparacao de profundidade
// c8: x = 1 se o buffer foi gravado nesta passada, y = distancia dos vizinhos da normal (pixels), z = forca do feixe antigo nos pixels fora do buffer (BeamObj)
sampler img : register(s0);
sampler lut : register(s1);
sampler dep : register(s2);
sampler alb : register(s3);
sampler dalb : register(s4);
float4 c0 : register(c0);
float4 c1 : register(c1);
float4 c2 : register(c2);
float4 c3 : register(c3);
float4 c4 : register(c4);
float4 c5 : register(c5);
float4 c6 : register(c6);
float4 c7 : register(c7);
float4 c8 : register(c8);

void mainVS(float4 p : POSITION, out float4 o : POSITION) { o = p; }

// Ponto no espaco do olho do pixel uv com profundidade d (INTZ): +X direita, +Y cima, -Z frente.
float3 EyePos(float2 uv, float d) {
    float zl = c1.y / (d + c1.x);
    return float3((2.0 * uv.x - 1.0) * c6.z * zl, (1.0 - 2.0 * uv.y) * c6.w * zl, -zl);
}
float3 AlbPos(float2 uv) { return EyePos(uv, tex2Dlod(dalb, float4(uv, 0, 0)).r); }

float4 mainPS(float2 vpos : VPOS) : COLOR {
    float2 uv = (floor(vpos) + 0.5) * c6.xy;   // centro do pixel (vale com VPOS inteiro do D3D9 ou x,5 do D3D10); independe do quad
    float3 c = tex2Dlod(img, float4(uv, 0, 0)).rgb * (255.0 / 256.0) + 0.5 / 256.0;
    float3 o = float3(tex2Dlod(lut, float4(c.r, 0.5, 0, 0)).r, tex2Dlod(lut, float4(c.g, 0.5, 0, 0)).g, tex2Dlod(lut, float4(c.b, 0.5, 0, 0)).b);
    float l = dot(o, float3(0.299, 0.587, 0.114));
    float3 dk = o * pow(saturate(l * c0.y), c0.x);
    float d = tex2Dlod(dep, float4(uv, 0, 0)).r;
    float3 P = EyePos(uv, d);
    float zl = -P.z;
    float3 V = P - c2.xyz;
    float dist = max(length(V), 0.001);
    float k = saturate((dot(V, c3.xyz) / dist - c2.w) * c3.w);
    k = k * k * (3.0 - 2.0 * k);
    float att = saturate(1.0 - dist * c1.w);
    float f = k * att * att * c0.w * (d < 0.99999 ? 1.0 : 0.0);
    float3 outc;
    float da = tex2Dlod(dalb, float4(uv, 0, 0)).r;
    if (c8.x > 0.5 && abs(d - da) <= c7.w && d < 0.99999) {
        // normal pela profundidade do buffer (so cenario): em cada eixo, a diferenca menor (evita a quina/contorno)
        float2 sx = float2(c6.x * c8.y, 0), sy = float2(0, c6.y * c8.y);
        float3 Pc = EyePos(uv, da);
        float3 xr = AlbPos(uv + sx) - Pc, xl = Pc - AlbPos(uv - sx);
        float3 yd = AlbPos(uv + sy) - Pc, yu = Pc - AlbPos(uv - sy);
        float3 dx = abs(xr.z) < abs(xl.z) ? xr : xl;
        float3 dy = abs(yd.z) < abs(yu.z) ? yd : yu;
        float3 N = normalize(cross(dy, dx));
        N = dot(N, -Pc) < 0 ? -N : N;               // virada para o olho
        float ndl = saturate(dot(N, -V / dist));
        float3 a = tex2Dlod(alb, float4(uv, 0, 0)).rgb;
        outc = saturate(dk + a * c7.rgb * (f * ndl));
    } else {
        float lift = pow(max(l, 0.01), -c5.y);
        float3 os = saturate(l + (o - l) * c5.z);
        float3 lit = saturate(c4.rgb * (os * lift * c5.x + c4.w));
        outc = lerp(dk, max(lit, dk), f * c8.z);
    }
    float g = saturate(zl * c1.z);
    return float4(lerp(outc, float3(g, g, g), c0.z), 1);
}
