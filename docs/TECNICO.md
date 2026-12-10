# SSO-25: notas técnicas

Como o plugin modela o órgão Lowrey Festival (SSO-25 / FLO / CHO), seguindo a arquitetura do manual
de serviço, e onde ele é interpretação. Para instalar e tocar, veja o [README](../README.md).

Até a versão que se chamava "Lowrey Festival" o arquivo era `Lowrey Festival.vst3`: apague o antigo
ao instalar o novo. Os códigos do plugin não mudaram, então projetos salvos com o nome antigo abrem
com o novo.

## Arquitetura (o que é fiel ao órgão)

- **Gerador de tons**: 12 osciladores mestres (V1, Hartley) e uma cadeia de divisores flip-flop
  (Eccles-Jordan). As famílias C a E têm 6 estágios e F a B têm 5, como no órgão, então o banco tem
  **65 tons brutos** (C2 65,4 Hz até E7 2637 Hz), **sempre soando**. Os V1 (F6..E7) dão um pulso
  arredondado, com mais harmônicos pares que os divisores. O 6KM8 é um tetrodo de três placas com
  diodo, ligado como oscilador acoplado por elétrons em classe C, então a corrente de placa é uma
  "tampa de cosseno" de 155° por ciclo (esquemático do gerador, Drawing 2A). O ângulo de 155° é
  estimativa: o desenho não dá o ponto de operação. O V1 tem o mesmo nível (RMS) dos divisores e só
  muda a forma de onda. Os divisores são um
  flip-flop Eccles-Jordan imperfeito: descida rápida, um trecho embaixo, depois uma subida lenta
  e arredondada (um quarto de seno) até o topo plano. Essa subida lhes dá harmônicos pares, com o
  3º harmônico sempre à frente do 2º e do 4º. A assimetria não diminui ao longo da cadeia: capturas
  de osciloscópio de um Lowrey DSO (Heritage), enviadas pelo dono em 2026-12-06 (família do Lá),
  dão no 1º divisor (880 Hz) 2º a -17 dB, 3º a -13, 4º a -20, e no 3º divisor (220 Hz, duas
  capturas) 2º a -18, 3º a -10, 4º a -19, com bordas quase retas. Forma de cada estágio ajustada a
  esses números: 1º divisor com subida lenta (começa em 38 % do ciclo, dura 22 %), do 3º para baixo
  uma subida adiantada e quase reta (45,5 %, 2 %), o 2º no meio. O 4º e o 5º não foram medidos e
  usam a forma do 3º. (Até 2026-12-06 metade da assimetria era herdada e caía pela metade a cada
  estágio, com o 2º harmônico a -30 dB em C2.)
  Anti-aliasing PolyBLEP/BLAMP.
  Cada divisor é um bit de um contador e desce junto com o estágio que o aciona, então todas as
  oitavas ficam travadas no mestre.
- **Teclas e tabs só fazem keying e filtragem**. Nada é alocado por nota nem por tab, então a
  polifonia é ilimitada: as 61 teclas dos dois manuais com todos os tabs ligados custam o mesmo.
- **Footages**: a tecla k toca o tom `k + deslocamento` do banco (16' = -12, 4' = +12, 2' = +24,
  5 1/3' = +7). O Tone Color (tab 2 2/3') tem a mesma afinação do Quint, +7; só os filtros
  mudam. **8' nunca faz foldback** (C2..C7 cabe no banco).
- **Nenhuma voz tem forma de onda própria**: todo componente leva o tom bruto (a quadrada do
  divisor ou o pulso do V1 no topo). O timbre de cada tab vem só das footages que ele pega e dos
  filtros por onde elas passam.
  - 16': a oitava mais grave (C2..B2) repete uma oitava acima.
  - 4' e 2' acima de E7: **foldback a partir de Fá com as bobinas doubler (DBLR)**. O tom vem do
    V1 da mesma nota uma oitava abaixo, e a bobina de 3400 ou 4800 Hz corta a fundamental para soar
    o 2º harmônico. 4': F6..C7 na bobina de 3400. 2': F5..A#5 na 3400, B5..E6 na 4800, e F6..C7
    repete F5..C6 (duas repetições a partir de Fá), toda na 3400. Isso segue o manual (nomes do
    Lowrey F4/F5..C6). O que sai da bobina é um tom como outro qualquer: passa pelo grupo de
    flauta e pelos filtros do tab, sem caminho separado.
  - Mutações acima de E7: repetem uma oitava abaixo.
- **Dois sistemas de keying**, como no órgão:
  - contatos diretos: Swell 16', 5 1/3', 2 2/3' e Great 8', 4';
  - "firing" com neon e capacitor: Swell 8'-4'-2'. É ele que dá o Sustain (Med./Long), o Attack
    lento, o Swell Trem e o Swell Cancel. Swell to Great, Chimes e AOC disparam esses mesmos pontos
    a partir de outras teclas, com as fontes deles (330/430 V), então o Swell Cancel e o Swell Trem
    não os afetam. O modelo (Dwg. 6, texto das págs. 311/315):
    - barramento das teclas: B+ 330 V pelo 22K com 2 MFD (placa do tubo de cancel/trem), .02 no
      buss e duas barras (C1..E2 e F2..C6), cada uma por 10K. Cada tecla tem o capacitor de sustain
      (.22 MFD) atrás do contato: ao tocar, ele divide carga com a barra e puxa um pouco de corrente,
      então as notas presas dão uma pequena baixa quando outra tecla entra;
    - Attack Slow (circuito do Heritage DSO, Dwg. 6A, a partir do serial 381200; o Festival e o
      Heritage antigo usam 330K e grade a ~-4 V): o pulso da nova tecla (pino 9 do pac) passa pelo
      diodo para a grade do V55B (.022 µF e 5.6M, 123 ms), que repousa a -7,3 V (divisor 1M/390K
      do -26 V de bias, catodo aterrado). O tubo conduz e derruba todo o barramento pelo 82K, que
      sobe de novo conforme a grade descarrega (subida de ~85 ms, como na gravação do Heritage). Isso vale para todas as teclas presas, como diz o manual;
    - cada ponto: linha da tecla, pac 270K/.01 µF (2,7 ms) e neons. O tom só passa acima da tensão
      em que o neon deixa de passar tom (7% da linha, medido em gravações de um órgão real), o que
      dá a subida macia do Attack Normal e o fim do Sustain: o tom cai junto com a tensão e só nos
      últimos dB cai rápido, quando o neon apaga;
    - nota solta: a linha descarrega sozinha no capacitor de sustain e não sofre com o barramento,
      então teclas novas não cortam o sustain de outras. O manual não dá tempos; pelas gravações do
      dono, a nota some uns 0,65 s (Med.) e 2,4 s (Long) depois de soltar a tecla.
