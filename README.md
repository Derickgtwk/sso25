# Lowrey Festival (SSO-25 / FLO / CHO): plugin de órgão

Plugin JUCE (C++17) que emula o órgão Lowrey Festival seguindo a arquitetura do manual de serviço.
Formatos: VST3 e Standalone (Windows/Linux/macOS), mais AU no macOS.

## Arquitetura (o que é fiel ao órgão)

- **Gerador de tons**: 12 osciladores mestres (um por família, como o V1 Hartley) e uma cadeia de
  divisores flip-flop (Eccles-Jordan, V2..V6). Cada divisor é um bit de um contador, então todas as
  oitavas ficam travadas em fase com o mestre ("locked tuning"). O banco tem **61 tons brutos**
  (C2 65,4 Hz até C7 2093 Hz), ondas quadradas com anti-aliasing PolyBLEP, **sempre soando**.
- **Teclas e tabs só fazem keying e filtragem**. Nada é alocado por nota nem por tab, então a
  polifonia é ilimitada: as 61 teclas dos dois manuais com todos os tabs ligados custam o mesmo.
- **Footages**: a tecla k toca o tom `k + deslocamento` do banco (16' = -12, 4' = +12, 2' = +24,
  5 1/3' = +7, 2 2/3' = +19). Quando passa das pontas do banco, **foldback** de uma oitava.
  **8' nunca faz foldback**, porque o banco é exatamente a tessitura de 8'.
- **Dois sistemas de keying**, como no órgão:
  - contatos diretos: Swell 16', 5 1/3', 2 2/3' e Great 8', 4';
  - "firing" com neon e capacitor: Swell 8'-4'-2'. É ele que dá o Sustain (Med./Long, com corte
    quando o neon apaga), o Attack lento (o tubo de ataque derruba a tensão de todo o barramento a
    cada tecla nova), o Swell Trem e o Swell Cancel. Swell to Great, Chimes e AOC disparam esses
    mesmos pontos a partir de outras teclas.
- **Quality control chassis** (um por manual): filtros fixos de flauta por grupo de teclas, os 8
  filtros de triodo (212, 300, 425, 600, 850, 1200, 1700, 2400 Hz) e o amplificador "string doubler".
  Cada tab só define ganhos de roteamento para essa rede (`Source/dsp/Voicing.h`).
- **Pedal**: 25 pedais, monofônico com prioridade para a nota mais grave, divisores próprios
  (V81..V83) a partir do gerador, filtro de 150 Hz, Bourdon 16' e String Bass 8'.
- **Vibrato e Glide** modulam só os osciladores mestres; tudo o que deriva deles segue junto.
- Saída: tabs de volume, Brilliance, pedal de expressão com o reforço de graves, saturação suave do
  amplificador valvulado.

## Onde é interpretação minha

- A tabela de vozes do manual (Drawing 1, Fig. B) está parcialmente ilegível no PDF. Trumpet, Oboe,
  Sax, Trombone 16', Cello, Strings, Clarinet e as flautas seguem a tabela. Tone Color, Solo,
  vozes do Great e os ganhos foram ajustados de ouvido.
- O banco usa as 61 notas pedidas. O órgão real tem 65 tons de gerador e "doubler coils" para a
  oitava de cima do 4' e do 2'; aqui isso virou foldback.
- AOC não aparece nos documentos. Implementei como harmonia: o acorde da mão esquerda soma notas
  abaixo da melodia do Swell, no sistema 8'-4'-2'.
- Accomp 8' (Soft/Med.) virou um tab de três estados: Off, Soft, Med.
- Pedal Soft/Med./Full está como seletor de três posições.

## MIDI

- Layout padrão: canal 1 = Swell, canal 2 = Great, canal 3 = Pedal. Notas 36..96 = as 61 teclas;
  pedal: nota 36 = Dó grave (soa 32,7 Hz no 16').
- Layout alternativo (parâmetro "MIDI Layout"): um canal, abaixo de C2 vai para o pedal,
  C2..B3 para o Great, de C4 para cima para o Swell.
- CC 11 = expressão, CC 64 = chave do Glide, Program Change 0..8 = presets (0 desliga tudo).

## Compilar

```
cmake -B build -DCMAKE_BUILD_TYPE=Release          # baixa o JUCE 8.0.4
# ou: cmake -B build -DJUCE_DIR=/caminho/do/JUCE
cmake --build build --config Release
```
Resultado em `build/LowreyFestival_artefacts/Release/` (VST3, Standalone e AU no Mac).
No Linux são precisos: libasound2-dev libfreetype-dev libx11-dev libxrandr-dev libxinerama-dev
libxcursor-dev libfontconfig1-dev libxext-dev.

Teste offline do motor (sem JUCE): `cmake --build build --target EngineTest && ./build/EngineTest .`
Ele confere afinação, travamento de oitavas, foldback e custo com polifonia total, e gera WAVs de demo.

## Arquivos

- `Source/dsp/ToneGenerator.h`: osciladores mestres e divisores, 61 tons.
- `Source/dsp/LowreyEngine.h`: keying, coletores, chassis, pedal, vibrato/glide, saída.
- `Source/dsp/Voicing.h`: o que cada tab liga a quê.
- `Source/TabDefs.h`: todos os tabs do painel (ids de parâmetro).
- `Source/PluginProcessor.*`: parâmetros, MIDI, presets (8 memórias, SET, 0).
- `Source/PluginEditor.*`: GUI do esboço B v3.
