# L.U.P.P — Level, Unity & Precision Plugin

![L.U.P.P](docs/images/hero.png)

Från **Little Red Cabin**. Ett referens- och A/B-plugin för mix och mastring. Lägg det sist på master-bussen, dra in referenslåtar och växla mellan din mix (A) och referensen (B) med matchad loudness. Det är en lupp för din mix.

Looken är varm och platt: en elfenbensvit kropp med mörkbruna skärmar, hårfina linjer och versala tangenter. **Salviagrön = A (mix)**, **terrakotta = B (referens)**, med ockra för matchning och markeringar. Logotypen är tre blad i samma färger. Typsnitten (Inter och JetBrains Mono, båda SIL OFL) är inbäddade i pluginet, så det ser likadant ut på alla datorer.

## Sidor

![Alla sidor](docs/images/overview.png)

Analysytan har sju flikar. Bandisoleringen (dra i en frekvensgraf) fungerar på alla frekvenssidor, och A är alltid salviagrön och B terrakotta.

| Flik | Vad den visar |
|---|---|
| **Compare** | Jämför mixen med referensen (eller korridoren) i sju band: ton, bredd, dynamik och fas (med frekvensen för en smal fasdipp, så att den inte låter som att hela bandet är ur fas). Ger en matchningspoäng och konkreta förslag i klartext, till exempel "Add about 2.1 dB in the High mids (1.5k-5k Hz)" |
| **Playback** | Vågform för referensen med mixens toppar ovanpå, fyra cue-punkter, loopregion, zoom och short-term-loudness för A och B under vågformen |
| **Spectrum** | Spektrumet i Pro-Q-stil: överlagrat eller separat, snitt eller live, korridor, B vs A |
| **Correlation** | Faskorrelation per band för A och B (rött där mixen är ur fas), korrelation för hela signalen, förlust vid mononedmixning och svagaste bandet |
| **Stereo Image** | Spectral pan (vänster/höger per band), stereobredd per band eller mid/side-spektrum, vektorskop för A och B |
| **Dynamics** | PSR över tid för A och B, banddynamik (hur mycket varje band rör sig, lägre = mer komprimerat), PSR/PLR/LRA |
| **Loudness** | Short-term och momentary över tid för A och B mot målnivån, tabell med integrated/max/LRA/true peak/PLR, streamingnormalisering för 8 tjänster med förhandslyssning |

### Smarta verktyg
- **Compare:** en bandvis jämförelse som visar var mixen skiljer sig och vad du kan göra åt det. Allt är nivåmatchat via integrated loudness och bygger på mixens långtidssnitt sedan senaste reset
- **Blind test:** X och Y är mixen och referensen i slumpad ordning, fem rundor. Nivåmatchningen slås på automatiskt (det som är starkare låter alltid bättre), och analysen döljs tills testet är klart
- **Snapshot** (Spectrum): fryser mixens kurva som en streckad linje, så att du ser före och efter en ändring. Upp till 3 sparas, och de följer med projektet
- **Snabbguide** (H eller ?): alla kortkommandon och musgester. Den visas automatiskt första gången
- **Högerklick i referenslistan:** relinka en flyttad fil, visa i Utforskaren, flytta upp/ner, ta bort
- **True peak i mätarna:** gul över −1 dBTP, röd över 0
- **Dubbelklicka på en mätare** för att nollställa
- **Save image:** sparar en PNG av hela fönstret
- Fönstret öppnas i samma storlek som sist, och Add... kommer ihåg senaste mappen

### Kortkommandon
B växlar A/B, 1–9 väljer referens, upp/ner byter till föregående/nästa referens, M slår av och på mono, S slår av och på side, L växlar mellan Sync och Loop, Tab byter sida, Esc stänger av bandet och H visar guiden. Pluginfönstret måste ha tangentbordsfokus. I REAPER: högerklicka på FX-fönstrets titel och välj "Send all keyboard input to plug-in", eller använd `Scripts/LUPP_ToggleAB.lua`.

### Playback
- **Sync:** referensen följer projektets tidslinje. Ett klick i vågformen flyttar referensen så att den punkten spelas där DAW:en står nu
- **Loop:** referensen loopar sin loopregion så länge DAW:en spelar. Loopen är sömlös (5 ms crossfade vid varje varv)
- **Cue 1–4:** ett klick hoppar dit, Shift-klick sätter cue-punkten vid spelhuvudet och Alt-klick tar bort den. Cue-punkterna kan också dras i vågformen. **Loop 1-2** loopar mellan cue 1 och 2
- **Shift + dra** i vågformen skapar en loopregion. **Högerklick** öppnar en meny, **scrollhjulet** zoomar och **Shift + scroll** bläddrar
- Startpunkten kan vara negativ, för referenser som ska börja före projektets start