- **Flautas por grupo de teclas** (`Source/dsp/FluteGroups.h`): cada pé tem seus grupos de coletores
  (16': 5 grupos; 8'/4'/2': 7; 5 1/3' e 2 2/3': 9, o 9º só no 2 2/3'), e cada grupo alimenta um
  passa-baixas RC fixo de 2 polos, sem ressonância. No órgão os grupos de flauta entram nos mesmos
  filtros de triodo das outras vozes (Dwg. 5), então flauta e palheta ficam em fase e somam. O
  ganho de cada grupo mantém o volume que ele tinha com os filtros de 4 polos de antes. Os cortes vêm da escada 212..4800 Hz: o 4' fica
  uma oitava da escada acima do 8', o 2' uma acima do 4' e o 2 2/3' uma acima do 5 1/3' (o grupo de
  cima do 2' e o 9º do 2 2/3' voltam para 3400 por projeto). A tabela editável "Flute Groups" gera
  esse arquivo.
- **Quality control chassis** (um por manual): os filtros de flauta acima, os 8
  filtros de triodo (212, 300, 425, 600, 850, 1200, 1700, 2400 Hz, RC sem ressonância) e o
  amplificador "string doubler". Só as bobinas DBLR são sintonizadas.
  Cada tab só define ganhos de roteamento para essa rede (`Source/dsp/Voicing.h`).
