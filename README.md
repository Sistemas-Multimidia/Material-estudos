# Material de estudos - Sistemas Multimídia (CMP1103)

Material de revisão para a P2.

- `1_TEORIA.md`: som e áudio digital (amostragem, PCM, compressão), streaming, UDP e RTP, latência, jitter, buffering, perda de pacotes e pipelines do GStreamer. No final tem perguntas prováveis com respostas e contas resolvidas (pacotes, cabeçalhos, timestamp, jitter buffer na linha do tempo, ache o erro).
- `2_PRATICA.md`: como montar uma aplicação em C com GStreamer, onde fica cada parte do código das aulas e receitas de adaptação (Opus, vídeo H.264 por RTP, áudio e vídeo juntos, medidor de nível, gravação com tee, controle pelo teclado, texto no vídeo, perda simulada, gravação sem recodificar, pad-added, GTK).
- `exemplos/`: programas em C testados com GStreamer 1.24:
  - `modelo_minimo.c`: esqueleto básico (criar, ligar, tocar, liberar);
  - `transmissor_av.c` e `receptor_av.c`: áudio Opus e vídeo H.264 por RTP, com estatísticas do jitterbuffer;
  - `nivel_e_gravacao.c`: medidor de volume (`level`) e gravação em WAV com `tee`;
  - `receptor_teclado.c`: receptor de áudio L16 controlado pelo teclado (volume, mudo, latência);
  - `receptor_video_osd.c`: receptor de vídeo que escreve pacotes/s, kbit/s, perdas e jitter sobre a imagem.

Compilar qualquer exemplo:

```bash
gcc arquivo.c -o programa $(pkg-config --cflags --libs gstreamer-1.0)
```
