# D-70 Synth (clone do Roland D-70) — VST3 + Standalone (Windows)

## Como compilar no Windows (local)
Requisitos: Visual Studio 2022 (carga "Desenvolvimento para desktop com C++"), CMake 3.22+ e Git.

```
cd D70Synth
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Saidas (em `build/D70Synth_artefacts/Release/`):
- `VST3/D-70 Synth.vst3` — copie para `C:\Program Files\Common Files\VST3`
- `Standalone/D-70 Synth.exe`

## Compilar na nuvem (GitHub Actions ou AppVeyor)
Nao precisa instalar nada no seu PC — o build roda em uma maquina Windows
na nuvem e voce baixa o `.vst3`/`.exe` prontos.

### GitHub Actions (ja incluso em `.github/workflows/build.yml`)
1. Crie um repositorio no GitHub e suba este projeto (`git init && git add . && git commit -m "D-70 Synth" && git remote add origin <seu-repo> && git push -u origin main`).
   O `.gitignore` ja exclui os arquivos grandes (`.sf2`, `build/`).
2. Va na aba **Actions** do repositorio no GitHub — o workflow "Build (Windows)"
   roda sozinho a cada push.
3. Quando terminar (icone verde), abra o run e baixe os artefatos
   **D70Synth-VST3** e **D70Synth-Standalone** no final da pagina.

### AppVeyor (`appveyor.yml` na raiz do projeto)
1. Entre em https://www.appveyor.com/ e faca login com sua conta do GitHub.
2. "New Project" → selecione este repositorio. O AppVeyor le o `appveyor.yml`
   automaticamente e builda a cada push.
3. Na pagina do build, aba **Artifacts**, baixe o `.zip` do VST3 e do Standalone.

## Solucao de problemas: "CMake Generate step failed"
Essa mensagem e generica — o Visual Studio mostra ela quando voce abre a
pasta direto nele (File > Open > Folder) e a etapa de configuracao do CMake
falha, mas esconde o motivo real num painel separado. Para ver o erro de
verdade:

1. Abra o **"Developer PowerShell for VS 2022"** (procure no menu Iniciar).
2. Rode:
   ```
   cd caminho\para\D70Synth
   cmake --preset windows-x64
   ```
3. Leia a ultima mensagem de erro no terminal (agora completa, nao cortada).

O motivo mais comum e o `cmake -B build` nao conseguir **baixar o JUCE do
GitHub** (a 1a configuracao faz um `git clone` do JUCE sozinha, e isso
precisa de internet liberada — falha atras de proxy/firewall corporativo ou
sem conexao). Se for isso, o erro vai mencionar `git clone` ou
`FetchContent`. Solucoes:
- Testar a mesma maquina com `git clone https://github.com/juce-framework/JUCE.git`
  direto no terminal — se isso tambem falhar, o problema e de rede/proxy,
  nao do projeto.
- Rodar sem VPN/proxy corporativo, ou liberar `github.com` nas regras de rede.

Se o erro for outro (versao do CMake, do Visual Studio, etc.), me mande o
texto completo que aparece apos rodar o comando acima.

Ja incluido no projeto para evitar esse problema:
- `CMakePresets.json` — assim o Visual Studio usa sempre o gerador correto
  (Visual Studio 17 2022 x64) em vez de tentar adivinhar.
- `GIT_SHALLOW`/`GIT_PROGRESS` no `CMakeLists.txt` — clone do JUCE mais
  rapido e com log visivel (antes ficava "mudo" durante o download).