- **Tabs Solo** não têm som próprio: cada um sobe 8 dB a família de tabs do seu grupo (Swell 16',
  8', 4', 2', mutações; Great 8', 4'). **Tone Color** só soa com o Quint 5 1/3' ligado.
- **Special Effects**: cada tab de efeito liga o roteamento dele e também o circuito impresso no tab
  (Accordion: attack lento; Harpsichord: sustain médio; Vibra-Harp e Guitar: vibrato lento e forte
  com sustain longo; Music Box e Chimes: sustain longo). Accordion e Harpsichord têm o mesmo
  roteamento do String 8' (coletores de 8' e 4' no string amp); o que muda é esse keying.
- **Pedal**: 25 pedais, monofônico com prioridade para a nota mais grave, divisores próprios
  (V81..V83) a partir do gerador, filtro de 150 Hz, Bourdon 16' e String Bass 8'.
- **Vibrato e Glide** modulam só os osciladores mestres; tudo o que deriva deles segue junto.
- O Glide segue o desenho 6: a chave puxa a linha do vibrato. No modo CONT a afinação volta com
  constante de tempo de 0,25 s se o vibrato estiver ligado (o capacitor de 10 µF do vibrato fica
  na linha) e quase na hora se estiver desligado. No modo AUTO a volta começa logo, com o
  capacitor de 10 µF do glide carregando (0,35 s), mesmo com a chave presa. O glide sempre parte
  suave, sem degrau: a afinação segue a linha com mais um atraso de 12 ms (de ouvido, pedido do
  dono). Sem vibrato ele chega a 90 cents em uns 32 ms.
- Saída: tabs de volume, Brilliance, pedal de expressão com o reforço de graves, saturação suave do
  amplificador valvulado. Não existe mais CLEAN (dono, 2026-12-09): em Internal e External o
  sinal sai do Power para um alto-falante, então as válvulas estão sempre no som; o sinal limpo é
  o LINE do rocker do Leslie. O fader DRIVE começa no amplificador como ele é (0 dB). O parâmetro
  "clean" continua registrado, sem efeito, para projetos e automações antigos abrirem sem erro.
- Saídas no DAW (LINE): três saídas estéreo, como um plugin de bateria. A principal leva o Swell, a
  segunda ("Great (Line)") o Great e a terceira ("Pedal (Line)", dono, 2026-12-10) só a pedaleira,
  no mesmo nível em que ela entra no órgão inteiro, com Brilliance, expressão e master como as
  outras. Se o DAW não liga a terceira, o pedal volta para as duas primeiras a -3 dB cada; se não
  liga a segunda, o Great soma na principal. Em Internal e External só a principal toca: o pedal
  e os manuais passam juntos pelo amplificador e pelo Leslie.
- Entrada do amplificador (DSO Dwg. 7A, Festival p. 319): os manuais entram no pré-amp comutador
  por .01 µF + 470K + 22K, com 680K + .02 na realimentação dele: uma prateleira de graves (-0,8 dB
  em 65 Hz, -2,4 dB em 33 Hz; a pedaleira entra direto pelo seu 470K). Brilliance Normal é 270K em
  série com a sapata (capacitor variável) num divisor capacitivo: o corte sobe quando a sapata
  fecha (3 kHz aberta; com a sapata em 0,05 do ganho, 60 kHz): tocar baixo soa mais brilhante.
- O Power é uma malha de realimentação com resposta em frequência (2026-12-09): degrau de
  150 pF + 12K na placa do amplificador de tensão (5,1 kHz / 88 kHz), acoplamento .047 µF em 20 Hz,
  transformador de saída em 20 Hz (indutância não impressa: estimativa minha). Plano em sinal
  pequeno, mas o grave profundo e os agudos distorcem antes que os médios (a realimentação é mais
  fraca ali). Resolvida exatamente a cada amostra (Newton na tabela do par push-pull).

## Onde é interpretação minha

- Três DSPs separados (dono, 2026-12-08): o órgão (`Source/dsp/`), a distorção valvulada
  (`Source/tube/`: `TubeAmp.h` com Drive e oversampling, `TubeStages.h` com o pré-amp 12AX7
  e as 7591, `TubeFilters.h` com filtros próprios) e o Leslie (`Source/leslie/`). `tube/` e
  `leslie/` não usam nada de `dsp/` nem um do outro. O processador tem um de cada. Como no órgão o
  pré-amp fica dentro do console (antes do Brilliance e da sapata) e o amplificador no fim, o órgão
  chama o TubeAmp em três pontos por amostra: `manuals()`, `pedal()` e `power()`. A ordem e o som
  são os mesmos de antes da separação (36 renders hasheados, bit a bit iguais). O pré-amp recebe um
  `TriodeModel`.
- Escolha de válvulas (dono, 2026-12-08), no menu do botão direito do painel (Sound), salva no
  projeto por nome (preampTube, powerTube; projeto antigo abre com as do órgão), fora dos presets.
  O Drive mantém o curso; a válvula muda só o caráter (nível compensado). Troca com áudio rodando
  cruza em 10 ms. Pré-amp: 12AX7 (padrão, o modelo tanh de antes, bit a bit), 12AT7,
  6SN7 (datasheet Tung-Sol do dono) e 300B (datasheet Western Electric do dono). Só essas quatro
  (dono, 2026-12-09): 5751, 12AY7 e 12AU7 saíram por soarem parecidas demais com 300B, 6SN7 e
  12AT7; preset ou projeto que tenha salvo uma delas abre com essa vizinha mais próxima
  (5751→300B, 12AY7→6SN7, 12AU7→12AT7). Modelo:
  estágio de catodo comum resolvido pela lei 3/2 com µ e ponto de operação do datasheet, carga de
  100K (300B: 5K, 400 V). Mesmo headroom da 12AX7 (pedido do dono, 2026-12-08): a grade de cada
  uma é escalada para que uma senoide chegue a 10% de THD (-20 dB) no mesmo nível que pela 12AX7
  (1,554), calculado da própria curva ao montar as tabelas. Antes a grade recebia os mesmos volts
  da 12AX7 (1,2 V por unidade) e a 300B +6 dB, e as de polarização maior saturavam até 23 dB depois
  (12AU7/6SN7 ~+14 dB, 300B ~+23 dB), fora do curso do Drive. A curva continua a de cada válvula:
  abaixo desse ponto as outras são mais limpas que a 12AX7 (que dobra cedo e suave) e acima dobram
  mais firme, cada uma com sua proporção de 2º e 3º harmônicos. Divisão do Drive (decisão do dono, 2026-12-08): o pré-amp recebe o
  Drive inteiro e a saída dele já desce metade do Drive (em dB), então as válvulas de potência
  recebem só metade; antes recebiam tudo e cortavam primeiro, e a válvula de pré-amp mal importava.
  Limite: acordes cheios do Init já encostam no teto da potência em Drive 0, então nos acordes a
  válvula de pré-amp muda mais a cor que a quantidade; no Drive +24 as de potência sobem 12 dB e
  saturam com qualquer pré-amp. Conferência: a 300B do modelo dá H2 -25/H3 -32 dB a 300 V/-61 V/2400
  Ω, o datasheet -26/-37. Potência: 7591 (padrão, bit a bit), 6L6GC, KT88 (folhas GEC/M-O Valve), no mesmo
  push-pull com a mesma realimentação; muda o corte em relação à polarização (crossover) e a folga
  (raiz da potência push-pull da folha contra os 45 W da folha da 7591, dono 2026-12-09; os 36 W do manual são a 7591 no B+ do órgão: 6L6GC ~0,9 dB depois, KT88 ~3,5 dB depois).
  Só ficam as de mais folga que a 7591 (dono, 2026-12-09): EL34, 6V6GT e KT66 soavam quase iguais
  à 7591 ou saturavam junto ou antes dela (10% de distorção: 6V6GT -2,3 dB, KT66 +1,3, 7591 e EL34
  +2,0, 6L6GC +3,8, KT88 +6,3) e saíram; presets e projetos que as salvaram abrem com a 7591.
  CPU: igual à de antes (tabelas montadas uma vez ao carregar).
- Leslie embutido (Leslie Trem e Leslie Int./Ext.). É um motor separado do órgão, na pasta
  `Source/leslie/` (pedido do dono): `LeslieEngine.h` (rotor, console, microfones),
  `LeslieSpeakers.h` (C8R, 10" parado, divisor) e `LeslieFilters.h` (filtros próprios). Ele lê a saída mono
  do órgão e escreve esquerda/direita; não usa nada de `Source/dsp` e o órgão não usa nada dele. Em
  External a saída é a do órgão, bit a bit. Do manual de
  serviço (pp. 318-324, Dwg. 7/7A/7B) e do manual do dono: o amplificador Leslie alimenta um falante
  parado e um médio giratório por um divisor de frequências. O manual do Festival quase sempre diz
  12" parado + 10" Leslie, mas o Heritage (DSO, Dwg. 7B e o texto), uma passagem do próprio manual
  do Festival e as unidades vistas (Jensen C8R) dão 10" parado + 8" Leslie: o plugin segue estes; dois motores, o lento (chorus) e o rápido
  (Leslie Trem On); Leslie Int./Ext. em External manda o sinal Leslie para a tomada do gabinete
  externo. Interpretação: no plugin só existem esses dois tabs (pedido do dono, 2026-12-05), então
  o órgão inteiro vai para o Leslie (não há Main/Leslie Swell e Great nem Add Main to Leslie), e
  Leslie Trem Off é o motor lento (no órgão o lento só gira com Main Chorus Reverb ligado). External
  = a saída sem o alto-falante, igual à da versão sem Leslie. Escolhidos de ouvido, no jeito de um Leslie 16
  (um só rotor para médios e agudos, sem corneta, graves parados): divisor do Dwg. 7B do Heritage: em série, 50 µF
  sobre o 10" (5 Ω) e a bobina P-8721 sobre o 8", 1ª ordem em ~640 Hz (a bobina não tem valor
  impresso; 2 mH, o valor que dá os mesmos 640 Hz com o 8" de 8 Ω do par principal 12" + 8", que
  usa as mesmas peças). Até 2026-12-06 era um LR4 em 200 Hz, palpite meu; velocidades e partida do Leslie 16 / Fender Vibratone (sem dados do 10L-2S, a unidade
  do Festival): ~40 e ~340 rpm, que o dono, depois de testar o plugin, subiu para 360 rpm (6 Hz) no rápido e ~42 rpm no lento, na mesma proporção; a frenagem do rápido ao lento leva 6-8 s como no Leslie 16 (constante de 2,5 s), e a
  aceleração do lento ao rápido assenta em ~1,5 s (constante de 0,5 s, pedido do dono);
  raio 16 cm (Doppler de uns ±30 centésimos no rápido); microfones a 75 cm do eixo, em campo próximo:
  nível e Doppler seguem a distância real até a janela (como o whirl do setBfree, a partir de Smith et
  al., DAFx-02), então cada passagem pela grade é um inchaço curto e a volta por trás uma queda longa;
  diretividade (-1,9 dB e passa-baixas de
  6 kHz a 1,2 kHz quando a boca do rotor se afasta; o dono achou -6 dB fraco e -18 dB exagerado, que
  escondia o Doppler); o console como caixa com uma só saída, a grade lateral: além do som direto,
  quatro caminhos por paredes (fundo, painel da frente, divisória interna, chão/tampo), cada um de
  outra direção, com o seu próprio Doppler, atraso (0,7-2,9 ms) e mais escuro quanto mais longe, o
  que dá o pente/chorus que se move (o dono achou o Leslie "sem vida" com um só reflexo); motores
  imperfeitos: o tambor gira ±1,5% mais rápido de um lado da volta (desbalanceio) e a velocidade
  oscila ±1,2% algumas vezes por segundo (sempre a mesma sequência, para o resultado ser repetível);
  e dois microfones quase no mesmo ângulo (±10°),
  os dois na grade de ripas da lateral do console, o único lugar por onde se ouve o rotor (foto do
  dono): o giro é sobretudo pulsação de volume e timbre, com pouco movimento estéreo.
- Os falantes do Leslie embutido (só em Internal). Rotor: Jensen C8R de 8" (dados publicados no
  eixo, baffle IEC: fs 125 Hz, Qts 1,86, faixa 80 Hz a 8 kHz). O cone toca para dentro do tambor
  giratório (como num Leslie 16) e o defletor inclinado vira o feixe do eixo para a janela; então o
  que gira é o feixe, e o microfone nunca ouve o cone de frente: corte ressonante em 125 Hz,
  a presença do cone não chega ao microfone: a espuma do tambor a absorve (-3 dB perto de 2,8 kHz) e
  os agudos caem a partir de ~4 kHz (2 polos em 4,2 kHz, mais um em 5,5 kHz; o dono achou o 8" aberto
  demais para um falante dentro de um rotor), cavidade do tambor em ~700 Hz, o cone carregado pelo
  tambor fechado (+1,5 dB perto de 420 Hz, um pouco "caixa"), e com a janela virada para longe só a
  irradiação lateral do cone (um cone de 8" já é direcional acima de ~660 Hz), escura (1,2 kHz). Falante parado de 10" (P-6807, 5 Ω; o
  desenho não dá o fabricante; antes era um 12" Jensen P12Q), no console de fundo aberto: corte
  ressonante de 2 polos em ~100 Hz com Q 1,2 (estimativa minha; o Dó grave da pedaleira, 32,7 Hz,
  sai uns 19 dB mais baixo, e o grave da pedaleira se ouve pelos harmônicos) e o limite do cone em 4 kHz. São curvas minhas a partir desses dados, não medições de um Festival.
- Amplificador de potência e saída externa: pelo manual de serviço (p. 321-322, item II.A e III.B),
  o sinal Leslie passa pelo amplificador Leslie (12AX7 + par de 7591 em push-pull) e só depois, já
  na saída do transformador, chega ao Sw. 6, que escolhe entre o alto-falante embutido e o pino 6
  da tomada 18 do gabinete externo. Então a saturação do amplificador vale também em External, como
  no plugin. DRIVE (0 a +24 dB, parâmetro global, fora dos presets) empurra esse amplificador: a
  entrada sobe com o Drive e desce metade dele logo após o pré-amp (as válvulas de potência
  recebem metade), então o som limpo sobe e os picos achatam.
- O amplificador de potência (`Source/tube/TubeStages.h`, antes `Source/dsp/PowerAmp.h`, desde a 0.8.0; antes era um tanh genérico):
  par de 7591 em push-pull, polarização de -19 V (manual) e corte perto de -33 V (7591 com ~390 V
  de placa), corrente de cada válvula na potência 3/2 da grade, a grade não passa de 0 V (é onde
  satura), realimentação negativa de ~20 dB do secundário do transformador (a quantidade não vem
  impressa; calculada do Dwg. 7A do Heritage: 18K com 82 pF do secundário direto no catodo sem
  desacoplamento da 12AX7, placa de 220K, cathodyne, 7591 levadas à potência máxima com mais ou
  menos a tensão de polarização: ganho de malha ~10. Até 2026-12-06 era 12 dB, palpite meu) resolvida exatamente numa tabela, e queda do B+ do dobrador
  de tensão (até 8%, desce em 10 ms e volta em 200 ms). Ganho 1 para sinal pequeno e o mesmo teto
  do tanh antigo. Diferença para a versão anterior: registros fracos quase iguais (diferença a -45 dB);
  registros cheios ficam mais limpos até perto do teto e uns 1 dB mais altos, e o corte no teto é
  mais duro.
- Saturação mais suave e mais fiel (2026-12-08, o dono achou o Drive áspero: "vai rapidamente
  pegando aqueles harmônicos agudos que racham o som"). Causas, medidas com senoide: (1) com 20 dB
  de realimentação e o joelho da corrente de grade em 80% da polarização, o amplificador ficava
  limpo até o teto e depois plano, um corte duro (de Drive +3 para +6 dB o 9º harmônico saltava de
  -89 para -40 dB); (2) sem sobreamostragem, os harmônicos acima de 24 kHz dobravam de volta como
  tons que não são harmônicos da nota (Drive +24 numa nota de 2 kHz: -20 dB do sinal era aliasing).
  Agora:
  - a corrente de grade começa a carregar a cathodyne em 30% da polarização e grampeia aos poucos
    (impedância de saída alta da cathodyne, grade por capacitor e resistor de grade);
  - corte da 7591 em ~-24 V (era -33 V, palpite sem datasheet): pelo datasheet (classe A1: tela
    300 V, grade -10 V, 60 mA, 10 mA/V, mu 16,8) e a lei 3/2, o corte fica 9 V abaixo de -10 V com
    300 V de tela, ~-24 V com os ~390-415 V do Lowrey. Com -19 V de polarização é classe AB perto
    de B: um pouco de distorção de cruzamento, que a realimentação quase apaga (THD -57 dB a 0,2);
  - o Drive é ganho na grade dos pré-amps dos manuais (V72A/V77A, ½ 12AX7 cada, placa de 100K, sem
    realimentação local: Festival p. 318, tipo no Dwg. 7A do Heritage, V53A/V59A). São os únicos
    estágios entre o gerador e o amplificador que podem saturar: o switching pre-amp V68 tem 680K
    da placa para a grade contra 470K na entrada (ganho ~1,4, linear). O órgão tem um por manual; o
    plugin roda um só na soma dos manuais (dono: sem um por manual, para não pesar), depois das
    chaves de volume (no órgão vêm antes). A pedaleira não passa por ele (entra no switching
    pre-amp), mas sobe junto com o Drive para manter o equilíbrio. Curva: tanh com pequeno
    deslocamento (lado da corrente de grade mais duro: um pouco de 2º harmônico) e o capacitor de
    acoplamento;
  - as duas partes não lineares podem rodar sobreamostradas (padrão Off; 4x em 44,1/48 kHz = 2x em 88,2/96 kHz,
    Chebyshev ordem 10). Com 4x o aliasing cai para ~-80 dB.
  CPU (motor inteiro, registro cheio, 48 kHz): 6,3-6,5% de um núcleo antes, ~7,5% agora.
  Registros cheios já passam do teto em Drive 0 (o acorde de teste fica ~5 dB acima), então com
  Drive alto a onda continua quase quadrada.
- Os parâmetros Leslie vêm depois de todos os outros e o Leslie começa em External: projetos e
  presets de antes abrem com o mesmo som (um parâmetro que o estado salvo não tem volta ao padrão).

- Tabela de vozes do manual (Dwg. 1, Fig. B): Trumpet, Oboe, Sax, Trombone 16', Cello, Strings,
  Clarinet e as flautas do Swell seguem a tabela. No Great seguem a tabela Melodia, Diapason, Viola,
  Cornet, Trombone, French Horn, Flute 4' e String 4' (alguns tabs ligam só certos grupos de
  teclas, como o Trombone 8': grupos 1–5 com o 8' no 850 e o 4' no 600, grupos 6–7 só com o 8' no 1200), e também Clarinet (8' no
  1200), English Horn e Vox Humana. Esses dois têm a mesma linha na tabela (4' e 8' no 1700), então
  soam iguais. O Accomp do Great e todos os ganhos ainda são de ouvido. Tabela editável:
  "Lowrey Tab Voicing".
- "Vib S-H" nos tabs de efeito foi lido como vibrato Slow + Heavy. Quando o sustain do painel e o de
  um efeito estão ligados juntos, vale o mais longo.
- O banco agora tem 65 tons, como o gerador real, para o foldback cair em Fá.
- Foldback das mutações (5 1/3', 2 2/3') no agudo é uma repetição simples; o manual não mostra DBLR nelas.
- A saturação está no lugar do amplificador de potência (não do pré): é um tanh genérico, não um
  modelo do circuito do Dwg. 7.
- AOC segue o desenho 4 do manual (Automatic Orchestra) e o texto do manual do DSO/DSL: as teclas
  C1..C4 do Great formam o acorde; cada tecla presa do Swell entre C3 e C6 ganha as notas do acorde
  que ficam de 3 a 11 semitons abaixo dela (pontos F2..A5), pelo sistema 8'-4'-2'. A mesma nota e
  as duas logo abaixo da melodia ficam de fora. Soft 330 V, Full 430 V. (Nomes do manual.)
- Accomp 8' (Soft/Med.) virou um tab de três estados: Off, Soft, Med. Desde dez. 2026 desce em
  dois níveis como os outros tabs (meia descida Soft, descida total Med.); clique avança um nível,
  arrastar para baixo/cima encaixa no nível mais próximo.
- Pedal Soft/Med./Full está como seletor de três posições.
- O Festival não tem memórias de registração: o manual e as fotos não mostram nenhum pistão de
  preset. O bloco PRESETS é um acréscimo do plugin e segue o modelo da maioria dos plugins:
  - O visor mostra o nome do preset atual, com `*` quando algum tab mudou depois de carregar ou
    salvar, e à direita onde ele está na lista, contado na ordem do BROWSE (FACTORY 3/75, USER 78/80).
  - ◄ e ► passam para o preset anterior ou o seguinte (também as setas do teclado), na mesma ordem
    do BROWSE: os de fábrica sem submenu (os 8 primeiros e Lucy in the Sky), depois cada submenu na
    ordem do menu, depois os do usuário. A lista dá a volta. (Até 2026-12-10 as setas seguiam o
    número do preset, e Lucy in the Sky só vinha depois do último livro.) O número do preset para
    o host e o Program Change não mudou.
  - O plugin abre no Init: no Swell Flute 16', Flute 8', Piccolo 2', Quint 5 1/3' e Tone Color;
    no Great Melodia 8' e Flute 4'; Swell Volume e Great Volume Full, Organ Volume Solo e
    Brilliance Full. O resto fica desligado.
  - BROWSE (ou um clique no visor) abre a lista: Init, os presets de fábrica (os do livro e os
    extras em submenus), os do usuário (cada subpasta vira um submenu), Save As, Load from File,
    Delete (manda para a lixeira) e Open Presets Folder.
  - SAVE nunca escolhe sozinho onde gravar: sempre abre a janela de salvar do sistema, na frente
    da janela do plugin, começando na pasta do preset do usuário atual (com o nome dele) ou na
    pasta de presets (com o nome do preset). Só grava onde o usuário confirmar ali, e mostra o
    caminho completo num balão sob o visor. A pasta de presets só é criada quando o usuário
    salva (se ele cancelar e ela ficou vazia, é apagada) ou pede Open Presets Folder.
    Motivo: no Cubase 15 (macOS) a janela de salvar abria atrás do plugin e na pasta Auto Saves do
    Cubase, porque o YUP não dava pasta ao painel quando o arquivo sugerido ainda não existia.
    `cmake/sso25_file_chooser.cmake` corrige o FileChooser do YUP (Mac, Windows e Linux): abre na
    pasta pedida, com o nome preenchido, acima das janelas do host (Mac: nível de painel modal;
    Windows: dono = janela ativa, extensão .fxp padrão para o aviso de sobrescrever).
    LOAD abre um arquivo de qualquer pasta.
  - Os arquivos são .fxp (programa VST 2, tipo `FPCh`), na pasta `Documentos/Lowrey Festival/Presets`
    (a pasta manteve o nome antigo do plugin para não perder os presets já salvos).
    O bloco de dados é um XML legível com um `PARAM` por tab. O plugin também lê .fxp do tipo
    `FxCk` (um valor por parâmetro) e recusa presets de outro plugin e bancos (.fxb).
  - Um preset guarda a registração: todos os tabs, rockers e o volume do pedal. Glide, expressão,
    master, Drive, afinação, layout MIDI e MIDI Learn ficam de fora (são do projeto).
  - Os presets de fábrica são a lista de programas da DAW. O projeto da DAW guarda qual preset
    está em uso e se ele foi alterado.
  - Os 8 primeiros (Flutes a Chimes) são sugestões minhas, não vêm da Lowrey.
  - Os outros 29 vêm do livro "Fun with the Lowrey Organ" (Barron Smith, Pointer System, por volta
    de 1960):
    - submenu "Fun with the Lowrey Organ": as 23 vozes de destaque do livro (Clarinet, Flute, String,
      Trombone, Trumpet, Cello, Diapason, Saxophone, Oboe, French Horn, Music Box, Guitar, Harpsichord,
      Accordion, Chimes, Celesta, Banjo, Orchestra Bells, Singing Strings, Harp, Theatre Organ,
      Oriental, Calliope);
    - submenu "Additional Special Effects": Steel Guitar, Gypsy Cymbalum, Marimba, Oriental Bells,
      Piano Effect e Echo Chamber.
  - O livro dá cada registração para três modelos antigos (Holiday, Heritage, Lincolnwood). Usei a
    coluna do Lincolnwood, o antecessor do Festival, com quase os mesmos tabs; a do Heritage só
    onde o Lincolnwood pede um tab que o Festival não tem (Diapason e Orchestra Bells). Trocas:
    Geigen 8' do manual inferior vira Diapason 8' (o Heritage usa Diapason nos mesmos lugares),
    String 8' do inferior vira Viola 8', Pedal 16'/8' vira Bourdon 16'/String Bass 8', Organ
    Volume Full vira Solo, 8'-4' Upper to Lower vira Swell to Great. Staccato (no Calliope) não
    existe no Festival e ficou de fora. O livro também pede jeito de tocar: Calliope com o GLIDE
    preso a música toda, Music Box e Chimes uma oitava acima, Diapason e French Horn com as duas
    mãos no manual inferior.
  - O curso do David Carr Glover (Book One) traz só combinações de iniciante (Solo 8' com Clarinet,
    Trumpet ou Flute; Melodia, Trombone ou French Horn embaixo), que já estão cobertas pelo livro
    acima, então nenhuma virou preset.
  - Os 8 últimos são meus de novo, no espírito dos songbooks da época (os do Mark Laub, inclusive
    o havaiano, não estão na internet, então nada aqui vem deles). Cada um usa um recurso do
    Festival que os presets do livro não usam:
    - submenu "Hawaiian": Hawaiian Steel (Glide Auto: aperte o GLIDE quando a nota começa e ela
      sobe deslizando até a afinação), Ukulele Strum (Swell Trem rápido, sem vibrato de afinação,
      como batida) e Hawaiian Vibes (Vibra-Harp com Flute 4');
    - submenu "Home Organ Styles": Moonlight Reeds (AOC: clarinete na frente dos saxes, com o
      acorde da mão esquerda), Musette (Accordion com vibrato rápido e leve), Flute, Delayed
      Vibrato (Glide Vibrato + Auto: aperte o GLIDE com a nota, ela começa reta e o vibrato vem
      depois), Bagpipes (segure um bordão de Lá e Mi embaixo e no pedal) e Full Organ (tudo cheio,
      com os tabs de volume no máximo).
    - O GLIDE é o botão do painel ou o CC 64 (pedal de sustain do teclado MIDI).
  - Os 8 últimos vêm do "Sing Along with Mitch at the Lowrey Organ" (Remick Music, 1961; arranjos
    de Jimmy Carroll, registrações de Mark Laub), submenu "Sing Along with Mitch". Cada música tem
    uma coluna FESTIVAL-CORONATION, então são registrações do próprio Laub para este órgão, tab por
    tab: Carolina in the Morning, Till We Meet Again, Pretty Baby, If You Were the Only Girl, Don't
    Fence Me In, Sweet Adeline, My Buddy e When Irish Eyes Are Smiling.
    - A coluna também cita três tabs que só o Coronation tem (Geigen 8' no Swell, Twelfth 2-2/3' e
      Swell to Pedal); quem tem um Festival pula esses, e os presets também.
    - "Sustain on Medium/Long" do pedal é o rocker Pedal Sust. do próprio Festival; o "Sustain on
      Full" de My Buddy foi lido como Long.
    - Das 12 músicas, 4 repetem outra registração, igual ou quase, e ficaram de fora: Let the Rest
      of the World Go By (igual a Till We Meet Again), By the Light of the Silvery Moon e There's a
      Long, Long Trail (quase If You Were the Only Girl), She Wore a Yellow Ribbon (quase Sweet
      Adeline).
  - Os 4 últimos vêm do "Music of Hawaii for Lowrey Organs" (Boston Music Co., 1961), submenu
    "Music of Hawaii", também da coluna Lincolnwood-Festival-Coronation: Hawaiian Guitar (a
    registração básica que o livro dá para todas as músicas: Guitar no Swell, Swell Volume Full) e
    as três outras combinações havaianas da página V (Hawaiian Guitar & Strings, Hawaiian Flutes,
    Hawaiian Guitar 4').
  - Os 6 últimos vêm de dois livros com colunas Holiday, Heritage e Lincolnwood (fotos de páginas),
    lidos da coluna do Lincolnwood com as mesmas trocas do "Fun with the Lowrey Organ":
    - submenu "Melody Masterpieces" (arranjos de Mark Laub, Elkan-Vogel, 1959): Melodie
      (Tchaikovsky), Polonaise (Chopin) e Clair de Lune (Debussy);
    - submenu "Famous Song Hits" (Famous Song Hits for the Lowrey Organ, Album One): Cocktails for
      Two, To Each His Own e Out of Nowhere.
    - Das 16 páginas, 10 repetem um preset que já existe, igual ou quase, e ficaram de fora: Theme
      from Unfinished Symphony (cordas, como Singing Strings), Polovetzian Dances (Flute 16' e 4',
      como Out of Nowhere), Blue Hawaii (Guitar, como Guitar (Aloha Oe) e Hawaiian Guitar), June in
      January (Solo 8' e Flute 8' em cima, como Clair de Lune), Penthouse Serenade (quase Cocktails
      for Two), I Wish I Didn't Love You So (Trombone 16', como Trombone), One Dozen Roses (como
      Orchestra Bells), Tangerine (quase Trumpet), Beyond the Blue Horizon (To Each His Own sem o
      manual inferior) e Twilight on the Trail (o mesmo Swell do Banjo).
  - Todos os presets que vêm de livros (Fun with the Lowrey Organ, Additional Special Effects, Sing
    Along with Mitch, Music of Hawaii, Melody Masterpieces, Famous Song Hits) tocam pelo Leslie
    embutido no lento (Leslie Int., Leslie Trem Off), pedido do dono (2026-12-05). Os 8 primeiros e
    os meus (Hawaiian, Home Organ Styles) ficam como estavam.
  - O último, "Lucy in the Sky", fica junto dos 8 primeiros no BROWSE (pedido do dono, 2026-12-05);
    vai no fim da lista para os outros não mudarem de número. A introdução foi tocada por Paul
    McCartney num Lowrey DSO Heritage Deluxe; segundo Andy Babiuk (Beatles Gear), com as vozes
    harpsichord, vibraharp, guitar e "music box" juntas (Mal Evans e Neil Aspinall falam num som
    "como uma celesta"). Registração do dono (2026-12-06): dos efeitos só Harpsichord e Music Box,
    mais Piccolo 2' e vibrato rápido e leve; no manual inferior Viola 8', Trombone 8', English Horn 8'
    e Accomp no Med. Bourdon 16' suave no pedal é escolha minha; o Leslie fica desligado
    (External), pedido do dono.
  - Os 11 últimos (submenu "Harry Stoneham", pedido do dono, 2026-12-10) são presets que um amigo do
    dono fez no SSO-25, no estilo do organista inglês Harry Stoneham, e salvou em .fxp: Call me, Fly me
    to the Moon, Hangover Square, Here, there & everywhere, Hey Jude, Hold Fire, Lonesome Road,
    Michaels Theme, Move In, Norwegian Wood e What Now, My love, todos com " HS" no nome. Copiados
    tab a tab dos arquivos; como não guardam válvulas nem layout MIDI, tocam com 12AX7/7591 e não
    mexem no layout.

## MIDI

- Layout padrão: canal 1 = Swell, canal 2 = Great, canal 3 = Pedal. Notas 36..96 = as 61 teclas;
  pedal: nota 36 = Dó grave (soa 32,7 Hz no 16').
- Layout alternativo (parâmetro "MIDI Layout"): um canal, abaixo de C2 vai para o pedal,
  C2..B3 para o Great, de C4 para cima para o Swell.
- CC 11 = expressão, CC 64 = chave do Glide, CC 121 zera os dois, CC 120/123 soltam todas as notas.
  Program Change n = preset n da lista (0..74 = fábrica, 75 em diante = presets do usuário).
- **MIDI Learn**: botão direito num tab, num rocker, no GLIDE, em DRIVE, em EXPRESSION ou em MASTER, depois
  "MIDI Learn" e mexa num controle ou aperte uma tecla. Vale qualquer CC (0..119) ou nota, em
  qualquer canal; o visor mostra o que foi ligado. Um controle aprendido manda no lugar do uso
  padrão (um CC 11 aprendido deixa de ser a expressão; uma nota aprendida deixa de tocar).
  - Modo chave (padrão do CC): de 64 para cima liga, abaixo desliga; em seletores e volumes o CC
    escolhe o valor. Modo alternar (padrão da nota, bom para pedais e pads): cada toque inverte o
    tab ou passa para a próxima posição. O modo de cada controle muda no mesmo menu.
  - Um controle aprendido avisa a DAW (como se o controle da tela tivesse sido mexido): ela mostra o
    valor novo e pode gravar como automação. Enquanto ele se move, e até 300 ms depois, a DAW não
    manda o valor dela por cima. (No Linux isso só acontece com a janela do plugin aberta: sem ela o
    YUP não roda a thread de mensagens no CLAP; o mesmo vale para o Program Change.)
  - Os controles aprendidos ficam salvos no projeto da DAW. Botão direito no painel (fora dos
    tabs) lista todos, esquece um ou todos, e troca o layout dos canais.
  - No mesmo menu, Sound > Amp oversampling (dono, 2026-12-08): Off (padrão desde 2026-12-08), 2x, 4x, 8x, 16x
    para os dois estágios valvulados (pré-amp dos manuais e 7591), a 44,1/48 kHz (em 96 kHz a
    metade, nunca menos de 1x). Não é parâmetro nem vai nos presets: fica no estado do projeto
    (atributo ampOversampling; projetos sem o atributo abrem em Off; os salvos com outra escolha a mantêm). A troca com áudio rodando cruza as
    duas versões em 10 ms (sem clique, sem alocar). CPU só dos estágios, 48 kHz, um núcleo:
    Off ~0,2%, 2x ~0,7%, 4x ~1,3%, 8x ~2,2%, 16x ~4,5%. Aliasing abaixo de 16 kHz numa nota de
    3,5 kHz com Drive alto: -34, -45, -65, -92, -100 dB.
- VST3: as DAWs (FL Studio, Cubase, Live...) não mandam CC a um plugin VST3, só a parâmetros que
  ele indica (IMidiMapping). Desde a 1.1.x cada CC de cada canal tem um parâmetro oculto, como o
  JUCE fazia na 1.0.0 (mesmos IDs), e volta a ser MIDI no plugin (cmake/sso25_vst3_midi_cc.inl,
  aplicado ao wrapper do YUP pelo CMakeLists.txt). No CLAP o MIDI chega direto.
- Bypass da DAW: o órgão fica mudo mas continua lendo o MIDI, então uma tecla solta durante o
  bypass não fica presa quando ele é desligado. O teste `Vst3Host <módulo> midi` confere tudo isso.
- Na DAW: os parâmetros vêm em grupos (Swell, Special Effects, Great, Vibrato - Glide, Controls,
  Pedal, Global), e os rockers mostram os próprios nomes como valor (Light/Heavy, Slow/Fast...).
  Nas DAWs VST3 que oferecem isso (Cubase, Studio One, Reaper e outras), o botão direito também
  mostra o menu da própria DAW para o parâmetro (automação etc.), e a DAW sabe qual parâmetro está
  sob o mouse.

## Painel (uso ao vivo)

- Os tabs respondem no clique (não na hora de soltar). Clique num tab e arraste por cima dos
  vizinhos: todos ficam na mesma posição do primeiro (liga ou desliga vários de uma vez).
- Teclado, com a janela do plugin em foco: as setas esquerda e direita trocam de preset,
  Ctrl/Cmd + e - mudam o tamanho. Algumas DAWs ficam com o teclado para elas.
- Tamanho: arraste o canto inferior direito, ou use o botão SIZE (75% a 250%, ou "Fit to screen").
  A proporção é fixa e o tamanho fica salvo no projeto.
- Duplo clique em EXPRESSION volta para o máximo; em MASTER, para o padrão.
- DRIVE: do amplificador como ele é (0 dB, à esquerda) até distorção pesada (+24 dB). Duplo clique volta ao 0 dB. Desligado no LINE.
- Botão direito (Ctrl-clique no Mac) num tab ou controle abre o MIDI Learn e o menu da DAW, sem
  mexer no tab.
- Visual: madeira gerada por ruído (veio reto de teca, poros) com cera: o friso de cima reflete a
  luz e duas janelas, as bordas e a quina em volta dos painéis também pegam brilho e os poros
  ficam foscos. Os painéis de metal preto têm pintura acetinada: a janela vira um brilho
  cinza-azulado largo e uniforme, escuro na ponta esquerda e mais fraco na direita, que mostra a
  textura fina da pintura; e parafusos. Tabs de
  plástico que inclinam quando ligados, letreiro em Liberation Sans (licença OFL,
  `Resources/fonts/OFL.txt`). Os rocker tabs (Vibrato - Glide e Controls, com LESLIE à esquerda,
  como a fileira STEREO do console) são o mesmo tablete
  fino e brilhante dos tabs, só que mais curto e articulado no meio: sempre há uma ponta afundada,
  mais estreita e na sombra, e a outra fica para fora e mostra a borda do plástico.

## Compilar

Desde a 1.1.0 o plugin usa o [YUP](https://github.com/kunitoki/yup) (antes era JUCE 8). A interface é
desenhada pela GPU (Direct3D no Windows, Metal no Mac, OpenGL no Linux).

```
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release   # clona o YUP no commit fixado no CMakeLists.txt
# ou: cmake -B build -DYUP_DIR=/caminho/do/yup
cmake --build build --target sso25_vst3_plugin sso25_clap_plugin
```
Também há `sso25_standalone_plugin` e `sso25_au_plugin` (Mac), que vão no pacote de release, e
`sso25_lv2_plugin` (Linux), que não vai. No Linux são precisos: ninja-build libasound2-dev libjack-jackd2-dev libcurl4-openssl-dev
libfreetype6-dev libx11-dev libxcomposite-dev libxcursor-dev libxext-dev libxi-dev libxinerama-dev
libxrandr-dev libxrender-dev libxfixes-dev libxss-dev libxtst-dev libxkbcommon-dev libglu1-mesa-dev
libegl1-mesa-dev mesa-common-dev; e `-DSDL_KMSDRM=OFF` na configuração.

O CMake ajusta duas coisas no código do YUP baixado:
- os IDs de classe VST3 passam a ser os da 1.0.0 (JUCE, fabricante Lwry, plugin Lfst), e os números dos
  parâmetros são os que o JUCE dava (hash do ID). O estado salvo pela 1.0.0 é lido. Assim um projeto
  feito com a 1.0.0 abre com esta versão, com a automação nos mesmos controles. O id CLAP continua
  `com.derickgtwk.sso25`.
- no Windows, os shaders Direct3D compilados ficam guardados (`cmake/rive_d3d_shader_cache.inl`, em
  `%LOCALAPPDATA%\SSO-25\ShaderCache`), para não compilar de novo a cada vez que a DAW carrega o plugin.

Testes:
- `EngineTest` (offline, sem framework): afinação, travamento de oitavas, foldback e custo com polifonia
  total, e gera WAVs de demo: `cmake --build build --target EngineTest && ./build/EngineTest .`
- `Vst3Host` (Windows e Linux): carrega o VST3 empacotado como uma DAW e roda os modos `params`, `load`,
  `play`, `state` e `stress`; no Windows também abre e fecha a janela 12 vezes com notas presas (`editor`),
  mede os shaders e testa o menu Size (`resize`).

## Arquivos

- `Source/dsp/ToneGenerator.h`: osciladores mestres (V1) e divisores, 65 tons.
- `Source/dsp/LowreyEngine.h`: mapa de foldback/DBLR, keying, coletores, chassis, pedal, vibrato/glide, saída.
- `Source/dsp/Voicing.h`: o que cada tab liga a quê.
- `Source/dsp/FluteGroups.h`: grupos de teclas e filtros das flautas, por pé.
- `Source/TabDefs.h`: todos os tabs do painel (ids de parâmetro).
- `Source/PluginProcessor.*`: parâmetros, MIDI, presets (lista, arquivos .fxp).
- `Source/FxpFile.h`: leitura e escrita de .fxp (programa VST 2).
- `Source/PluginEditor.*`: GUI do esboço B v3 (tabs, presets, layout, tamanho, atalhos).
- `Source/FactoryPresets.cpp`: os presets de fábrica.
- `Source/Skin.*`: fontes embutidas, textura de madeira encerada, metal acetinado, painéis, parafusos, desenho dos controles.
