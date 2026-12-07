O **SSO-25** 0.8.0, plugin de órgão gratuito que recria o Lowrey Lincolnwood, o órgão doméstico americano
dos anos 60 de dois teclados e pedaleira.

## O que mudou desde a versão anterior

- **Leslie embutido.** Dois rocker tabs novos, LESLIE e LESLIE TREM, à esquerda da faixa Controls,
  como na fileira STEREO do Lincolnwood:
  - LESLIE **Internal** toca pelo alto-falante giratório do próprio órgão: um rotor só para médios
    e agudos, com o grave parado num woofer, no jeito de um Leslie 16. O som dos falantes também
    está lá: o Jensen C8R de 8" no rotor e um 10" parado no console de fundo aberto, com o divisor
    de frequências do esquema do Heritage. **External** tira esse
    alto-falante, para você usar o seu Leslie (plugin ou gabinete de verdade).
  - LESLIE TREM **Off** gira devagar (chorus), **On** gira rápido (tremolo), com o tempo de
    partida e de parada do rotor.
- **Amplificador de potência modelado**: o par de válvulas 7591 em push-pull com realimentação
  negativa (cerca de 20 dB, calculada do esquema do Heritage), no lugar da saturação genérica. Fica limpo até perto do
  máximo e então corta, e a fonte cede um pouco quando você toca forte. Registros cheios soam um
  pouco mais limpos e cerca de 1 dB mais altos que antes.
- **Divisores como no osciloscópio**: a forma de onda dos divisores segue capturas de um Heritage.
  Do 3º divisor para baixo eles têm tanto harmônico par quanto o 1º, então as oitavas médias e
  graves ficam um pouco mais encorpadas.
- **Ataque lento mais rápido**, com os valores do esquema do Heritage (Dwg. 6A): a nota cresce em
  cerca de 0,1 s, como numa gravação de demonstração do Heritage, em vez de 0,2 s. Cada tecla nova
  ainda faz o acorde segurado baixar e voltar, como diz o manual, só que menos fundo.
- **CLEAN | DRIVE**, um fader só no lugar do botão CLEAN: no extremo esquerdo o amplificador não satura
  (o antigo CLEAN); logo depois da marca é o amplificador normal (o padrão), e daí para a direita ele
  distorce cada vez mais, antes do Leslie, como no órgão. Projetos com CLEAN ligado abrem com o fader
  no extremo esquerdo.
- Projetos e presets salvos antes abrem com o Leslie em External.

## Downloads

Escolha o arquivo do seu sistema em **Assets**, logo abaixo:

- **Windows** (64 bits): `SSO-25-…-windows-x64.zip`
- **macOS** (Apple Silicon e Intel): `SSO-25-…-macos.zip`
- **Linux** (64 bits): `SSO-25-…-linux-x64.zip`

Cada pacote traz o plugin em **VST3** e em **CLAP**, e um LEIA-ME com as pastas de instalação.

## O que tem nele

- O painel completo do Lincolnwood: flautas, cordas, palhetas e metais nos dois teclados, e os efeitos
  Chimes, Vibra-Harp, Guitar, Music Box, Accordion e Harpsichord.
- Polifonia ilimitada: como no órgão de verdade, todas as notas estão sempre soando e os tabs só
  escolhem o que você ouve.
- Sustain, ataque lento, vibrato e o Glide, a nota que escorrega e volta.
- AOC (Automatic Orchestra Control), que preenche a harmonia por baixo da melodia a partir do acorde
  da mão esquerda.
- Pedaleira com Bourdon e String Bass.
- 64 presets de fábrica, muitos dos livros de registração da época, e presets do usuário.
- MIDI Learn com o botão direito e painel redimensionável.

## Instalação

Descompacte e copie `SSO-25.vst3` e/ou `SSO-25.clap` para a pasta de plugins do seu sistema
(a lista está no LEIA-ME e no [README](https://github.com/Derickgtwk/sso25#instalação)).

**No Mac**, o plugin não é assinado pela Apple. Se o macOS disser que ele "está danificado", rode no
Terminal depois de copiar:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap
```

**MIDI**: canal 1 = teclado de cima (Swell), canal 2 = teclado de baixo (Great), canal 3 = pedaleira.
