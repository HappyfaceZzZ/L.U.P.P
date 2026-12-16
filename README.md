# L.U.P.P — Level, Unity & Precision Plugin

Ett referens- och A/B-plugin för mix och mastring. Lägg det sist på master-bussen, dra in referenslåtar och växla mellan din mix (A) och referensen (B) med matchad loudness. Det är en lupp för din mix.

Färgerna är linsens färgfel: **cyan = A (mix)**, **magenta = B (referens)**.

## Status: etapp 1

- [x] Upp till 16 referenser, dra och släpp in i pluginet (WAV, AIFF, FLAC, MP3, OGG, plus det Windows Media kan läsa)
- [x] Referenserna synkas med DAW:ens transport, med valbar startpunkt och knappen "Align to playhead"
- [x] A/B med 30 ms equal-power-crossfade (inga klick). Kortkommando **B** i pluginet, **1–9** väljer referens
- [x] EBU R128-mätning för båda sidor: momentary, short-term, integrated, LRA, sample peak, PLR och max-värden
- [x] Loudness-matchning: Ref → Mix, Mix → Ref, mål-LUFS och tystaste
- [x] Monitorering: stereo, mono, vänster, höger och side
- [x] Referenslistan går att sortera med drag
- [x] Fritt skalbart fönster
- [x] Rendering/bounce släpper alltid igenom mixen orörd, så L.U.P.P kan aldrig råka hamna i en export
- [x] Allt sparas i projektet, och loudness-analysen cachas tills filen ändras
- [x] `Scripts/LUPP_ToggleAB.lua`: ett REAPER-script som växlar A/B från ett globalt kortkommando

## Kommande etapper

2. True peak (4x översampling), loudness-historikgraf och spektrum med differenskurva (referens minus mix)
3. Korrelation per band, Spectral Pan, mid/side-spektrum, PSR och tonal balans mot genremål (snitt av flera referenser)
4. Filterbank med egna presets och klickbara/svepbara band, samt cue/loop-punkter per referens
5. Blindtest, förhandslyssning med streamingnormalisering (Spotify/Apple/YouTube), codec-förhandslyssning (MP3/AAC), auto-linjering av egna mixversioner, anteckningar och helskärm

## Bygga på Windows

Det här behövs: Visual Studio 2026 med arbetsbelastningen "Desktop development with C++", CMake och Git.

Öppna **Developer Command Prompt for VS 2026** i repo-mappen:

```bat
cmake -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --target LUPP_VST3
```

Generatorn `Visual Studio 18 2026` kräver en ny CMake (4.2 eller senare). Om CMake säger att generatorn inte finns kan du uppdatera CMake eller använda Ninja, som följer med Visual Studio:

```bat
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target LUPP_VST3
```

JUCE hämtas automatiskt vid första konfigureringen. Om du redan har JUCE lokalt kan du lägga till `-DJUCE_DIR=C:/sökväg/till/JUCE`.

Pluginet hamnar i `build/LUPP_artefacts/Release/VST3/L.U.P.P.vst3`. Kopiera det till `C:\Program Files\Common Files\VST3`, eller lägg till build-mappen bland REAPERs VST-sökvägar (Preferences → Plug-ins → VST) och tryck **Re-scan**.

## Tester

```bat
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DLUPP_BUILD_TESTS=ON
cmake --build build --target LoudnessTest ProcessorTest
build\LoudnessTest.exe
build\ProcessorTest.exe
```

- `LoudnessTest` kör EBU Tech 3341/3342-fallen (integrated med gating, LRA) i 44,1, 48 och 96 kHz.
- `ProcessorTest` kör hela processorn utan DAW: laddning och resampling av referenser, matchning, A/B, monitorlägen, offline-bypass och återställning av state.

## Struktur

```
Source/
  PluginProcessor.*     ljudmotor: synk, A/B, matchning, monitorering, state
  PluginEditor.*        GUI
  ReferenceLibrary.*    referenslista, analys och laddning i bakgrundstråd
  dsp/LoudnessMeter.h   EBU R128-mätare (utan JUCE-beroende, real-time-säker)
  ui/Theme.h            färger, typsnitt, LookAndFeel
Scripts/                REAPER-script
Tests/                  testprogram
```
