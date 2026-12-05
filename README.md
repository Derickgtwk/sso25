# SSO-25

**Um órgão doméstico americano dos anos 60, de dois teclados e pedaleira, dentro da sua DAW.**

O SSO-25 é um plugin de órgão gratuito, em VST3 e CLAP, para Windows, macOS e Linux. Ele recria
o Lowrey Festival, um órgão eletrônico valvulado muito comum nas salas de estar dos Estados Unidos
naquela época. O som foi construído a partir do manual de serviço original e conferido com
gravações de órgãos de verdade.

![O painel do SSO-25](docs/sso-25.png)

**[Baixar a versão mais recente](https://github.com/Derickgtwk/sso25/releases/latest)**

## O que ele tem

- **O painel completo do Festival**: os tabs do teclado de cima (Swell) e do de baixo (Great),
  com flautas, cordas, palhetas e metais, mais os efeitos especiais: Chimes, Vibra-Harp, Guitar,
  Music Box, Accordion e Harpsichord.
- **Um órgão de verdade por dentro**: como no original, todas as notas estão sempre soando, e
  os tabs só escolhem e filtram o que você ouve. Por isso não há limite de notas: você pode
  segurar os dois teclados inteiros com tudo ligado.
- **O jeito Lowrey de tocar**: sustain que deixa as notas morrendo depois de soltar a tecla,
  ataque lento, vibrato e o Glide, a nota que escorrega para baixo e volta, a marca registrada
  desses órgãos.
- **AOC (Automatic Orchestra Control)**: você toca a melodia em cima e o acorde embaixo, e o órgão
  preenche a harmonia por baixo de cada nota da melodia, como uma pequena orquestra.
- **Pedaleira** com Bourdon e String Bass, para os graves.
- **O Leslie embutido do Festival**: o tab LESLIE escolhe entre o alto-falante giratório do
  próprio órgão (Internal) e a saída sem ele (External), para usar o seu Leslie, em plugin ou de
  verdade. LESLIE TREM troca o giro lento (chorus) pelo rápido (tremolo). DRIVE leva o amplificador à
  distorção, antes do Leslie.
- **63 presets de fábrica**, muitos deles tirados dos livros de registração da época, e os seus
  próprios presets, que podem ser organizados em pastas.
- **MIDI Learn** em qualquer tab ou controle, com um clique do botão direito.
- **Painel redimensionável**, de 75% a 250%.

## Instalação

Baixe o arquivo do seu sistema na [página de versões](https://github.com/Derickgtwk/sso25/releases/latest),
descompacte e copie o plugin para a pasta abaixo. Depois peça para a sua DAW procurar plugins novos.

| Sistema | VST3 | CLAP |
|---|---|---|
| Windows | `C:\Program Files\Common Files\VST3` | `C:\Program Files\Common Files\CLAP` |
| macOS | `~/Library/Audio/Plug-Ins/VST3` | `~/Library/Audio/Plug-Ins/CLAP` |
| Linux | `~/.vst3` | `~/.clap` |

**No Mac**, o plugin não é assinado pela Apple, então o macOS pode dizer que ele "está danificado".
Depois de copiar, abra o Terminal e rode:

```
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/SSO-25.vst3 ~/Library/Audio/Plug-Ins/CLAP/SSO-25.clap
```

**No Windows**, o SmartScreen pode avisar na primeira vez. É só confirmar.

## Como tocar

- **Três canais MIDI**: canal 1 toca o teclado de cima (Swell), canal 2 o de baixo (Great) e canal 3
  a pedaleira. Se você tem um teclado só, troque o parâmetro "MIDI Layout" para dividir o teclado:
  pedal embaixo, Great no meio e Swell em cima.
- **Pedal de expressão**: CC 11. **Glide**: CC 64, o pedal de sustain do seu teclado MIDI, ou o
  botão GLIDE do painel.
- **Presets**: as setas trocam de preset, o BROWSE abre a lista, e SAVE e LOAD guardam e abrem os
  seus. Eles ficam na pasta `Documentos/Lowrey Festival/Presets`.
- **MIDI Learn**: clique com o botão direito num tab ou controle, escolha "MIDI Learn" e mexa no
  botão ou aperte a tecla que quer usar.
- **CLEAN | DRIVE**: no extremo esquerdo (CLEAN) o amplificador não satura nada; logo depois da marca é o amplificador normal, e daí para a direita ele distorce cada vez mais.

## Para quem quer os detalhes

Como cada parte do órgão foi modelada, o que veio do manual e o que é interpretação, a lista
completa dos presets e de onde eles vieram: [notas técnicas](docs/TECNICO.md).

Para compilar (CMake 3.31 ou mais novo):

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target sso25_vst3_plugin sso25_clap_plugin
```

O CMake baixa o [YUP](https://github.com/kunitoki/yup) e o que ele usa sozinho. No Linux são precisos
os pacotes listados nas notas técnicas.

## Licença e créditos

Por derickgtwk. O código deste repositório é de domínio público ([Unlicense](LICENSE)).

Os plugins compilados também incluem o [YUP](https://github.com/kunitoki/yup) (licença ISC), com o
renderizador [Rive](https://rive.app) (MIT) e o SDL (zlib), o SDK VST3 da Steinberg, o SDK do CLAP
(MIT) e as fontes Liberation (licença OFL).

O SSO-25 é um projeto independente, sem ligação com a Lowrey. Os nomes Lowrey e Festival pertencem
aos seus donos e aparecem aqui só para dizer qual órgão o plugin recria.
