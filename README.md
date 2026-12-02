# Material de estudos - Sistemas Multimídia (CMP1103)

Material de revisão para a P2.

- `1_TEORIA.md`: som e áudio digital (amostragem, PCM, compressão), streaming, UDP e RTP, latência, jitter, buffering, perda de pacotes e pipelines do GStreamer. No final tem perguntas prováveis com respostas.
- `2_PRATICA.md`: como montar uma aplicação em C com GStreamer, onde fica cada parte do código das aulas e receitas de adaptação (Opus, vídeo H.264 por RTP, áudio e vídeo juntos, medidor de nível, gravação com tee).
- `exemplos/`: programas em C testados com GStreamer 1.24.

Compilar qualquer exemplo:

```bash
gcc arquivo.c -o programa $(pkg-config --cflags --libs gstreamer-1.0)
```
