SSO-25 is an organ plugin by derickgtwk.
https://github.com/Derickgtwk/sso25

Each format has its own folder:

  VST3         VST3 plugin, for most DAWs
  CLAP         CLAP plugin, for DAWs that support CLAP
  AU           (macOS only) Audio Unit plugin, for Logic Pro and GarageBand
  Standalone   the organ as an app, without a DAW: open it, click Settings and choose
               the audio driver and device. Every MIDI keyboard plugged in plays; the
               MIDI button on the top bar picks which ones. Under "Organ outputs"
               send Main / Swell, Great and Pedal each to its own outputs of an audio
               interface (Great and Pedal have their own sound with the Leslie rocker
               on LINE; outputs sent to the same place are mixed)

Use the format your DAW supports (or more than one). Where to copy each one is
at the top of this file. The other systems have their own zip on the releases page.

Source-code
  The SSO-25 source code of this version, zipped. How to build it: docs/TECHNICAL.md inside it.

MIDI: channel 1 = upper keyboard (Swell), channel 2 = lower keyboard (Great),
channel 3 = pedals. CC 11 = expression, CC 64 = Glide.

Independent project, not affiliated with Lowrey.