### Depois de baixar o build
O `.sf2` nao vai pelo git/CI (e grande demais). Depois de instalar o
`.vst3`/`.exe`, copie o `D70 Tones.sf2` para `%APPDATA%\D70Synth\Assets\SF2\`
(veja a secao abaixo).

## Instalar o SoundFont (D70 Tones.sf2)
O plugin toca as amostras reais do D-70 a partir de `D70 Tones.sf2`. Copie o
arquivo (esta em `Assets/SF2/D70 Tones.sf2`) para uma destas pastas do Windows:

```
%APPDATA%\D70Synth\Assets\SF2\D70 Tones.sf2
```

O plugin procura nesse caminho automaticamente ao abrir. Se preferir, use o
botao "Carregar .sf2" no proprio painel para apontar o arquivo manualmente
(o caminho escolhido fica salvo no projeto/preset da DAW).

## Estado atual (v0.2 — motor de som real)
- Projeto JUCE com VST3 + Standalone, instrumento com entrada MIDI.
- 8 controles do painel ligados a parametros (automacao do DAW e MIDI CC via USB).
- Leitor de arquivos `.syx` Roland (botao "Carregar .syx").
- **Motor SoundFont proprio** (`Source/SF2Sound.*`, `Source/SF2Voice.*`): le o
  `.sf2` (RIFF) sem bibliotecas externas, toca as 119 tones/489 amostras do
  D-70 com interpolacao linear, loop e envelope ADSR por zona.
- Controles do painel como **faders deslizantes** (sliders verticais), nao mais
  knobs rotativos. Todos os 8 faders agora afetam o som: Volume, Cutoff e
  Resonance controlam um filtro passa-baixa por voz, Attack/Release somam
  tempo ao envelope de cada amostra, Tone Level e um ganho extra, e
  Chorus/Reverb aplicam efeitos globais pos-sintese.
- **Botoes de categoria de instrumento** (Piano, Orgao, Guitarra/Baixo,
  Cordas, Vocal, Metais, Sopros, Percussivos Melodicos, Sintetico,
  Bateria/Percussao) em vez de uma lista unica de tones. Cada botao so
  aparece se o SoundFont carregado tiver tones daquela categoria, e abre uma
  lista com os tones do grupo. A classificacao e por palavras-chave no nome
  do tone (`Source/ToneCategories.h`) — ajustar se o manual original do D-70
  usar nomes de grupo diferentes.
- O motor SoundFont agora toca **camadas simultaneas** de amostra por nota
  (ex.: pares estereo L/R), nao so a primeira zona encontrada.
- Visual "estilo hardware" (`Source/D70LookAndFeel.h`), agora calibrado por
  uma **foto real de um D-70**: corpo fosco quase monocromatico
  (preto/cinza-chumbo, sem o laranja/metal brilhante de uma tentativa
  anterior), moldura recuada ao redor dos faders, tela LCD pequena e
  retroiluminada (verde monocromatico) mostrando o tone atual, faders com
  capa cinza-escura (nao colorida) e um dial decorativo grande do lado
  direito (estetico por enquanto). Ainda e uma aproximacao 2D desenhada a
  mao, nao um escaneamento/modelo 3D do painel.
- Recebi tambem o **manual original (Owner's Manual) do D-70**, salvo em
  `Docs/D-70_OM.pdf`. Isso confirmou uma coisa importante: **o D-70 de
  verdade nao tem botoes fisicos de categoria de timbre** (isso e mais do
  D-50) — ele navega Tones/Patches/Performances pelo visor LCD + dial de
  valor + botoes Number/Bank. Os botoes de categoria deste plugin sao uma
  conveniencia de software (foi pedido explicitamente), nao uma copia do
  hardware. O manual tambem detalha a estrutura real (Tone Palette com 4
  Sections L-1/L-2/U-3/U-4, parametros Level/Pan/Cutoff/Resonance/Attack/
  Release por Tone, Patch, Performance, User Set).
- **CCs MIDI dos 8 faders agora batem com o capitulo "MIDI Implementation"
  do manual oficial** (p.202-211), em vez dos numeros genericos do inicio
  do projeto:
  - `Volume` → **CC7**, igual ao D-70 real.
  - `Cutoff/Resonance/Attack/Release` → **CC16-19** (Tone Palette Slider
    1-4 / General Purpose 1-4) — as mesmas 4 CCs que os 4 faders fisicos
    da Tone Palette do D-70 usam. No hardware real esses 4 faders sao
    *reatribuiveis* (editam Level/Pan/Key Shift/Fine Tune OU Cutoff/
    Resonance/Attack/Release, dependendo da secao/pagina selecionada no
    painel); este plugin fixa as mesmas 4 CCs sempre em Cutoff/Resonance/
    Attack/Release, por nao ter o conceito de "secao ativa" do hardware.
  - `Tone Level` (CC12), `Chorus` (CC93) e `Reverb` (CC91) **nao
    correspondem a nenhuma funcao fixa do D-70** (no hardware original,
    Chorus/Reverb so sao editados via Patch, por SysEx, nao por CC em
    tempo real) — sao convencoes deste plugin, documentadas em
    `Source/PluginProcessor.h`.
  - Confirmado tambem que o `d70_orig.syx` do usuario usa o cabecalho
    `F0 41 10 39 12` correto (Roland=41H, Device#1=10H, Model D-70=39H,
    comando DT1=12H) — bate exatamente com o formato do manual (p.203-204).
  - **Implementado**: o botao **"Tones do .syx"** decodifica os Tones reais
    gravados no arquivo (nao so os bytes brutos) usando o mesmo mapa de
    enderecos DT1 do manual (`Source/SysexPatchParser.h`, Table 6 "Tone",
    p.208): reconstroi um mapa esparco endereco→byte a partir de todas as
    mensagens DT1 com checksum valido, varre o endereco `01:75:01` (Tone
    Internal, 128 tones) e `00:06:51` (Tone Temporary, Part 1-5 × Secao
    1-4), e le nome (10 ASCII), Cutoff, Resonance, ENV Attack Time, ENV
    Release Time e TVA Level de cada um — exatamente os bytes que o D-70
    grava na memoria ao salvar um Tone. Escolher um Tone na lista aplica
    esses valores reais direto nos faders Cutoff/Resonance/Attack/Release/
    Tone Level do plugin.
  - Testado com o `d70_orig.syx` do usuario: as 147 mensagens tem checksum
    valido, e os 128 Tones da tabela Internal foram decodificados com nomes
    corretos (ex.: "A.Piano p1", "E.Piano pp", etc.) e parametros plausiveis
    (Cutoff/Resonance/Attack/Release em 0-127, como no hardware real). Os
    nomes batem exatamente com a lista oficial "Factory Preset — Tone" do
    manual (p.192-193: a11="A. Piano p1", a15="E. Piano pp", etc.).
  - **Correcao**: conferindo a tabela de enderecos do Tone (p.208) em alta
    resolucao, percebi que Attack/Release precisam vir do envelope **TVA**
    (amplitude, enderecos 0x2F/0x35) e nao do TVF (filtro, 0x22/0x28) — e o
    TVA que corresponde ao ADSR de amplitude que os faders deste plugin
    controlam. Corrigido em `SysexPatchParser.h`. Validado contra o .syx
    real: orgaos ("E.Organ 10/11", "R.Organ 1") agora saem com Attack/
    Release = 0 (correto — organ liga/desliga na hora), e pads/cordas/coro
    ("Slow Str 1", "JP Pad 1", "GhostChoir") saem com Attack bem mais alto
    que pianos — exatamente o esperado por tipo de instrumento.
  - **Patches agora tocam em camadas (LA)**: todas as Secoes ligadas do Patch
    (ate 4) tocam juntas na mesma nota, cada uma com a waveform real do seu
    Tone e o Level/Pan da propria Secao. Vozes subiram de 24 para 64 (4 camadas
    por nota). Cada camada tem seu proprio Cutoff/Resonance/Attack/Release/
    Level (valores do Tone + deltas da Secao); os faders do painel so exibem
    os valores da primeira Secao e continuam valendo no modo de preset unico.
  - Cada camada respeita o **Key Mode** do Patch (Layer = teclado inteiro; Split =
    Secoes L-1/L-2 abaixo do Split Point e U-3/U-4 acima; Zone = Zone Lower/Upper de
    cada Secao), alem do **Key Shift** e do **Fine Tune** da propria Secao (Fine Tune: 64 = 1 semitom, conforme o manual p.113).
  - **Agora troca o som de verdade, nao so os faders**: cada Tone do D-70
    grava qual waveform PCM original ele usa ("Original Tone Media" + Number,
    Table 6) — descobri que isso corresponde exatamente aos bancos I1/I2/I3
    do SoundFont do usuario (confirmado batendo os 128 nomes do .syx com os
    nomes dos presets do .sf2: ex. o Tone "A.Piano p1" usa I1 01 "A.PIANO 1").
    Escolher um Tone ou Patch no `.syx` agora tambem troca o preset do
    SoundFont para a waveform real correspondente — antes, so os faders
    (Cutoff/Resonance/Attack/Release/Level) mudavam e continuava tocando
    qualquer amostra que estivesse selecionada antes.
  - **Novo botao "Patches do .syx"**: decodifica os 128 Patches completos
    (Table 5 + Table 52, p.208) — nome do Patch e as 4 Secoes (L-1/L-2/U-3/
    U-4), cada uma com Tone Select, Level, Pan, Output Assign e os deltas de
    Cutoff/Resonance/Attack/Release sobre o Tone escolhido. Escolher um
    Patch na lista resolve o Tone da Secao 1, soma os deltas do Patch sobre
    os valores crus do Tone (exatamente como o D-70 real combina Tone +
    Patch Section) e aplica o resultado combinado nos faders. Testado:
    os 128 nomes de Patch decodificados batem com a lista "Factory Preset —
    Patch" do manual (p.190: A11="GrandPf Sw", A12="Grandioso", etc.).

## Painel (v0.3) — layout refeito a partir da foto real
O editor agora segue a disposicao do D-70 da foto: faixa escura no topo com o
logo "Roland D-70 / Super LA Synthesizer", **Tone Palette** (4 faders =
Cutoff/Resonance/Attack/Release, as mesmas CC16-19 do hardware), uma secao de
**Level/Effect** (Tone Level, Chorus, Reverb), **LCD verde-amarelado** pequeno,
grade de botoes (categorias de timbre + Abrir .syx/.sf2, Tones, Patches) e o
**Value Dial** preto a direita. Embaixo, o **teclado de 76 teclas (E1-G7)**
tocavel com o mouse (notas vao pro mesmo motor que o MIDI USB), com a faixa
esquerda do hardware: fader de **Volume** (master) e alavanca de bend
(decorativa por enquanto). Continua sendo desenho 2D, nao modelo 3D.

## Simplificacoes atuais do motor de som (documentadas para corrigir depois)
- Quando um tone tem varias camadas de velocidade sobrepostas na mesma nota,
  toca-se so a primeira zona encontrada (sem crossfade de camadas).
- Modulators do SoundFont (pmod/imod) e o filtro (initialFilterFc/Q) ainda
  nao sao aplicados — so volume/pan/afinacao/envelope de amplitude.
- `delay` e `hold` do envelope de amplitude sao ignorados (ataque comeca
  imediatamente).

## Proximos passos
1. Extrair o `D70_Waveforms.rar` (mesmo esquema de `.z01/.z02/../.zip`) e enviar
   o `D70 Waveforms.sf2`, caso cubra waveforms "U"/"D" que o Tone referencie
   (o SoundFont atual so cobre I1/I2/I3, que ja usamos para resolver o som
   real dos Tones/Patches do .syx).
2. Parametros Lower/Upper do Patch (Table 51: portamento, solo/legato, velocity mode —
   usados por poucos Patches do .syx: <=6 de 128) e Velocity Curve/Sens do Patch.
3. Camadas de velocidade, filtro e modulators do SoundFont.
4. Botoes reais do painel (Part, Edit, Function F1-F5...) mapeados para MIDI CC 80-83/SysEx,
   bender/modulation funcionando, e fidelidade visual maior (texturas, serigrafia).


## Visual 3D (v0.4)
Interface com aparencia 3D **simulada em 2D** (Graphics do JUCE): teclas com topo/face frontal/laterais, sombra das teclas pretas e tecla que afunda ao tocar (`Source/D70Keyboard.h`), botoes em relevo com tampa e sombra, paineis recuados com sombra interna, LCD com vidro/reflexo, Value Dial cilindrico com serrilhado e brilho, chassi com bisel e face frontal. Geometria 3D real em OpenGL nao foi feita por nao poder ser compilada/testada aqui.

## Performance (v0.5)
Pitch Bender (+-2 semitons, MIDI pitch wheel ou alavanca do editor com retorno por mola) e Mod Wheel (CC1 ou roda do editor, vibrato 5.5 Hz de ate 60 cents) agora funcionam de verdade em todas as vozes (`bendNorm`/`modNorm` no processador, `Source/D70Bender.h`).

## Botoes do painel (v0.6)
CC80 = Hold (sustain, igual ao CC64); CC81 = proximo Tone; CC83 = Tone anterior; CC82 = Panic (todas as notas off + recentra bender/mod). Os CCs sao os "botoes" do D-70 real (Pedal/Tone Palette/Play/Tone-Zone), mas a funcao atribuida a cada um e convencao do plugin, nao do hardware. No editor: botoes "< Tone", "Tone >", "Hold" e "Panic" abaixo do LCD. O sustain (CC64) ja funciona via JUCE Synthesiser.

## D70 Waveforms.sf2 (recebido)
Extraido das partes .z01-.z03 + .zip (CRC ok): 41 MB, 119 presets (I1/I2/I3 com 1 waveform bruta cada, 490 amostras). Fica em `Assets/SF2/D70 Waveforms.sf2` (nao incluido no zip do plugin) e carrega pelo botao "Abrir .sf2" ou na mesma pasta de instalacao de `D70 Tones.sf2`. O padrao continua sendo `D70 Tones.sf2` (Tones de fabrica prontos); com o Waveforms carregado, Tones/Patches do .syx tocam a waveform crua de mesmo banco/numero, sem o shaping do Tone original.

## Velocity do Patch (v0.7)
Velo Curve (Table 5, 0x0B, valores 0-3 = curvas 1-4) e Velo Sens (0x0C, 0-127) do Patch agora afetam o volume de todas as camadas: Sens 127 aplica a curva inteira, Sens 0 deixa o volume independente da forca (como o diagrama do manual). **O formato das 4 curvas e aproximado** (linear / convexa / concava / S), porque os diagramas do manual nao sao legiveis por OCR; compare com o hardware e ajuste `shapeVelocity()` em `SF2Voice.h`. Presets avulsos seguem lineares.

## Parametros Lower/Upper do Patch (v0.8)
Table 51 (Lower em 0x0F, Upper em 0x19) agora e lida e aplicada: Secoes 1-2 = Lower, 3-4 = Upper.
- **Velocity Mode / Threshold:** Normal (1o e 2o Tone soam juntos), Switch (1o Tone abaixo do Threshold, 2o a partir dele), Mix (crossfade de +-32 de velocity em torno do Threshold; largura aproximada).
- **Key Assign Solo:** monofonico por metade (nota nova corta a anterior da mesma metade, dentro da zona dela). Em Layer, se so uma metade estiver em Solo as duas cobrem o mesmo teclado, entao o solo e ignorado. **Solo Legato (v1.2): ver abaixo.**
- **Portamento:** so com Solo; desliza do ultimo tom da camada, tempo aproximado (~20 ms a ~2 s conforme P.Time). **Modo Auto (v0.9): so desliza quando a tecla anterior ainda esta pressionada (legato fisico), via flag por bloco de audio — impreciso se varias notas cairem no mesmo bloco.** Portamento MIDI RX e Pan RX nao implementados.
Compare com o hardware: os tempos/larguras sao estimativas, nao medidos.

## Performances (v1.0)
Botao **Perfs** (ao lado de Tones/Patches): le as 64 Performances Internal do `.syx` (Table 4, 241 bytes cada, a partir de 00:25:41; Part setting da Table 41 a partir de +0x15, 29 bytes por Part). Ao escolher uma, aplica o Patch Internal da Parte do teclado (Patch Select) e as profundidades dessa Parte:
- **Bender-1:** Up depth 0-12 semitons, Down depth (raw-48) — agora a alavanca/pitch wheel usa esses valores (padrao +-2 sem .syx).
- **Modulation-1:** vira vibrato (ate 100 cents x Value/127) quando a funcao e LFO Pitch ou Pitch e o destino nao e Off. **TVF/TVA/LFO TVF/LFO TVA nao foram modelados** (a roda nao faz nada nesses casos).
Valores conferidos contra o d70_orig.syx (ex.: "D Piano+ 1": bend +2/-2, Mod = LFO Pitch, Both, 70). Rhythm/Off como Parte do teclado cai na Part 1. Destinos Lower/Upper/Both do bender/mod (v1.3): cada camada sabe se e Lower (Secoes 1-2) ou Upper (3-4) e so responde ao Bender/Mod se o destino da Performance a inclui; preset avulso responde sempre.

### Mod Wheel em TVF/TVA (v1.1)
Alem de LFO Pitch/Pitch (vibrato), a Mod Wheel agora responde as funcoes da Performance: **TVF** (abre o filtro ate +3 oitavas), **TVA** (+50% de volume), **LFO TVF** (wah, +-1,5 oitava) e **LFO TVA** (tremolo ate -50%), tudo escalado pelo Value da Performance (LFO de 5,5 Hz). As formas/quantidades sao aproximadas, nao medidas no hardware.

## Solo Legato (v1.2)
Com Key Assign Solo + Solo Legato ligado (Table 51), tocar uma tecla enquanto outra esta segurada **nao retrigera** a nota: a mesma voz so muda de tom (com portamento ligado, desliza ate o novo tom). Soltar a tecla mais recente volta para a anterior ainda segurada; soltar a ultima solta a voz. Sem Legato, o comportamento Solo normal (corta e retrigera) continua. Limites: a troca de tom acontece no inicio do bloco de audio (nao no sample exato); e, em Layer com as duas metades em Solo sobrepostas e Legato diferente entre elas, a metade nao-legato pode perder a nota nova.

## Verificacao de compilacao (v1.2.1)
Todos os .cpp (SF2Voice, SF2Sound, SysexBank, PluginProcessor, PluginEditor, com os headers D70Keyboard/D70Bender/SysexPatchParser) passam em `g++ -std=c++17 -fsyntax-only` contra os modulos do JUCE 8.0.4 (checagem de sintaxe e tipos; **nao** foi feito link nem teste de audio/GUI). Isso pegou 2 erros reais (`jlimit` com `uint8`) que ja foram corrigidos.

## Correcao critica de audio + testes headless (v1.2.2)
Rodando o motor de voz sem interface (JUCE core/audio_basics + SF2Voice/SF2Sound, em `Tests/`), a saida saia **NaN**: o filtro passa-baixa (Chamberlin) ficava instavel com o corte perto de fs/2 (fader Cutoff no maximo = padrao). Trocado por um SVF TPT estavel em qualquer frequencia. Depois da correcao: notas soam (RMS ~0,3), a velocity escala o volume (0,2/0,5/1,0 -> 0,07/0,18/0,36), Legato retune sobe 1 oitava (~2x de frequencia) e o Bender +2 semitons da ~1,12x. Nao testado: GUI, link do VST3, sysex->Patch ponta a ponta.

## Teste ponta a ponta do .syx (v1.2.3)
`Tests/test_syx_patches.cpp` le `d70_orig.syx` (147 mensagens DT1) e o `D70 Tones.sf2`: 128 Tones, 128 Patches e 64 Performances decodificados; os 128 Tones achados no SoundFont (media/numero -> preset); os 128 Patches tocam uma nota C4 com todas as camadas resolviveis, saida finita e nao silenciosa em todos. Nomes conferem ("GrandPf Sw", "Grandioso", "Rhodes 1"; Perf "D Piano+ 1", bend 2/2). Ainda nao testado: GUI e link do VST3.

## Se a geracao do CMake falhar (v1.3.1)
O CMakeLists.txt agora aceita `-DJUCE_PATH=<pasta do JUCE 8.0.4>` para nao depender do download (git/internet/proxy) durante a geracao; `CMakePresets.json` baixou para version 3 (CMake 3.21+). Para achar a causa, abra o log completo (Visual Studio: Saida > "CMake"; linha de comando: `cmake -B build -G "Visual Studio 17 2022" -A x64`) e procure a primeira linha "CMake Error". Causas comuns: sem git no PATH, sem acesso ao github.com, pasta `build` antiga/corrompida (apague e gere de novo), caminho do projeto muito longo ou com acentos.

## .syx embutido (v1.4)
O banco de fabrica `d70_orig.syx` (128 Tones, 128 Patches, 64 Performances) agora vem **dentro do plugin** (`Source/EmbeddedSyx.h`, inline, gerado do arquivo em `Assets/Syx/`): os botoes Tones/Patches/Perfs ja ficam ativos ao abrir, e basta carregar o `.sf2` (ou deixa-lo na pasta de instalacao). O botao "Outro .syx" continua disponivel para trocar por um banco seu.

## Visor LCD 40x2 (v1.5)
Com base nos textos do firmware v1.19 (enviados pelo usuario; so referencia de interface, nenhum codigo foi copiado — lista em `Docs/D70_LCD_texts.txt`), o visor virou uma grade de **40 colunas x 2 linhas** (`Source/D70Lcd.h`), como o D-70 real:
- Linha 1: nome do Tone/Patch/Performance atual ("Pc ..." quando vem do .syx).
- Linha 2: valores da Tone Palette (`Cut/Res/Atk/Rel`, 0-127); ao mexer em qualquer fader (mouse, MIDI CC ou automacao) mostra por ~1,8 s `Nome [####------] valor`; "Hold" aparece quando o pedal esta ligado.
- Tela de abertura de 2,5 s.
Estrutura do firmware que serve de guia para proximas telas: F1 Performance, F2 Patch, F3 Tone, F4 Rhythm Setup, F5 System Setup, 29 paginas de edicao ("1.KB PRM" ... "29.Tx CH Name"), efeitos (Chorus 1/2, FB-Chorus, Flanger, Short Delay, Pre/Post Reverb, Room 1-3, Hall 1-2, Gate Reverb, Delay, Cross Delay).

### v1.5.1 – correcao do visor em branco
O visor 40x2 desenhava um caractere por vez em caixas de ~5 px; agora cada linha e desenhada inteira com fonte monoespacada dimensionada para caber nas 40 colunas (testado renderizando o desenho com o JUCE graphics aqui). A tela de abertura mostra "v1.5.1" no canto: se o visor continuar em branco e essa etiqueta nao aparecer, o executavel em uso nao e esta versao.

### v1.5.2 – visor desenhado no paint() do editor
O visor deixou de ser um Component filho: as 2 linhas sao desenhadas em `D70Editor::paint()` (mesmo caminho do fundo verde e dos rotulos, que aparecem), com `repaint` da area do LCD a cada mudanca (timer de 20 Hz). Inicia com "Iniciando..." e uma etiqueta fixa "v1.5.2" no canto do visor, que aparece mesmo sem nenhum texto — serve para conferir qual build esta rodando.