### Streamingnormalisering
Spotifys regler kommer från Spotify själva: −14 LUFS, höjning bara upp till 1 dB under full skala, och Loud-läget −11 LUFS med limiter. Apple Music (−16), YouTube (−14, sänker bara), TIDAL, Amazon Music och Deezer är observerade värden och märks med ~. Klicka på en rad för att lyssna på A och B med den tjänstens nivåjustering. Den ersätter då loudness-matchningen.

## Status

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

### Spektrumanalysator (i Pro-Q-stil)
- [x] Logaritmisk frekvensaxel 20 Hz–20 kHz, fyllda kurvor, tilt (0/3/4,5/6 dB/okt) och utjämning (1/12, 1/6 eller 1/3 oktav)
- [x] **Överlagrat:** A och B i samma graf. Ytan mellan dem färgas terrakotta där referensen har mer energi och salviagrön där mixen har mer
- [x] **Separat:** A överst, referenserna under
- [x] **Skillnad:** en enda kurva, referensen minus mixen, på ±12, ±8 eller ±5 dB. Över nollinjen har referensen mer (lägg till i mixen), under har mixen mer (ta bort). Breda skillnader på 2–3 dB syns tydligt här, fast de ser små ut bland hela spektrumet
- [x] **Omfång:** vanliga spektrumvyn kan visa 60, 36 eller 24 dB. De zoomade lägena följer den starkaste kurvan
- [x] **Snitt:** långtidsspektrum för hela referensfilen (räknas ut i bakgrunden när filen läggs in) och för mixen sedan senaste reset
- [x] **Live:** det som spelas just nu, med valbar hastighet
- [x] Upp till 4 referenser som egna kurvor (den valda plus tre till, som slås på med pricken i listan)
- [x] **Korridor:** snitt och spridning för valfritt antal referenser (C-knappen i listan avgör vilka som ingår)
- [x] Level match: alla kurvor visas som om låtarna vore lika starka (via integrated LUFS)
- [x] Hovra över grafen för att se frekvens, ton, A, B och skillnaden B−A

### Bandisolering
- [x] **Dra i grafen** för att markera ett band. Det spelas solo direkt
- [x] **Solo / Mute:** lyssna bara på bandet, eller ta bort det
- [x] **Dra i kanterna** för att ändra bandet, **dra i mitten** för att flytta det och **scrolla** för att göra det smalare eller bredare
- [x] **Dubbelklick** lägger ett band på en oktav kring den frekvensen
- [x] **Alt + dra** lyssnar tillfälligt på ett band som följer musen, och släpp stänger av
- [x] **Esc** stänger av bandet
- [x] Brantheten är 24 eller 48 dB/okt (Linkwitz-Riley). I Mute-läge summeras allt utanför bandet platt
- [x] Bandet gäller A och B lika, så du kan A/B:a inom bandet
- [x] Etiketten visar **B vs A** inom bandet, alltså hur mycket starkare eller svagare referensen är där (nivåmatchat)
- [x] Alla bandparametrar går att automatisera

### Klickfritt
- [x] A/B-växling (30 ms equal-power)
- [x] Byte av referens under uppspelning: den gamla spelar tills den nya är laddad och tonas sedan ut över 10 ms
- [x] Hopp i tidslinjen (loop, klick i linjalen) och play/stopp: 5 ms crossfade från den gamla positionen
- [x] Bandet på/av och byte mellan Solo och Mute

## Kommande

