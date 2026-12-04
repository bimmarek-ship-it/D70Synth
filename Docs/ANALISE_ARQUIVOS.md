# Analise dos arquivos recebidos

## d70_orig.syx (38.846 bytes)
- 147 mensagens SysEx Roland: F0 41 <dev=10> <modelo=39> <cmd=12 DT1> <endereco 3 bytes> <dados> <checksum> F7
- 144 mensagens de 266 bytes (256 bytes de dados), 1 de 252, 1 de 112, 1 de 178.
- Checksum Roland verificado: 147/147 corretos.
- Enderecos: bloco 00 25 0F .. 00 4B 0F ..., bloco 00 10 29 .. 00 24 29 e 00 00 00 (parametros de sistema).
- E um bulk dump completo do D-70 (patches/tones/ajustes). Mapa de parametros: pendente (precisa do MIDI implementation do D-70).

## D70_Tones.rar / D70_Waveforms.rar
- RAR5, compressao metodo 3, cada um contem um unico .sf2 (SoundFont) de ~41,2 MB.
- Nao foi possivel extrair no ambiente (sem unrar/7z e sem rede). Extrair no Windows e enviar os .sf2.
- Como sao SF2, o motor de som pode ser um player SoundFont (amostras PCM + zonas + envelopes) em vez de ler PCM cru.

## D70 Tones.sf2 (reconstruido a partir de D70_Tones.z01/z02/z03/.zip)
- Arquivo completo e integro (CRC conferido): 41.258.396 bytes, RIFF/SoundFont 2.
- 119 presets (tones) + terminal, em 3 bancos: I1 (bank 1), I2 (bank 2), I3 (bank 3 - bateria/percussao).
  Ex.: I1 05 E.PIANO 1, I1 25 AC.BASS, I3 01 SNAREDRUM1, I2 04 SYN.VOX 2, I1 27 STRINGS 1, etc.
- 489 amostras PCM 16-bit, 44.100 Hz, cada tone com varias amostras por faixa de velocidade/tecla
  (ex.: "A.PIANO 1_001".."_00N").
- Isso cobre o conteudo sonoro (PCM) do D-70. Falta ainda o D70 Waveforms.sf2 (se for um banco
  separado de waveforms curtas tipo PCM "waves" usadas na sintese LA, complementar aos Tones).
- Plano: o motor de audio vai carregar este .sf2 (parser RIFF proprio, sem libs externas) e tocar
  as amostras com interpolacao, envelopes e os zoneamentos (keyrange/velrange) do bloco pdta.
