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
// Fase 8e-3 (mapa de sombras da lanterna, s5 = INTZ gravado na 1a passada): c9-c12 = linhas da matriz espaco do olho -> recorte da lanterna;
// c13: x = 1/tamanho do mapa, y = 1 com sombra, z = raio do PCF (texels), w = vies fixo (unidades); c14: x = _33, y = _43 da projecao da lanterna,
// z = vies por distancia (unidades por unidade). A visibilidade multiplica a luz nos dois caminhos (buffer e feixe antigo).
// Fase 8f: c15: x = expoente da queda (1 = linear), y = intensidade do facho no ar (0 = sem), z = amostras do facho (1..16), w = distancia maxima do facho / alcance (fade na metade final).
// Fase 8e-4: s6 = 2o alvo do buffer (r = N.L da lanterna com a normal do vertice e o relevo, a = 1 nos NPCs); c8.w = 1 quando existe.
sampler img : register(s0);
sampler lut : register(s1);
sampler dep : register(s2);
sampler alb : register(s3);
sampler dalb : register(s4);
sampler shm : register(s5);
sampler nrm : register(s6);
float4 c0 : register(c0);
float4 c1 : register(c1);
float4 c2 : register(c2);
float4 c3 : register(c3);
float4 c4 : register(c4);
float4 c5 : register(c5);
float4 c6 : register(c6);
float4 c7 : register(c7);
float4 c8 : register(c8);
float4 c9 : register(c9);
float4 c10 : register(c10);
float4 c11 : register(c11);
float4 c12 : register(c12);
float4 c13 : register(c13);
float4 c14 : register(c14);
float4 c15 : register(c15);

void mainVS(float4 p : POSITION, out float4 o : POSITION) { o = p; }

// Ponto no espaco do olho do pixel uv com profundidade d (INTZ): +X direita, +Y cima, -Z frente.
float3 EyePos(float2 uv, float d) {
    float zl = c1.y / (d + c1.x);
    return float3((2.0 * uv.x - 1.0) * c6.z * zl, (1.0 - 2.0 * uv.y) * c6.w * zl, -zl);
}
float3 AlbPos(float2 uv) { return EyePos(uv, tex2Dlod(dalb, float4(uv, 0, 0)).r); }

// Visibilidade da lanterna no ponto P (espaco do olho): PCF 4x4, comparando distancias ao longo do eixo da lanterna (lineares).
float Shadow(float3 P) {
    float4 q = P.x * c9 + P.y * c10 + P.z * c11 + c12;
    float2 uv = float2(0.5 + 0.5 * q.x / q.w, 0.5 - 0.5 * q.y / q.w) + 0.5 * c13.x;
    if (c13.y < 0.5 || q.w <= 0.0 || any(uv < 0.0) || any(uv > 1.0)) return 1.0;
    float zl = q.w - c13.w - c14.z * q.w;
    float2 st = c13.x * c13.z;
    float s = 0.0;
    [unroll] for (int j = 0; j < 4; ++j)
        [unroll] for (int i = 0; i < 4; ++i) {
            float dm = tex2Dlod(shm, float4(uv + float2(i - 1.5, j - 1.5) * st, 0, 0)).r;
            s += c14.y / (dm + c14.x) >= zl ? 1.0 : 0.0;
        }
    return s * (1.0 / 16.0);
}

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
    float f = k * pow(att, c15.x) * c0.w * (d < 0.99999 ? 1.0 : 0.0);
    [branch] if (f > 0.0) f *= Shadow(P);
    float3 outc;
    float da = tex2Dlod(dalb, float4(uv, 0, 0)).r;
    if (c8.x > 0.5 && abs(d - da) <= c7.w && d < 0.99999) {
        float4 nl = tex2Dlod(nrm, float4(uv, 0, 0));
        float ndl;
        [branch] if (c8.w > 0.5 && nl.a > 0.5) ndl = nl.r;   // NPC: angulo calculado com a normal do vertice (sem facetas)
        else {
        // normal pela profundidade do buffer (so cenario): em cada eixo, a diferenca menor (evita a quina/contorno)
        float2 sx = float2(c6.x * c8.y, 0), sy = float2(0, c6.y * c8.y);
        float3 Pc = EyePos(uv, da);
        float3 xr = AlbPos(uv + sx) - Pc, xl = Pc - AlbPos(uv - sx);
        float3 yd = AlbPos(uv + sy) - Pc, yu = Pc - AlbPos(uv - sy);
        float3 dx = abs(xr.z) < abs(xl.z) ? xr : xl;
        float3 dy = abs(yd.z) < abs(yu.z) ? yd : yu;
        float3 N = normalize(cross(dy, dx));
        N = dot(N, -Pc) < 0 ? -N : N;               // virada para o olho
        ndl = saturate(dot(N, -V / dist));
        }
        float3 a = tex2Dlod(alb, float4(uv, 0, 0)).rgb;
        outc = saturate(dk + a * c7.rgb * (f * ndl));
    } else {
        float lift = pow(max(l, 0.01), -c5.y);
        float3 os = saturate(l + (o - l) * c5.z);
        float3 lit = saturate(c4.rgb * (os * lift * c5.x + c4.w));
        outc = lerp(dk, max(lit, dk), f * c8.z);
    }
    // Fase 8f: facho no ar. Soma o feixe (cone x queda) ao longo do raio olho -> pixel (ou ate o alcance, no ceu); sem sombra.
    [branch] if (c15.y > 0.0 && c0.w > 0.0) {
        float3 rd = normalize(float3((2.0 * uv.x - 1.0) * c6.z, (1.0 - 2.0 * uv.y) * c6.w, -1.0));
        float vmax = c15.w / c1.w;
        float tmax = min(d < 0.99999 ? length(P) : 1e9, vmax);
        float dt = tmax / c15.z;
        float jit = frac(52.9829189 * frac(dot(floor(vpos), float2(0.06711056, 0.00583715))));
        float acc = 0.0;
        [loop] for (int i = 0; i < 16; ++i) {
            if (i >= (int)c15.z) break;
            float3 Q = rd * ((i + jit) * dt);
            float3 W = Q - c2.xyz;
            float wd = max(length(W), 0.001);
            float wk = saturate((dot(W, c3.xyz) / wd - c2.w) * c3.w);
            wk = wk * wk * (3.0 - 2.0 * wk);
            float wa = saturate(1.0 - wd * c1.w);
            acc += wk * wa * wa * saturate((vmax - length(Q)) * (2.0 / vmax));
        }
        float ph = 0.4 + 0.6 * pow(saturate(dot(rd, c3.xyz)), 2.0);
        outc = saturate(outc + c4.rgb * (acc * dt * c1.w * c15.y * ph));
    }
    float g = saturate(zl * c1.z);
    return float4(lerp(outc, float3(g, g, g), c0.z), 1);
}