- Codec-förhandslyssning (MP3/AAC)
- Anteckningar per referens och cue-punkt
- Sparade bandpresets
- Helskärm
- Automatisk linjering av referensen mot mixen (för egna mixversioner)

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
cmake --build build --target LoudnessTest ProcessorTest RobustnessTest LuppHostTest LUPP_VST3
build\LoudnessTest.exe
build\ProcessorTest.exe
build\RobustnessTest.exe
build\LuppHostTest_artefacts\Release\LuppHostTest.exe "build\LUPP_artefacts\Release\VST3\L.U.P.P.vst3"
```

- `LoudnessTest` kör EBU Tech 3341/3342-fallen (integrated med gating, LRA) i 44,1, 48 och 96 kHz.
- `RobustnessTest` testar också jämförelsemodellen (identiska och kända skillnader, nivåkompensation, förslagen, fasflaggning och smala fasdippar, korridor), att skillnadsvyn och dB-omfånget sparas, versaler med å/ä/ö, blindtestet (att ljudet verkligen följer den dolda växlingen, att svaren räknas rätt och att inställningarna återställs), relink, snapshots i projektet och att fönsterstorleken sparas.
- `RobustnessTest` testar också true peak (inter-sample-toppar vid 44,1–192 kHz), stereoanalysen (identisk, inverterad, okorrelerad och enkanalig signal), banddynamik, Spotifys normaliseringsregler (deras eget exempel), loopläget (sampel-exakt och klickfritt), cue-punkter, negativ startpunkt och tidslinjehistorik/PSR, både live och offline.
- `RobustnessTest` testar exakt synk (sampel för sampel mot referensfilen), att alla övergångar är klickfria (hopp, play/stopp, referensbyte, A/B, bandet), bandfiltrens dämpning, referenslistans gränsfall (fler än 16 filer, dubbletter, mono, trasiga och saknade filer, tysta filer), byte av samplerate, alla matchningslägen, udda värdar (för stora block, block på 1 sampel, ingen transport, skräp-state) och ett stresstest med flera trådar.
- `LuppHostTest` laddar den färdiga `.vst3`-filen på samma sätt som en DAW och kontrollerar 5 samplerates × 6 blockstorlekar, slumpade blockstorlekar, 2000 slumpade parameterändringar under uppspelning, parametrarnas text, att state sparas och läses in igen, att offline-rendering är bit-exakt, prepare/release-cykler och 8 instanser samtidigt.
- Alla tester körs också med AddressSanitizer/UBSan och ThreadSanitizer (minnes-, odefinierat beteende- och trådfel).
- `ProcessorTest` kör hela processorn utan DAW: laddning och resampling av referenser, matchning, A/B, monitorlägen, offline-bypass, spektrum (rosa brus blir platt med 3 dB/okt tilt och en sinus hamnar på rätt frekvens) och återställning av state. Med en sökväg som argument (`ProcessorTest skärmdump`) renderar den också GUI:t till PNG-filer.

### pluginval

[pluginval](https://github.com/Tracktion/pluginval) är branschens standardverktyg för att stresstesta plugins. Ladda ner Windows-versionen och kör:

```bat
pluginval.exe --strictness-level 10 --validate "build\LUPP_artefacts\Release\VST3\L.U.P.P.vst3"
```

## Struktur

```
Source/
  PluginProcessor.*     ljudmotor: synk, A/B, matchning, monitorering, state
  PluginEditor.*        GUI
  ReferenceLibrary.*    referenslista, analys och laddning i bakgrundstråd
  dsp/LoudnessMeter.h   EBU R128-mätare (utan JUCE-beroende, real-time-säker)
  dsp/SpectrumCore.h    FFT till logaritmiskt frekvensrutnät, långtidssnitt
  dsp/SpectrumAnalyser.h  live-analys för A/B i egen tråd (lock-free FIFO från ljudtråden)
  dsp/BandIsolator.h    solo/mute av ett frekvensband (Linkwitz-Riley)
  dsp/TruePeak.h        true peak med 4x översampling
  dsp/History.h         loudness/PSR/toppar på projektets tidslinje (lock-free)
  dsp/StreamingTargets.h  streamingtjänsternas normalisering
  ui/ViewData.*         gemensam data för alla sidor, vyinställningar
  ui/BandController.*   bandisolering på alla frekvensgrafer
  ui/GraphUtils.h       ritfunktioner för grafer
  ui/Pages.*            flikrad, Compare, Playback, Correlation, Stereo Image, Dynamics, Loudness
  ui/Overlays.*         blindtest och snabbguide
  dsp/CompareModel.h    bandvis jämförelse, matchningspoäng och förslag (testbar utan GUI)
  ui/AnalyserPanel.*    spektrumvyn
  ui/Theme.h            looken: färger, inbäddade typsnitt, tangenter, bladlogotypen, LookAndFeel
Resources/fonts/        Inter + JetBrains Mono med licenser (SIL OFL)
Scripts/                REAPER-script
Tests/                  testprogram
```

## Bilder

`docs/images` byggs med `tools/`: `synth_songs.py` syntetiserar demolåtar (trummor, bas, ackord), `LuppScreenshots` (byggs med `-DLUPP_BUILD_TESTS=ON`) spelar dem genom pluginet och renderar alla sidor i dubbel upplösning, och `compose.py` gör presentationsbilderna.
