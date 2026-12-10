O **SSO-25** 0.8.1, plugin de órgão gratuito que recria o Lowrey Lincolnwood, o órgão doméstico americano
dos anos 60 de dois teclados e pedaleira.

## O que mudou desde a 0.8.0

- **LESLIE com três posições: Internal / External / Line.** Clique no terço de cima, do meio ou de baixo
  do tab. **Line** é a saída de linha do órgão, seca (sem Leslie e sem Drive), com cada parte na sua
  saída estéreo na DAW: **saída 1 = Swell**, **saída 2 = Great**, **saída 3 = pedaleira**. Se a DAW não
  ligar a 2ª ou a 3ª saída, o som volta para as que estiverem ligadas. Em Internal e External nada muda:
  tudo sai pela principal.
- **Sem CLEAN.** O fader agora é só **DRIVE**: começa no amplificador como ele é (0 dB) e daí para a
  direita distorce cada vez mais, no pré-amplificador dos teclados, como no órgão. O som limpo é o
  **Line**. Projetos antigos com CLEAN abrem normalmente.
- **Saturação mais suave.** O Drive não "racha" mais de repente: as válvulas entram aos poucos, e o corte
  da 7591 segue a folha de dados.
- **Resposta de frequência do amplificador do console**, dos esquemas: um leve corte de grave na entrada
  dos teclados (a pedaleira não muda), o **Brilliance** em Normal fica mais brilhante conforme o pedal de
  expressão fecha, e o amplificador de potência com a sua realimentação.
- **Válvulas (botão direito > Sound).** Pré-amp: 12AX7 (padrão), 12AT7, 6SN7 e 300B, todas saturando no
  mesmo ponto do Drive. Potência: 7591 (padrão), 6L6GC e KT88, as de mais folga que a 7591. Projetos e
  presets com uma válvula que saiu abrem com a mais parecida.
- **Presets guardam as válvulas e o layout dos teclados (split).** Presets de fábrica e antigos carregam
  12AX7/7591 e não mexem no layout.
- **Oversampling** (botão direito > Sound > Amp oversampling) vira uma configuração do seu computador,
  igual em todos os projetos, e começa em Off.
- **Accomp 8'** desce em dois níveis, como os outros tabs do Great: meia descida = Soft, descida total =
  Med. Um clique desce um nível; depois de Med. volta para Off.
- **SAVE sempre pergunta onde salvar**, com a janela na frente do plugin, em qualquer sistema. Antes, no
  Mac, o preset podia ir parar na pasta de autosave da DAW.
- **Menus**: o clique que fecha um menu não aperta mais o tab ou o fader que está embaixo.
- **Presets novos: banco "Harry Stoneham"** no BROWSE, com 11 registrações (Fly me to the Moon, Hey Jude,
  Norwegian Wood e outras). Os presets de fábrica vão de 64 para 75, e nenhum antigo muda de número.
- **Setas ◄ ►** seguem a ordem do BROWSE (antes pulavam o Lucy in the Sky até o fim).
- **Download novo**: um zip só, com uma pasta por sistema e por formato, e agora com **Standalone**
  (Windows, macOS e Linux), **AU** no Mac e o código-fonte.

## Downloads

Baixe **`SSO-25-….zip`** em **Assets**, logo abaixo. É um arquivo só para todos os sistemas; ao abrir:

```
SSO-25-…/
  LEIA-ME.txt
  Windows/   VST3, CLAP, Standalone
  macOS/     VST3, CLAP, AU, Standalone   (Apple Silicon e Intel)
  Linux/     VST3, CLAP, Standalone
  Codigo-fonte/   o código-fonte desta versão, em zip
```

Cada formato fica na sua pasta, e cada sistema tem um LEIA-ME com onde copiar. **AU** é para Logic Pro
e GarageBand; **Standalone** é o órgão como programa, sem DAW (escolha saída de áudio e teclado MIDI em
Settings).

## O que tem nele

- O painel completo do Lincolnwood: flautas, cordas, palhetas e metais nos dois teclados, e os efeitos
  Chimes, Vibra-Harp, Guitar, Music Box, Accordion e Harpsichord.
- Polifonia ilimitada: como no órgão de verdade, todas as notas estão sempre soando e os tabs só
  escolhem o que você ouve.
- Sustain, ataque lento, vibrato e o Glide, a nota que escorrega e volta.
- AOC (Automatic Orchestra Control), que preenche a harmonia por baixo da melodia a partir do acorde
  da mão esquerda.
- Pedaleira com Bourdon e String Bass.
- 75 presets de fábrica, muitos dos livros de registração da época, e presets do usuário.
- MIDI Learn com o botão direito e painel redimensionável.

## Instalação

Copie o formato que a sua DAW usa para a pasta de plugins do seu sistema (a lista está no LEIA-ME de
cada sistema e no [README](https://github.com/Derickgtwk/sso25#installation)).

**No Mac**, o SSO-25 não é assinado pela Apple. Se o macOS disser que ele "está danificado", rode no
Terminal depois de copiar:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap ~/Library/Audio/Plug-Ins/Components/SSO-25.component /Applications/SSO-25.app
```

**MIDI**: canal 1 = teclado de cima (Swell), canal 2 = teclado de baixo (Great), canal 3 = pedaleira.
