"""Gera schema.json a partir da tabela abaixo (python build_schema.py).
Cada linha: secao, chave, aba, rotulo, tipo, padrao, min, max, unidade, dica, dep
dep = None | (chave_ou_Secao.Chave, 'nz'|'eq:<v>', 'texto do motivo')"""
import json, pathlib

G, C, CF, AR, IN, LA, LZ, TK, AV = ("Geral/Display", "Controles", "Conforto", "Braços/Armas",
    "Interação", "Lanterna", "Luz/Sombras", "Teclas", "Avançado")
B, I, F, V, S = "bool", "int", "float", "vk", "str"
nz = "nz"

# (sec, key, tab, label, type, default, min, max, unit, tip, dep)
R = [
("General","Log",AV,"Gravar log",B,1,0,1,"","1 = grava o cocvr.log ao lado do ini (útil para diagnóstico).",None),
("General","FovOverride",AV,"Forçar FOV vertical",I,0,0,180,"°","Maior que 0 força o FOV vertical em toda chamada de SetProjection (prova do gancho). 0 = não mexe.",None),
("General","ExProbe",AV,"Experimento da ponte D3D9→OpenXR",I,3,0,3,"","Experimento da fase 2: 0 = desligado, 2 = textura compartilhada no device normal, 3 = D3D9On12 com QueryInterface/GetD3D12Device. Não mude sem motivo.",None),

("VR","Enable",G,"Ligar VR",B,1,0,1,"","Liga a ponte VR (tela virtual no Quest 2). Sem headset conectado o jogo segue plano.",None),
("VR","Stereo",G,"Estéreo (um desenho por olho)",B,1,0,1,"","1 = a cena é desenhada uma vez por olho; 0 = volta ao modo janela monoscópico.",("Enable",nz,"a VR precisa estar ligada")),
("VR","ScreenWidthCm",G,"Largura da tela virtual",I,320,50,2000,"cm","Largura da tela virtual (cinema) mostrada no headset.",("Enable",nz,"a VR precisa estar ligada")),
("VR","ScreenDistCm",G,"Distância da tela virtual",I,200,30,2000,"cm","Distância entre você e a tela virtual.",("Enable",nz,"a VR precisa estar ligada")),
("VR","RefreshRate",G,"Taxa de atualização",I,120,0,120,"Hz","Taxa pedida ao headset (0 = não mexe). Alvo: 120.",("Enable",nz,"a VR precisa estar ligada")),
("VR","WorldScale",G,"Escala do mundo",I,100,10,1000,"un/m","Unidades do jogo por metro, para a translação da cabeça/olhos (1 unidade ≈ 1 cm).",("Enable",nz,"a VR precisa estar ligada")),
("VR","EyeGamma",G,"Gamma do jogo em cada olho",B,1,0,1,"","1 = aplica a rampa de gamma do jogo em cada olho (como o patch HD faz no Present).",("Enable",nz,"a VR precisa estar ligada")),
("VR","PanelCutscenes",G,"Painel nas cutscenes",B,1,0,1,"","1 = mostra uma tela de cinema nas cutscenes que tomam a câmera.",("Enable",nz,"a VR precisa estar ligada")),
("VR","PanelMenus",G,"Painel nos menus",B,1,0,1,"","1 = mostra uma tela de cinema nos menus com cursor (pausa, inventário, diário).",("Enable",nz,"a VR precisa estar ligada")),
("VR","PanelCurved",G,"Painel curvo",B,1,0,1,"","1 = painel curvo (cilindro OpenXR, mesma largura/distância da tela virtual); 0 = plano.",("PanelMenus",nz,"o painel de menus (ou de cutscenes) precisa estar ligado")),
("Subtitles","Enable",G,"Legendas 3D",B,1,0,1,"","Legendas de fala soltas no mundo, sobre o gameplay; a original some (menus e cutscenes não mudam). 0 = legenda original. Legendas desligadas no jogo: nada aparece.",None),
("Subtitles","DistanceCm",G,"Distância das legendas",I,120,50,400,"cm","Distância entre você e o painel da legenda.",("Enable",nz,"as legendas 3D precisam estar ligadas")),
("Subtitles","PitchDeg",G,"Altura das legendas",I,20,0,70,"°","Quanto abaixo do horizonte o painel fica; ~45 = altura do peito.",("Enable",nz,"as legendas 3D precisam estar ligadas")),
("Subtitles","WidthCm",G,"Tamanho das legendas",I,90,30,300,"cm","Largura do painel; o texto cresce junto.",("Enable",nz,"as legendas 3D precisam estar ligadas")),
("Subtitles","FollowDeg",G,"Folga no giro das legendas",I,30,0,180,"°","Girando a cabeça, o painel só começa a acompanhar depois deste ângulo. 0 = sempre acompanha.",("Enable",nz,"as legendas 3D precisam estar ligadas")),
("Subtitles","Probe",AV,"Sonda das legendas (só log)",B,0,0,1,"","1 = registra no cocvr.log o que o jogo envia para a legenda.",None),
("VR","StageState",AV,"Estado D3D12 do recurso",I,0,0,3,"","Estado D3D12 em que o recurso desembrulhado chega: 0 COMMON, 1 RENDER_TARGET, 2 PIXEL_SHADER_RESOURCE, 3 COPY_SOURCE.",None),

("VR","ShotKey",TK,"Tecla de print",V,120,0,255,"","Grava o olho esquerdo em prints\\print_DATA.png ao lado do ini (só em gameplay estéreo). Nenhuma = desliga.",None),
("VR","ShotButton",C,"Botão de print",("choice",[["","Nenhum"],["RStick","Clique do analógico direito"],["LStick","Clique do analógico esquerdo"],["X","X"],["A","A"],["B","B"],["Y","Y"],["LGrip","Grip esquerdo"],["RGrip","Grip direito"]]),"RStick",None,None,"","Botão do controle que também grava o print (o olho esquerdo, em prints\\print_DATA.png). A tecla de print continua valendo.",None),
("VR","EyeCacheReset",AV,"Zerar cache de estados entre os olhos",B,1,0,1,"","1 = entre os dois olhos, zera o cache de estados do jogo como o Present faz (tentativa para o céu só no olho direito). 0 desliga.",None),
("VR","AutoHeightReset",CF,"Recentrar altura ao voltar de menu",B,1,0,1,"","1 = ao voltar de menu/pausa/cutscene, a altura atual da cabeça vira a referência (F8 ou Menu segurado recentram tudo).",None),
("VR","BobFilterMs",CF,"Suavizar balanço ao andar",I,0,0,1000,"ms","Balanço vertical da câmera ao andar. Maior que 0 desenha os olhos na altura suavizada (constante de tempo, ex. 150). 0 = sem filtro.",None),
("VR","EyeOffsetCm",CF,"Altura dos olhos",I,0,-60,60,"cm","PgUp/PgDn ajustam ao vivo no jogo e gravam aqui ao soltar. Jogando de pé, ajuste até a altura ficar certa.",None),
("VR","RoomScale",CF,"Andar físico (room-scale)",B,1,0,1,"","1 = o corpo do jogo (colisão, alcance de usar, gatilhos) segue a cabeça quando você anda pela sala; 0 = só a câmera se move.",None),
("VR","RoomScaleMs",CF,"Tempo do corpo alcançar a cabeça",I,80,10,1000,"ms","Menor = mais rápido, mas pode tremer.",("RoomScale",nz,"o andar físico precisa estar ligado")),
("VR","RoomScaleMaxCm",CF,"Afastamento máximo da câmera",I,15,0,100,"cm","Quanto a câmera pode se afastar do corpo antes de parar: contra parede/móvel a imagem para aqui.",("RoomScale",nz,"o andar físico precisa estar ligado")),
("VR","LadderPitchDeg",CF,"Inclinação para escadas",I,25,0,89,"°","Olhar para baixo/cima além destes graus e empurrar o analógico para a frente desce/sobe a escada de mão. 0 = desliga.",None),
("VR","ScriptedTurn",CF,"Zerar giro da cabeça em cenas",B,1,0,1,"","Se o jogo gira o corpo sozinho (cena, close) com o analógico direito parado, o yaw da cabeça é zerado (como recentrar).",None),
("VR","ScriptedTurnDeg",CF,"Giro mínimo da cena",I,6,1,180,"°","Graus que o corpo precisa girar sozinho para valer como giro scriptado.",("ScriptedTurn",nz,"o giro scriptado precisa estar ligado")),

("Controls","Enable",C,"Controles Touch",B,1,0,1,"","Liga a injeção dos controles Touch no DirectInput (só com VR ligada). 0 = desliga.",("VR.Enable",nz,"a VR precisa estar ligada")),
("Controls","A",C,"Botão A",S,"b4",None,None,"","Destino do botão. bN = ação N da tabela de teclas do jogo, kXX = tecla DirectInput em hex, mN = botão do mouse (0 esq., 1 dir.), vazio = nada. Ex.: b4 = usar.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","B",C,"Botão B",S,"b17",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Padrão b17 = I.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","X",C,"Botão X",S,"b16",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Padrão b16 = recarregar.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","Y",C,"Botão Y",S,"b19",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Padrão b19 = pular cena (Backspace). Em gameplay, o botão da roda de armas (WeaponWheel, padrão Y) abre a roda no lugar.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","WeaponWheel",C,"Botão da roda de armas",("choice",[["","Desligado"],["Y","Y"],["X","X"],["A","A"],["B","B"],["LStick","Clique do analógico esquerdo"],["RStick","Clique do analógico direito"],["LGrip","Grip esquerdo"],["RGrip","Grip direito"]]),"Y",None,None,"","Em gameplay, segurar este botão abre a roda de armas no lugar da mão: mova até o item e solte (no centro cancela). Toque rápido pula a cena e volta à última arma. Em cenas e menus vale o destino normal do botão.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","LTrig",C,"Gatilho esquerdo",S,"b18",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Com Hand=L os destinos de LTrig e RTrig trocam de lado.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","RTrig",C,"Gatilho direito",S,"b14",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Padrão b14 = atirar.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","LGrip",C,"Grip esquerdo",S,"",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Vazio = nada.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","RGrip",C,"Grip direito",S,"b12",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Padrão b12 = mirar.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","RStickUp",C,"Analógico direito para cima",S,"b10",None,None,"","Dispara uma vez; volte ao centro para repetir. Na vertical o analógico não gira. Padrão b10 = pular.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","RStickDown",C,"Analógico direito para baixo",S,"b9",None,None,"","Dispara uma vez; volte ao centro para repetir. Padrão b9 = agachar.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","LStick",C,"Clique do analógico esquerdo",S,"b24",None,None,"","Destino do botão (bN ação do jogo, kXX tecla hex, mN mouse, vazio nada). Padrão b24 = Shift (correr).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","RStick",C,"Clique do analógico direito",S,"",None,None,"","Destino do botão. Sobrando.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","A_Hold",C,"A: ao segurar",S,"",None,None,"","Ação ao segurar o botão (vazio = nada).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","B_Hold",C,"B: ao segurar",S,"",None,None,"","Ação ao segurar o botão (vazio = nada).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","X_Hold",C,"X: ao segurar",S,"",None,None,"","Ação ao segurar o botão (vazio = nada).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","Y_Hold",C,"Y: ao segurar",S,"",None,None,"","Ação ao segurar o botão (vazio = nada).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","LStick_Hold",C,"LStick: ao segurar",S,"",None,None,"","Ação ao segurar o botão (vazio = nada).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","RStick_Hold",C,"RStick: ao segurar",S,"",None,None,"","Ação ao segurar o botão (vazio = nada).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","HoldMs",C,"Tempo para valer o segurar",I,1500,300,5000,"ms","Quanto tempo o botão precisa ficar apertado para disparar a ação de segurar (um valor para todos).",("Enable",nz,"os controles precisam estar ligados")),
("Controls","Deadzone",C,"Zona morta dos analógicos",I,30,0,90,"%","Abaixo disso o analógico é ignorado.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","TurnMode",C,"Modo de giro",("choice",[["0","Suave"],["1","Em degraus"]]),0,0,1,"","Giro no analógico direito: suave ou em degraus.",("Enable",nz,"os controles precisam estar ligados")),
("Controls","TurnSpeed",C,"Velocidade do giro suave",I,120,10,720,"°/s","Graus por segundo do giro suave.",("TurnMode","eq:0","o modo de giro precisa ser Suave")),
("Controls","SnapDeg",C,"Tamanho do degrau",I,30,5,180,"°","Graus de cada degrau no giro em degraus.",("TurnMode","eq:1","o modo de giro precisa ser Em degraus")),
("Controls","TurnCountsPerDeg",AV,"Contagens do mouse por grau",F,22.7,1,200,"","Contagens do mouse por grau de giro (medido: ~22,7 no 1º teste).",None),
("Controls","TurnAutoCalib",AV,"Autocalibrar o giro",B,1,0,1,"","1 = corrige TurnCountsPerDeg pelo giro medido do corpo.",None),
("Controls","CursorSpeed",C,"Velocidade do cursor nos menus",I,900,100,5000,"px/s","Velocidade do cursor movido pelo analógico direito nos menus.",("PointCursor",nz,"só vale quando o cursor não está apontado pelo controle")),
("Controls","PointCursor",C,"Cursor apontado pelo controle",B,1,0,1,"","Cursor dos menus apontado pelo controle (raio contra o painel). Com raio válido o analógico direito não move o cursor. Gatilho = clique.",None),
("Controls","PointSmooth",C,"Suavização do ponto",I,60,5,100,"%","100 = sem suavizar; menor = mais macio e mais atrasado.",("PointCursor",nz,"o cursor apontado precisa estar ligado")),
("Controls","Vignette",CF,"Vinheta ao girar",I,0,0,100,"%","Vinheta de conforto ao girar. 0 = desligada.",None),
("Controls","VignetteOnMove",CF,"Vinheta também ao andar",B,0,0,1,"","1 = a vinheta também aparece ao andar.",("Vignette",nz,"a vinheta ao girar precisa ser maior que 0")),

("Arms","Enable",AR,"Braços presos aos controles",B,1,0,1,"","Braços do jogo presos aos controles Touch (IK). A arma aponta para onde o controle direito aponta. 0 = braços/mira como antes (cabeça).",None),
("Arms","Hand",AR,"Mão da arma",("choice",[["R","Direita"],["L","Esquerda (canhoto)"]]),"R",None,None,"","R ou L = canhoto (modelo refletido; os destinos de LTrig e RTrig trocam de lado). Com L, F6 alterna refletido/normal.",("Enable",nz,"os braços precisam estar ligados")),
("Arms","ScalePct",AR,"Tamanho dos braços e da arma",I,75,30,150,"%","Em 100 o modelo do jogo tem ~1,6× o tamanho de um braço real.",("Enable",nz,"os braços precisam estar ligados")),
("Arms","ArmLengthPct",AR,"Comprimento do braço",I,88,50,150,"%","Comprimento do braço e do antebraço, sem mudar grossura nem mão. Menor = cotovelo dobra menos.",("Enable",nz,"os braços precisam estar ligados")),
("Arms","HandPitch",AR,"Inclinação extra da mão",I,0,-90,90,"°","Inclinação extra da mão/arma em relação ao controle (+ = cano para cima).",("Enable",nz,"os braços precisam estar ligados")),
("Arms","PalmOffset",AR,"Punho → palma",I,8,-30,60,"cm","Distância punho→palma no modelo (u ≈ cm): desliza a mão ao longo do controle.",("Enable",nz,"os braços precisam estar ligados")),
("Arms","ShoulderDown",AR,"Ombro: para baixo",I,22,0,60,"cm","Posição da base do pescoço em relação aos olhos, para baixo (u ≈ cm).",("Enable",nz,"os braços precisam estar ligados")),
("Arms","ShoulderBack",AR,"Ombro: para trás",I,14,0,60,"cm","Posição da base do pescoço em relação aos olhos, para trás (u ≈ cm). A largura dos ombros vem do modelo.",("Enable",nz,"os braços precisam estar ligados")),
("Arms","RealMuzzle",AR,"Tiro sai do cano",B,1,0,1,"","1 = o tiro sai do cano; 0 = origem calculada pelo jogo (plano do jogador).",("Enable",nz,"os braços precisam estar ligados")),
("Arms","Fingers",AR,"Dedos animados",B,1,0,1,"","1 = o grip fecha a mão e o gatilho dobra o indicador (na mão com arma vale a pose da animação).",("Enable",nz,"os braços precisam estar ligados")),
("Arms","AdjustKey",TK,"Tecla de ajuste da arma na mão",V,118,0,255,"","Liga o ajuste: segure o grip esquerdo e mova a arma; solte para gravar em [ArmsGrip]. Nenhuma = sem tecla.",None),
("Arms","TwoHandGrip",AR,"Mão de apoio na arma de duas mãos",B,1,0,1,"","Aproximar a mão livre do ponto de encaixe da arma (prende a 12 cm, solta a 20 cm) fecha o punho e leva a mão para a arma. Presa, o grip dessa mão não interage com o mundo.",("Enable",nz,"os braços precisam estar ligados")),
("Arms","TwoHandAim",AR,"Mira de duas mãos",B,1,0,1,"","Com a mão de apoio presa, o cano aponta da mão da arma para o controle de apoio. 0 = só a mão da arma mira.",("TwoHandGrip",nz,"a mão de apoio precisa estar ligada")),
("Arms","TwoHandPoseWeapons",AR,"Armas com punho da animação (IDs)",S,"49",None,None,"","IDs de nó em que a mão de apoio usa a rotação da animação do jogo (punho natural, sem torcer) em vez da rotação do controle. Padrão: 49 (tommygun).",("TwoHandGrip",nz,"a mão de apoio precisa estar ligada")),
("Arms","TwoHandKey",TK,"Tecla da mira de duas mãos",V,112,0,255,"","Alterna a mira de duas mãos em tempo real (padrão F1). Nenhuma = sem tecla.",None),
("Arms","TwoHandWeapons",AR,"Armas com mão de apoio (IDs)",S,"48,49,53",None,None,"","IDs de nó separados por vírgula: 48 espingarda, 49 tommygun, 53 rifle. A lightninggun (252) ficou de fora de propósito.",("TwoHandGrip",nz,"a mão de apoio precisa estar ligada")),
("ArmsGrip","S<ID>",AR,"Ponto de encaixe da mão de apoio (por arma)",S,"",None,None,"","S<ID do nó> = frente,direita,cima (u do modelo), somado ao ponto da animação do jogo. Padrões: S48=12,0,0 e S49=8,0,3.",None),
("ArmsGrip","W<ID>",AR,"Posição da arma na mão (por arma)",S,"",None,None,"","W<ID do nó> = frente,direita,cima (u do modelo), gravado pelo modo de ajuste. IDs: 48 espingarda, 49 tommygun, 50 revólver, 51 coltsemi, 53 rifle, 56 pé de cabra, 69 faca, 252 lightninggun.",None),

("Melee","Enable",AR,"Corpo a corpo pelo movimento",B,1,0,1,"","Liga o módulo: faca e pé de cabra atacam pelo movimento do controle; pistola e revólver dão coronhada pelo movimento (o gatilho continua atirando).",None),
("Melee","Gesture",AR,"Golpe pelo gesto",B,1,0,1,"","1 = faca e pé de cabra atacam pelo movimento e o gatilho deixa de atacar com elas. 0 = reserva: o gatilho volta a atacar (animação do jogo).",("Enable",nz,"o corpo a corpo precisa estar ligado")),
("Melee","KnifeMinSpeed",AR,"Faca: velocidade para golpear",F,4.0,0.5,20,"m/s","Velocidade da ponta da faca, em 2 leituras seguidas, para começar um golpe. Maior = mais difícil disparar sem querer.",("Gesture",nz,"o golpe pelo gesto precisa estar ligado")),
("Melee","KnifeCooldown",AR,"Faca: recarga",F,0.67,0.1,5,"s","Tempo entre golpes, contado do início do golpe (padrão = duração da estocada do jogo). Um acerto com dano por golpe.",("Gesture",nz,"o golpe pelo gesto precisa estar ligado")),
("Melee","CrowbarMinSpeed",AR,"Pé de cabra: velocidade para golpear",F,4.0,0.5,20,"m/s","Velocidade da ponta do pé de cabra, em 2 leituras seguidas, para começar um golpe. Maior = mais difícil disparar sem querer.",("Gesture",nz,"o golpe pelo gesto precisa estar ligado")),
("Melee","CrowbarCooldown",AR,"Pé de cabra: recarga",F,1.17,0.1,5,"s","Tempo entre golpes, contado do início do golpe (padrão = duração do golpe do jogo). Um acerto com dano por golpe.",("Gesture",nz,"o golpe pelo gesto precisa estar ligado")),
("Melee","GunMinSpeed",AR,"Coronhada: velocidade",F,5.0,0.5,20,"m/s","Pistola e revólver: velocidade da arma, em 2 leituras seguidas, para a coronhada. Maior = mirar rápido não dispara (nem faz ruído).",("Enable",nz,"o corpo a corpo precisa estar ligado")),
("Melee","GunCooldown",AR,"Coronhada: recarga",F,1.0,0.1,5,"s","Tempo entre coronhadas, contado do início do golpe.",("Enable",nz,"o corpo a corpo precisa estar ligado")),
("Melee","HitHaptic",AR,"Vibração no acerto",F,0.8,0,1,"","Intensidade da vibração quando o golpe acerta (0 = sem vibração).",("Enable",nz,"o corpo a corpo precisa estar ligado")),
("Melee","HitHapticMs",AR,"Duração da vibração no acerto",I,80,0,500,"ms","Duração da vibração quando o golpe acerta.",("Enable",nz,"o corpo a corpo precisa estar ligado")),
("Melee","CalibKey",TK,"Tecla de calibração do golpe",V,45,0,255,"","Liga/desliga a calibração (padrão Insert): encoste o controle livre na ponta da arma e aperte o grip dele; no cabo, o gatilho dele. Grava <Arma>Tip/<Arma>Base.",("Enable",nz,"o corpo a corpo precisa estar ligado")),

("HandUse","Enable",IN,"Interação pela mão",B,1,0,1,"","Mão perto do alvo + grip = \"usar\" do jogo (portas, itens, botões). Com arma, só a mão livre; sem arma, as duas. O botão A continua pelo olhar.",None),
("HandUse","ReachCm",IN,"Alcance da mão",I,20,5,100,"cm","Porta de girar: até a linha da maçaneta; o resto: até o ponto de ação.",("Enable",nz,"a interação pela mão precisa estar ligada")),
("HandUse","HapticPct",IN,"Vibração",I,60,0,100,"%","Intensidade da vibração ao entrar no alcance e em porta trancada. 0 = sem vibração.",("Enable",nz,"a interação pela mão precisa estar ligada")),
("HandUse","ExamineNodes",IN,"Grip examina objetos",B,1,0,1,"","1 = o grip também aciona os pontos de \"examinar\" (notas, quadros, objetos); 0 = só o botão A.",("Enable",nz,"a interação pela mão precisa estar ligada")),
("HandUse","ExamineCm",IN,"Alcance de examinar",I,30,5,150,"cm","Distância máxima para examinar com o grip.",("ExamineNodes",nz,"o grip em objetos precisa estar ligado")),
("HandUse","WalkDoors",IN,"Abrir porta andando",B,1,0,1,"","Andar contra uma porta de girar fechada e destrancada a abre (analógico bem empurrado; devagar não abre).",("Enable",nz,"a interação pela mão precisa estar ligada")),
("HandUse","WalkCm",IN,"Distância para abrir andando",I,60,10,200,"cm","Distância até a porta.",("WalkDoors",nz,"abrir porta andando precisa estar ligado")),
("HandUse","HoldDoors",IN,"Porta segue a mão",B,0,0,1,"","Fase 7e (testada, preterida): a porta de girar segue a mão enquanto o grip estiver apertado; ao soltar, termina para o lado mais próximo. Toque rápido abre/fecha inteira.",("Enable",nz,"a interação pela mão precisa estar ligada")),

("DoorProbe","Enable",AV,"Sonda de portas (só log)",B,0,0,1,"","Sonda de interação (antes da fase 7d), SÓ LOG: pontos de ação e portas. Encoste o controle na maçaneta e aperte o grip = linha MARCA no log.",None),
("DoorProbe","RangeCm",AV,"Alcance da sonda",I,250,10,2000,"cm","Só registra pontos a esta distância do olho.",("Enable",nz,"a sonda precisa estar ligada")),
("DoorProbe","ReachCm",AV,"Alcance previsto da mão",I,15,5,100,"cm","Alcance da mão previsto para a 7d.",("Enable",nz,"a sonda precisa estar ligada")),
("DoorProbe","MaxLines",AV,"Máximo de linhas no log",I,3000,10,100000,"","Limite de linhas gravadas pela sonda.",("Enable",nz,"a sonda precisa estar ligada")),
("ArmProbe","Enable",AV,"Sonda dos braços (só log)",B,0,0,1,"","Fase 7a: SÓ LOG, não altera o jogo. F10 = marca no log + despejo da árvore de ossos.",None),
("ArmProbe","DumpSec",AV,"Intervalo entre despejos",I,10,1,600,"s","Segundos entre despejos da árvore de ossos.",("Enable",nz,"a sonda precisa estar ligada")),
("ArmProbe","MaxDumps",AV,"Máximo de despejos",I,12,1,1000,"","Limite de despejos da sonda.",("Enable",nz,"a sonda precisa estar ligada")),
("ArmProbe","MaxShots",AV,"Máximo de fotos",I,60,1,1000,"","Limite de capturas da sonda.",("Enable",nz,"a sonda precisa estar ligada")),
("ArmProbe","MaxDiffLines",AV,"Máximo de linhas de diferença",I,3000,10,100000,"","Limite de linhas de diferença no log.",("Enable",nz,"a sonda precisa estar ligada")),
("ArmProbe","GiveWeaponsKey",TK,"Tecla: dar armas (teste)",V,122,0,255,"","Teste: dá as armas do jogador e a munição de cada. Nenhuma = desliga.",("Enable",nz,"a sonda dos braços precisa estar ligada")),
("ArmProbe","GiveAmmo",AV,"Munição do teste",I,60,0,999,"","Munição dada por arma pela tecla de teste.",("Enable",nz,"a sonda dos braços precisa estar ligada")),

("Light","Darken",LZ,"Escurecimento",B,1,0,1,"","Curva que esmaga sombras e meios-tons e preserva os claros, aplicada no passe de gamma dos olhos.",None),
("Light","DarkStrength",LZ,"Força do escurecimento",I,150,0,300,"%","Expoente da curva = 1 + força/100 (0 = nada, 100 = quadrática, 200 = cúbica).",("Darken",nz,"o escurecimento precisa estar ligado")),
("Light","DarkKnee",LZ,"Ponto de corte",I,40,0,100,"%","Em % da luminância: acima dele a imagem fica intacta.",("Darken",nz,"o escurecimento precisa estar ligado")),
("Light","DarkKey",TK,"Tecla do escurecimento",V,123,0,255,"","Liga/desliga o escurecimento para comparar. Nenhuma = sem tecla.",("Darken",nz,"o escurecimento precisa estar ligado")),
("Light","DepthProbe",AV,"Sonda de profundidade (log)",B,1,0,1,"","Só log, uma vez no primeiro frame: a profundidade é legível no D3D9 sobre 9On12?",None),
("Light","ForceNoMSAA",LZ,"Sem MSAA",B,1,0,1,"","Cria o device sem MSAA (o depth multisample não é legível em shader; sem MSAA ele pode virar INTZ). Necessário para a profundidade INTZ.",None),
("Light","DepthINTZ",LZ,"Profundidade INTZ",B,1,0,1,"","O jogo desenha a profundidade numa textura INTZ. Precisa de \"Sem MSAA\". Base da luz nova e das sombras.",("ForceNoMSAA",nz,"precisa de \"Sem MSAA\" ligado")),
("Light","DepthViewKey",TK,"Tecla da vista de profundidade",V,0,0,255,"","Diagnóstico: cinza = distância; preto = perto, branco = 20 m ou mais. Nenhuma = sem tecla.",None),
("Light","Lantern",LA,"Lanterna",B,1,0,1,"","Lanterna disponível. Com arma de duas mãos o feixe sai do ponto de apoio, na direção do cano.",None),
("Light","LanternButton",C,"Botão extra da lanterna",("choice",[["","Nenhum (só pela roda)"],["RStick","Clique do analógico direito"],["LStick","Clique do analógico esquerdo"],["A","A"],["B","B"],["X","X"],["Y","Y"],["LGrip","Grip esquerdo"],["RGrip","Grip direito"]]),"",None,None,"","A lanterna é ligada pela roda de armas; aqui dá para dar a ela também um botão Touch.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","ConeInDeg",LA,"Cone: miolo pleno",I,13,1,90,"°","Meio-ângulo do miolo pleno do feixe.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","ConeOutDeg",LA,"Cone: borda",I,25,1,90,"°","Meio-ângulo da borda do feixe.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","RangeM",LA,"Alcance",I,14,1,60,"m","Alcance do feixe.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","OffsetCm",LA,"Feixe à frente da palma",I,9,0,50,"cm","Quanto o feixe nasce à frente da palma.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","LampModel",LA,"Modelo da lanterna na mão",B,1,0,1,"","Modelo da lanterna na mão (desenhado pelo mod; a lente fica na origem do feixe).",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","LampLenCm",LA,"Comprimento da lanterna",I,16,3,60,"cm","Modelo torch.obj ao lado do ini; sem o arquivo usa um cilindro.",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampUpMm",LA,"Deslocar para cima",I,0,-200,200,"mm","Desloca o modelo no eixo \"cima\" da mão (negativo = para baixo, para dentro do punho).",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampFwdMm",LA,"Deslocar para a frente",I,0,-200,200,"mm","Desloca o modelo para a frente, para a cabeça sair do punho.",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampPalmMm",LA,"Afastar da palma",I,25,-100,100,"mm","Afasta a lanterna da palma, em direção ao centro do grip (negativo = para dentro da palma).",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampHandTilt",LA,"Inclinação do punho",I,50,0,90,"°","0 = mão como o controle (polegar para cima); 90 = furo do punho na direção do feixe, dedos para baixo.",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampBiasCm",LA,"Viés de profundidade",I,1,0,20,"cm","Aproxima a lanterna do olho no teste de profundidade (só o z): maior = aparece mais por cima da mão.",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampInPass",LA,"Desenhar dentro da cena",B,1,0,1,"","1 = desenhada dentro da passada da cena, logo depois dos braços; 0 = depois da cena (fallback).",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","LampDepth",LA,"Braço cobre a lanterna",B,1,0,1,"","1 = o braço do jogo cobre a lanterna; 0 = sempre por cima.",("LampModel",nz,"o modelo da lanterna precisa estar ligado")),
("Light","BeamR",LA,"Cor do feixe: R",I,100,0,200,"%","Vermelho do feixe, em % do canal.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","BeamG",LA,"Cor do feixe: G",I,93,0,200,"%","Verde do feixe, em % do canal.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","BeamB",LA,"Cor do feixe: B",I,52,0,200,"%","Azul do feixe, em % do canal.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","BeamGain",LA,"Ganho do feixe antigo",I,75,0,300,"%","Ganho sobre a cor da cena.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","BeamFloor",LA,"Piso de luz",I,1,0,100,"%","O mínimo que o feixe acende, para cantos que o jogo desenha quase pretos.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","BeamLift",LA,"Realce das sombras",I,25,0,100,"%","0 = só ganho (cinza chapado em cantos escuros); 50 = a luz sobe as sombras preservando matiz e textura.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","BeamSat",LA,"Saturação no feixe",I,140,0,300,"%","100 = igual; mais = mais colorido.",("Lantern",nz,"a lanterna precisa estar ligada")),
("Light","Albedo",LZ,"Buffer de cor da textura (albedo)",B,1,0,1,"","Repete os desenhos do cenário estático num buffer próprio. Precisa de Profundidade INTZ. 0 = desliga (custo zero).",("DepthINTZ",nz,"precisa de \"Profundidade INTZ\" ligada")),
("Light","AlbedoShaders",AV,"Shaders do cenário (soma)",I,15,0,15,"","1 BackgroundDiffuseLmap, 2 …LmapDetail, 4 BackgroundDiffuse, 8 …Detail.",("Albedo",nz,"o buffer de albedo precisa estar ligado")),
("Light","AlbedoObjects",LZ,"Objetos no buffer (soma)",I,3,0,3,"","1 = NPCs, 2 = móveis; braços e arma nunca. 0 = só o cenário.",("Albedo",nz,"o buffer de albedo precisa estar ligado")),
("Light","NpcNormal",LZ,"Normal de vértice nos NPCs",B,1,0,1,"","NPCs usam a normal suavizada do vértice + o relevo do próprio modelo na luz da lanterna (sem facetas); 0 = normal pela profundidade.",("Albedo",nz,"o buffer de albedo precisa estar ligado")),
("Light","NpcNormalKey",TK,"Tecla da normal de vértice",V,113,0,255,"","Liga/desliga a normal de vértice dos NPCs para comparar. Nenhuma = sem tecla.",("NpcNormal",nz,"a normal de vértice precisa estar ligada")),
("Light","AlbedoViewKey",TK,"Tecla da vista do albedo",V,116,0,255,"","Vista do buffer nos olhos. Cor = textura gravada; azul escuro = caminho antigo. Nenhuma = sem tecla.",("Albedo",nz,"o buffer de albedo precisa estar ligado")),
("Light","AlbedoProbe",AV,"Sonda do albedo (log)",B,1,0,1,"","Só log: as duas passadas de um quadro agrupadas por shader/estado, e os formatos do mapa de sombras na criação do device.",None),
("Light","AlbedoEpsPpm",AV,"Tolerância de profundidade",I,1,0,1000,"ppm","Tolerância (milionésimos) da comparação entre a profundidade do buffer e a final do jogo.",("Albedo",nz,"o buffer de albedo precisa estar ligado")),
("Light","BeamModel",LZ,"Luz nova da lanterna",B,1,0,1,"","Luz nova sobre a cor da textura (precisa do buffer de albedo); 0 = só o feixe antigo (Cor/Ganho do feixe).",("Albedo",nz,"o buffer de albedo precisa estar ligado")),
("Light","BeamModelKey",TK,"Tecla da luz nova",V,115,0,255,"","Alterna a luz nova 0/1. Nenhuma = sem tecla.",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","BeamLight",LZ,"Brilho da luz nova",I,38,0,300,"%","Cor da textura × cone × queda × ângulo × cor do feixe × este valor, somado à imagem escurecida.",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","BeamObj",LZ,"Feixe antigo fora do buffer",I,50,0,300,"%","Força do feixe antigo nos pixels fora do buffer (braços, arma, água, partículas…).",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","BeamFalloff",LZ,"Queda do feixe",I,120,50,400,"","Expoente da queda por distância, em centésimos (200 = quadrática; 100 = linear; menor = segura o brilho até mais longe).",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","BeamVolOn",LZ,"Facho visível no ar",B,1,0,1,"","Só com a luz nova.",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","BeamVol",LZ,"Intensidade do facho no ar",I,9,0,100,"%","Intensidade do facho visível no ar.",("BeamVolOn",nz,"o facho no ar precisa estar ligado")),
("Light","BeamVolSteps",LZ,"Amostras do facho",I,8,1,16,"","Amostras por pixel (1..16): mais = mais liso e mais pesado.",("BeamVolOn",nz,"o facho no ar precisa estar ligado")),
("Light","BeamVolRangeM",LZ,"Alcance do facho no ar",I,6,1,60,"m","Distância máxima do facho no ar (fade na metade final). Não passa do alcance da lanterna.",("BeamVolOn",nz,"o facho no ar precisa estar ligado")),
("Light","BeamVolKey",TK,"Tecla do facho no ar",V,121,0,255,"","Alterna o facho no ar e relê estes valores do ini. Nenhuma = sem tecla.",("BeamVolOn",nz,"o facho no ar precisa estar ligado")),
("Light","NormalPx",LZ,"Distância dos vizinhos (normal)",I,1,1,8,"px","Vizinhos usados para achar o ângulo da superfície; mais = normal mais lisa, contornos piores.",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","Shadows",LZ,"Sombras da lanterna",B,1,0,1,"","Mapa de sombras gravado na 1ª passada; projetam cenário, NPCs e móveis, nunca braços/arma. Só com a luz nova e o albedo.",("BeamModel",nz,"a luz nova precisa estar ligada")),
("Light","ShadowKey",TK,"Tecla das sombras",V,114,0,255,"","Liga/desliga as sombras para comparar; ao ligar, relê os valores do ini. Nenhuma = sem tecla.",("Shadows",nz,"as sombras precisam estar ligadas")),
("Light","ShadowSize",LZ,"Resolução do mapa de sombras",("choice",[["512","512"],["1024","1024"],["2048","2048"]]),1024,512,2048,"texels","Lado do mapa; menor = mais rápido e borda mais borrada.",("Shadows",nz,"as sombras precisam estar ligadas")),
("Light","ShadowSoftPx",LZ,"Suavidade da borda",I,100,0,500,"1/100 texel","100 = 1 texel entre amostras do PCF 4×4; mais = borda mais larga.",("Shadows",nz,"as sombras precisam estar ligadas")),
("Light","ShadowBiasMm",LZ,"Viés fixo",I,30,0,500,"mm","Sobe se aparecer \"acne\" (listras/pontilhado na própria superfície); desce se a sombra se soltar do pé do objeto.",("Shadows",nz,"as sombras precisam estar ligadas")),
("Light","ShadowSlope",LZ,"Viés por distância",I,150,0,1000,"1/100","Viés proporcional ao tamanho do texel na distância: mesmo efeito do anterior, mais forte longe.",("Shadows",nz,"as sombras precisam estar ligadas")),
("Light","ShadowRasterSlope",LZ,"Viés inclinado na gravação",I,100,0,1000,"1/100","D3DRS_SLOPESCALEDEPTHBIAS: ajuda em superfícies rasantes.",("Shadows",nz,"as sombras precisam estar ligadas")),
]

def main():
    out = []
    for sec, key, tab, label, typ, d, lo, hi, unit, tip, dep in R:
        e = {"section": sec, "key": key, "tab": tab, "label": label, "tip": tip, "default": d}
        if isinstance(typ, tuple):
            e["type"], e["options"] = "choice", typ[1]
        else:
            e["type"] = typ
        if lo is not None: e["min"] = lo
        if hi is not None: e["max"] = hi
        if unit: e["unit"] = unit
        if key == "W<ID>": e["pattern"] = r"^W\d+$"
        if key == "S<ID>": e["pattern"] = r"^S\d+$"
        if dep:
            k, cond, why = dep
            dd = {"key": k if "." in k else f"{sec}.{k}", "why": "Desabilitado: " + why + "."}
            if cond == "nz": dd["nonzero"] = True
            else: dd["equals"] = cond.split(":")[1]
            e["depends"] = dd
        out.append(e)
    tabs = [G, C, CF, AR, IN, LA, LZ, TK, AV]
    p = pathlib.Path(__file__).with_name("schema.json")
    p.write_text(json.dumps({"tabs": tabs, "entries": out}, ensure_ascii=False, indent=1), encoding="utf-8")
    print(len(out), "entradas")

if __name__ == "__main__":
    main()
