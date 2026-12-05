O **SSO-25** 1.1.0, plugin de órgão gratuito que recria o Lowrey Festival, o órgão doméstico americano
dos anos 60 de dois teclados e pedaleira.

## O que mudou

- A interface agora é desenhada pela placa de vídeo. O painel fica mais leve e mais fluido, e o
  redimensionamento pelo canto acompanha o mouse sem pular ao soltar.
- Os tabs se movem de uma posição para a outra em vez de trocar de repente.
- O menu Size só oferece os tamanhos que cabem na sua tela.
- O som é o mesmo da 1.0.0: o motor do órgão não mudou.
- Projetos e presets salvos com a 1.0.0 abrem nesta versão, com a automação nos mesmos controles.
  Basta instalar por cima da 1.0.0.
- O desenvolvedor aparece como derickgtwk na lista de plugins da DAW (antes era Lowrey Project).
  Peça para a DAW procurar plugins de novo depois de instalar.

## Downloads

Escolha o arquivo do seu sistema em **Assets**, logo abaixo:

- **Windows** (64 bits): `SSO-25-…-windows-x64.zip`
- **macOS** (Apple Silicon e Intel): `SSO-25-…-macos.zip`
- **Linux** (64 bits): `SSO-25-…-linux-x64.zip`

Cada pacote traz o plugin em **VST3** e em **CLAP**, e um LEIA-ME com as pastas de instalação.

## O que tem nele

- O painel completo do Festival: flautas, cordas, palhetas e metais nos dois teclados, e os efeitos
  Chimes, Vibra-Harp, Guitar, Music Box, Accordion e Harpsichord.
- Polifonia ilimitada: como no órgão de verdade, todas as notas estão sempre soando e os tabs só
  escolhem o que você ouve.
- Sustain, ataque lento, vibrato e o Glide, a nota que escorrega e volta.
- AOC (Automatic Orchestra Control), que preenche a harmonia por baixo da melodia a partir do acorde
  da mão esquerda.
- Pedaleira com Bourdon e String Bass.
- 63 presets de fábrica, muitos dos livros de registração da época, e presets do usuário.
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
