# P2 Sistemas Multimídia: guia da parte prática (C + GStreamer)

Na prova você só poderá consultar os repositórios GitHub com o código das aulas. Então a estratégia é: **saber onde está cada coisa no código que vocês já têm** e **saber o que mudar** para cada pedido. Este guia é para estudar agora; ele não pode ser consultado na prova.

Repositórios com o código das aulas (organização Sistemas-Multimidia), em ordem de evolução:

- `atividade-pipeline-gstreamer`: primeira pipeline em C (`uridecodebin`, `videoconvert`, `videobalance`, `autovideosink`, com `pad-added`).
- `atividade-mpeg4-pcm-gstreamer`: `pipeline_atividade2_a.c` e `_b.c`, com dois ramos (vídeo e áudio PCM com `capsfilter`).
- `atividade-gstreamer-processing`: sketch `Parte_V.pde` (microfone, forma de onda, intensidade).
- `atividade-streaming-audio-gstreamer`: `transmissor.c` e `receptor.c` (áudio L16 RTP/UDP, jitterbuffer, `[LOSS]`, `[DROP]`, `[STATS]`).
- `atividade-streaming-entre-dispositivos`: o mesmo código, usado entre duas máquinas.
- `atividade-final-analise-gstreamer`: `pipelines.c`, `servidor.c` e `cliente.c` (vídeo H.264 MPEG-TS/UDP com interface GTK 3).
- `conan0028/cmp1103-aed-edustream`: o AED (C++, SRT/RTSP, MediaMTX).

Confirme hoje que você consegue abrir esses repositórios no navegador logado na sua conta.

---

## 0. Checklist do ambiente (faça antes da prova)

Já verifiquei na sua máquina:

- GStreamer 1.24.2 instalado, `gcc`, `g++` e `pkg-config` ok.
- Todos os plugins usados abaixo existem: x264enc, avdec_h264, rtph264pay/depay, opusenc/dec, rtpopuspay/depay, rtpL16pay, rtpjitterbuffer, wavenc, level, tee, volume, mpegtsmux, tsdemux, fpsdisplaysink.
- GitHub CLI logado na conta **EliasGsN**; git configurado com nome e e-mail.
- **Processing 4.5.8** instalado em `~/processing-4.5.8` (menu de aplicativos: "Processing 4.5.8", ou `~/processing-4.5.8/Processing/bin/Processing`). Biblioteca **Sound 2.4.0** instalada em `~/sketchbook/libraries/sound`. O sketch `Parte_V.pde` do seu grupo (`AudioIn`, `Waveform`, `Amplitude`) foi copiado para `~/sketchbook/Parte_V`, compilou e rodou sem erro.

- **VS Code** 1.146 com as extensões C/C++ e CMake, nenhuma de IA. Mas o VS Code traz IA embutida (chat e sugestões do Copilot): **antes da prova**, em Configurações (Ctrl+,), procure `chat.disableAIFeatures` e marque. A prova proíbe assistentes de IA na IDE.

Testes rápidos para rodar no terminal:

```bash
gst-launch-1.0 videotestsrc ! videoconvert ! autovideosink
```

```bash
gst-launch-1.0 audiotestsrc ! audioconvert ! autoaudiosink
```

Compilar qualquer programa C com GStreamer:

```bash
gcc programa.c -o programa $(pkg-config --cflags --libs gstreamer-1.0)
```

Com GTK (servidor/cliente gráficos):

```bash
gcc servidor.c pipelines.c -o servidor $(pkg-config --cflags --libs gtk+-3.0 gstreamer-1.0)
```

Para C++ é igual, trocando `gcc` por `g++` e `.c` por `.cpp`.

---

## 1. Os 6 passos de todo programa GStreamer

Veja `exemplos/modelo_minimo.c` (testado, compila e roda). Todo programa da disciplina segue isso:

```c
gst_init (&argc, &argv);                                         // 1. inicia

GstElement *fonte = gst_element_factory_make ("audiotestsrc", "fonte");   // 2. cria
GstElement *conv  = gst_element_factory_make ("audioconvert", "conv");
GstElement *saida = gst_element_factory_make ("autoaudiosink", "saida");
GstElement *pipeline = gst_pipeline_new ("minha-pipeline");
if (!pipeline || !fonte || !conv || !saida) { g_printerr ("faltou elemento\n"); return -1; }

g_object_set (fonte, "freq", 880.0, "is-live", TRUE, NULL);      // 3. propriedades

gst_bin_add_many (GST_BIN (pipeline), fonte, conv, saida, NULL);  // 4. adiciona
if (!gst_element_link_many (fonte, conv, saida, NULL)) { ... }     //    e liga

gst_element_set_state (pipeline, GST_STATE_PLAYING);             // 5. roda e espera
GstBus *bus = gst_element_get_bus (pipeline);
GstMessage *msg = gst_bus_timed_pop_filtered (bus, GST_CLOCK_TIME_NONE,
    GST_MESSAGE_ERROR | GST_MESSAGE_EOS);

gst_message_unref (msg);                                          // 6. libera
gst_object_unref (bus);
gst_element_set_state (pipeline, GST_STATE_NULL);
gst_object_unref (pipeline);
```

Correspondência com o gst-launch:

```
gst-launch-1.0                C
                              
elemento                      gst_element_factory_make ("elemento", "nome")
prop=valor                    g_object_set (elem, "prop", valor, NULL)
prop=enum (ex.: pattern=ball) gst_util_set_object_arg (G_OBJECT (elem), "pattern", "ball")
!                             gst_element_link / gst_element_link_many
video/x-raw,width=640         capsfilter + gst_caps_new_simple ou gst_caps_from_string
name=t ... t.                 tee + request pads (gst_element_link pega um automaticamente)
```

**Cuidado com os tipos no `g_object_set`** (erro clássico que trava ou quebra o programa): `freq` é double (`440.0`, não `440`), `port`/`latency`/`bitrate` são inteiros, `is-live`/`sync` são booleanos (`TRUE`/`FALSE`), strings entre aspas, e a lista **sempre termina com `NULL`**. Para descobrir o tipo: `gst-inspect-1.0 elemento`.

### Dois jeitos de esperar o fim

- **Bloqueante** (`gst_bus_timed_pop_filtered`): simples, usado no `main.c` e nas atividades 2a/2b. O programa fica parado esperando ERRO ou EOS.
- **Loop de eventos** (`GMainLoop` + `gst_bus_add_watch`): usado em `transmissor.c`/`receptor.c`. Permite timers (`g_timeout_add_seconds` para imprimir stats), tratar Ctrl+C (`g_unix_signal_add`) e GTK. Esqueleto:

```c
static gboolean bus_call (GstBus *bus, GstMessage *msg, gpointer user_data) {
  switch (GST_MESSAGE_TYPE (msg)) {
    case GST_MESSAGE_ERROR: /* parse, imprime, g_main_loop_quit (loop) */ break;
    case GST_MESSAGE_EOS:   g_main_loop_quit (loop); break;
    default: break;
  }
  return TRUE;   // TRUE = continua recebendo mensagens
}
...
loop = g_main_loop_new (NULL, FALSE);
gst_bus_add_watch (bus, bus_call, &dados);
gst_element_set_state (pipeline, GST_STATE_PLAYING);
g_main_loop_run (loop);          // fica aqui até alguém chamar g_main_loop_quit
```

---

## 2. Lendo o código de vocês (o que está em cada parte)

### 2.1 `transmissor.c` (áudio RTP)

```
fonte -> audioconvert -> audioresample -> capsfilter(S16BE/44100/2) -> rtpL16pay(pt=96) -> udpsink(host:porta)
```

- `streaming_config.h`: constantes `DEFAULT_HOST`, `DEFAULT_PORT` (5000), `AUDIO_RATE` (44100), `AUDIO_CHANNELS` (2), `RTP_PAYLOAD_TYPE` (96). **Mudou aqui, muda nos dois lados.**
- Argumentos: `./transmissor [host] [porta] [test|mic|arquivo]`.
- Escolha da fonte: `test` = `audiotestsrc is-live=TRUE freq=440`; `mic` = `autoaudiosrc`; qualquer outra coisa = `uridecodebin` com `pad-added` (ligação dinâmica) e `no-more-pads` (avisa se não tem áudio).
- `create_video_preview_branch`: se o arquivo tiver vídeo, cria um ramo local `queue -> videoconvert -> videobalance(saturation=0) -> autovideosink` (vídeo em preto e branco, herdado da atividade anterior). Note o `gst_element_sync_state_with_parent`: obrigatório quando se adiciona elemento com a pipeline já rodando.
- `bus_call`: trata ERROR, WARNING, EOS e STATE_CHANGED (ao chegar em PLAYING imprime os caps RTP do payloader).

### 2.2 `receptor.c` (áudio RTP com diagnóstico)

```
udpsrc(porta, caps RTP) -> rtpjitterbuffer(latency) -> rtpL16depay -> queue -> audioconvert -> audioresample -> autoaudiosink
```

- Argumentos: `./receptor [porta] [latencia_ms]`.
- Caps do `udpsrc` montados com `gst_caps_new_simple ("application/x-rtp", "media", ..., "clock-rate", ..., "encoding-name", "L16", ...)`.
- `rtpjitterbuffer`: `latency`, `do-lost`, `post-drop-messages`, `drop-messages-interval`.
- `lost_event_probe`: **pad probe** no sink pad do depayloader que pega o evento `GstRTPPacketLost` e imprime `[LOSS]`.
- `bus_call` caso `GST_MESSAGE_ELEMENT`: trata `drop-msg` (`[DROP]`) e `GstUDPSrcTimeout` (sem pacotes há 3 s).
- `print_jitterbuffer_stats`: lê `g_object_get (jb, "stats", &stats, NULL)` a cada 2 s (`[STATS]`).
- `first_packet_probe`: probe de buffer no `udpsrc` para saber quando o primeiro pacote chegou.
- `report_pipeline_latency`: `gst_query_new_latency` para mostrar a latência total.

### 2.3 `pipelines.c` (vídeo H.264 MPEG-TS/UDP)

```
TX: videotestsrc/autovideosrc -> videoconvert -> videoscale -> videorate -> capsfilter(WxH@FPS)
    -> x264enc(tune=zerolatency, key-int-max=FPS, bitrate, speed-preset) -> h264parse(config-interval=-1)
    -> mpegtsmux(alignment=7) -> udpsink(sync=false)
RX: udpsrc(caps video/mpegts) -> tsdemux -> h264parse -> avdec_h264 -> videoconvert -> queue -> sink
```

O `tsdemux` tem pad dinâmico (`tsdemux_pad_added`), igual ao `uridecodebin`.

### 2.4 `main.c` (player de arquivo com dois ramos)

```
uridecodebin --(pad video/x-raw)--> queue -> videoconvert -> videobalance -> autovideosink
             --(pad audio/x-raw)--> queue -> audioconvert -> audioresample -> capsfilter(PCM A ou B) -> audioconvert -> autoaudiosink
```

É a referência para `pad-added` com dois ramos e para mudar o formato PCM.

---

## 3. Receitas: as adaptações mais prováveis

A prova fala em "adaptação e integração de funcionalidades trabalhadas nas aulas". As combinações mais naturais são as abaixo. Treine pelo menos as receitas 1, 2, 4, 6 e 7.

**Método para qualquer pedido**: (1) monte a pipeline no `gst-launch-1.0` e veja funcionar; (2) só então traduza para C elemento por elemento; (3) compile e teste com receptor e transmissor em dois terminais (**receptor primeiro**).

### Receita 1: mudar formato do PCM (taxa, canais)

Ex.: "transmita em 8 kHz mono" (qualidade de telefone). Mude em `streaming_config.h`:

```c
#define AUDIO_RATE          8000
#define AUDIO_CHANNELS      1
```

Como o transmissor e o receptor usam as mesmas constantes, os dois lados mudam juntos. Recompile os dois. Teste no terminal:

```bash
gst-launch-1.0 udpsrc port=5000 caps="application/x-rtp,media=audio,clock-rate=8000,encoding-name=L16,encoding-params=1,channels=1,payload=96" ! rtpjitterbuffer latency=200 ! rtpL16depay ! audioconvert ! autoaudiosink
```

```bash
gst-launch-1.0 audiotestsrc is-live=true ! audioconvert ! audioresample ! audio/x-raw,format=S16BE,rate=8000,channels=1 ! rtpL16pay pt=96 ! udpsink host=127.0.0.1 port=5000
```

Explicação para escrever: taxa cai de 1411 para 128 kbps (8000 × 16 × 1); some tudo acima de 4 kHz (Nyquist).

### Receita 2: trocar PCM por áudio comprimido (Opus)

Ex.: "reduza a banda usando compressão". Testado na sua máquina.

Transmissor: trocar `capsfilter + rtpL16pay` por `opusenc + rtpopuspay`.

```c
GstElement *encoder = gst_element_factory_make ("opusenc", "encoder");
data.payloader      = gst_element_factory_make ("rtpopuspay", "rtp_payloader");
g_object_set (encoder, "bitrate", 64000, NULL);        // bits/s
g_object_set (data.payloader, "pt", 96, NULL);
...
gst_element_link_many (data.audio_convert, audio_resample, encoder,
                       data.payloader, udp_sink, NULL);
```

Receptor: caps e depay/decoder.

```c
rtp_caps = gst_caps_from_string ("application/x-rtp, media=audio, clock-rate=48000, "
                                 "encoding-name=OPUS, payload=96");
depayloader      = gst_element_factory_make ("rtpopusdepay", "rtp_depayloader");
GstElement *dec  = gst_element_factory_make ("opusdec", "decoder");
...
gst_element_link_many (udp_src, data.jitterbuffer, depayloader, dec, queue,
                       audio_convert, audio_resample, audio_sink, NULL);
```

Teste rápido no terminal:

```bash
gst-launch-1.0 udpsrc port=5000 caps="application/x-rtp,media=audio,clock-rate=48000,encoding-name=OPUS,payload=96" ! rtpjitterbuffer latency=200 ! rtpopusdepay ! opusdec ! audioconvert ! autoaudiosink
```

```bash
gst-launch-1.0 audiotestsrc is-live=true ! audioconvert ! audioresample ! opusenc bitrate=64000 ! rtpopuspay pt=96 ! udpsink host=127.0.0.1 port=5000
```

Explicação: Opus trabalha sempre a 48 kHz (clock-rate 48000), não precisa de capsfilter S16BE porque o encoder aceita o PCM e gera bitstream comprimido; 64 kbps contra 1411 kbps do L16 (~22:1). Custo: processamento e um pouco de atraso; perda de um pacote leva 20 ms de som, mas o Opus tem ocultação de perdas (PLC).

### Receita 3: transmitir vídeo por RTP (H.264) em vez de MPEG-TS

Testado na sua máquina.

```bash
gst-launch-1.0 udpsrc port=5002 caps="application/x-rtp,media=video,clock-rate=90000,encoding-name=H264,payload=96" ! rtpjitterbuffer latency=200 ! rtph264depay ! h264parse ! avdec_h264 ! videoconvert ! autovideosink
```

```bash
gst-launch-1.0 videotestsrc is-live=true pattern=ball ! videoconvert ! video/x-raw,format=I420,width=640,height=360,framerate=25/1 ! x264enc tune=zerolatency speed-preset=ultrafast bitrate=500 key-int-max=25 ! rtph264pay config-interval=-1 pt=96 ! udpsink host=127.0.0.1 port=5002
```

Pontos: vídeo RTP usa `clock-rate=90000`; `format=I420` no capsfilter evita o x264 escolher um formato 4:4:4 que muitos decodificadores não aceitam (sem isso, o teste negociou Y444_10LE); `config-interval=-1` manda SPS/PPS em todo quadro-chave.

### Receita 4: áudio + vídeo juntos por RTP

Já pronto e testado: `exemplos/transmissor_av.c` e `exemplos/receptor_av.c`. Uma pipeline com **dois ramos independentes**, cada um com seu `udpsink`/`udpsrc` numa **porta diferente** (5000 áudio, 5002 vídeo) e seu próprio `rtpjitterbuffer`. O receptor imprime stats dos dois.

```bash
./receptor_av 5000 5002 200
```

```bash
./transmissor_av 127.0.0.1 5000 5002
```

Para não decorar: é o `transmissor.c` com um segundo `gst_element_link_many` para o vídeo (copiado do `pipelines.c`), trocando `mpegtsmux` por `rtph264pay`.

### Receita 5: transmitir de/para outra máquina

Já suportado: o transmissor recebe o IP como argumento. Passos: no receptor, `ip addr` para descobrir o IPv4; rodar `./receptor 5000 200`; no transmissor, `./transmissor 192.168.x.y 5000 test`. Se não chegar: firewall (`sudo ufw allow 5000/udp`), Wi-Fi com isolamento de clientes, portas diferentes.

### Receita 6: latência e diagnóstico (jitterbuffer)

Propriedades do `rtpjitterbuffer` que podem pedir:

```
Propriedade          |Tipo      |O que faz
                     |          |
latency              |guint ms  |tamanho do buffer (padrão 200)
do-lost              |gboolean  |gera evento GstRTPPacketLost
post-drop-messages   |gboolean  |mensagem drop-msg no bus
drop-on-latency      |gboolean  |descarta pacotes antigos se encher
stats                |leitura   |num-pushed, num-lost, num-late, num-duplicates, avg-jitter
```

Mudar a latência com o programa rodando (ex.: tecla ou timer):

```c
g_object_set (data->jitterbuffer, "latency", 500, NULL);
```

Calcular porcentagem de perda a partir das stats (bom para "imprima a taxa de perda"):

```c
gdouble perda = (num_pushed + num_lost) ? 100.0 * num_lost / (num_pushed + num_lost) : 0.0;
g_print ("[STATS] perda=%.1f%%\n", perda);
```

Simular rede ruim (Linux):

```bash
sudo tc qdisc add dev lo root netem delay 50ms 40ms loss 10%
```

```bash
sudo tc qdisc del dev lo root
```

### Receita 7: medir o nível (intensidade) do áudio, como o sketch do Processing

O elemento `level` mede o volume e posta mensagens no bus. Testado. Coloque `level` no ramo de áudio (no receptor, depois do `audioconvert`):

```c
GstElement *level = gst_element_factory_make ("level", "level");
g_object_set (level, "interval", (guint64) 500 * GST_MSECOND, "post-messages", TRUE, NULL);
// ... audioconvert -> level -> audioresample -> autoaudiosink
```

No `bus_call`, dentro do `case GST_MESSAGE_ELEMENT`:

```c
const GstStructure *s = gst_message_get_structure (msg);
if (gst_structure_has_name (s, "level")) {
  const GValue *valor = gst_structure_get_value (s, "rms");
  GValueArray *rms = g_value_get_boxed (valor);
  gdouble db = g_value_get_double (g_value_array_get_nth (rms, 0));   // canal 0
  g_print ("[LEVEL] %.1f dB %s\n", db, db < -40.0 ? "(sem sinal)" : "");
}
```

O compilador vai dar aviso de "deprecated" no `GValueArray`; pode ignorar, funciona. O valor é em dBFS (0 = máximo, negativo abaixo). Uma senoide com volume 0.3 deu -13,5 dB.

### Receita 8: tocar e gravar ao mesmo tempo (tee)

```
... -> audioconvert -> tee -> queue -> audioconvert -> autoaudiosink
                           -> queue -> audioconvert -> wavenc -> filesink(location=gravado.wav)
```

```c
GstElement *tee = gst_element_factory_make ("tee", "tee");
GstElement *q1  = gst_element_factory_make ("queue", "q_play");
GstElement *q2  = gst_element_factory_make ("queue", "q_rec");
GstElement *enc = gst_element_factory_make ("wavenc", "wavenc");
GstElement *arq = gst_element_factory_make ("filesink", "arquivo");
g_object_set (arq, "location", "gravado.wav", NULL);
...
gst_element_link_many (..., audio_convert, tee, NULL);
gst_element_link_many (tee, q1, audio_resample, audio_sink, NULL);   // pede um pad do tee
gst_element_link_many (tee, q2, conv2, enc, arq, NULL);              // pede outro pad
```

**Pegadinha**: o `wavenc` só escreve o cabeçalho certo quando recebe EOS. Se fechar com Ctrl+C direto, o arquivo fica corrompido. No `on_sigint`, em vez de sair, mande EOS e deixe o `bus_call` sair quando o EOS chegar:

```c
static gboolean on_sigint (gpointer user_data) {
  CustomData *data = user_data;
  gst_element_send_event (data->pipeline, gst_event_new_eos ());
  return G_SOURCE_REMOVE;
}
```

Testado: gerou WAV válido. Sempre ponha um `queue` em cada saída do `tee`.

### Receita 9: efeitos e filtros

```
Elemento          |Propriedade (exemplo)          |Efeito
                  |                               |
volume            |volume=0.5 (double), mute=TRUE |ganho do áudio
audioecho         |delay=500000000, intensity=0.5 |eco
equalizer-3bands  |band0=-24.0 (graves)           |equalizador
videobalance      |saturation=0.0, brightness=0.2 |preto e branco, brilho
videoflip         |method=horizontal-flip         |espelhar
textoverlay       |text="Prova P2"                |texto no vídeo
clockoverlay      |                               |relógio no vídeo
fpsdisplaysink    |text-overlay=TRUE              |mostra FPS
```

É só criar e encaixar no `gst_element_link_many` no lugar certo (efeitos de vídeo entre dois `videoconvert` se reclamar de formato).

### Receita 10: fonte de arquivo

O `transmissor.c` já aceita arquivo (`./transmissor 127.0.0.1 5000 /caminho/video.mp4`). Se pedirem só arquivo de áudio local, `filesrc location=x.wav ! wavparse ! audioconvert ! ...` ou `uridecodebin uri=file:///...` com `pad-added`. A URI precisa ser absoluta: `gst_filename_to_uri (caminho, NULL)`.

### Receita 11: controlar a aplicação pelo teclado sem parar a mídia

Pedido típico: "o usuário deve poder mudar o volume / a latência / o padrão / a taxa durante a execução". Pronto e testado em `exemplos/receptor_teclado.c` (receptor L16 compatível com o `transmissor.c` da aula, com `+`, `-`, `m`, `l 500`, `s`, `q`).

O truque é ler o teclado **dentro do GMainLoop**, sem `scanf` (que travaria o loop):

```c
static gboolean ler_teclado (GIOChannel *canal, GIOCondition cond, gpointer user_data) {
  Dados *d = user_data;
  gchar *linha = NULL;
  if (g_io_channel_read_line (canal, &linha, NULL, NULL, NULL) != G_IO_STATUS_NORMAL) {
    g_main_loop_quit (d->loop);
    return G_SOURCE_REMOVE;
  }
  g_strstrip (linha);
  if (g_strcmp0 (linha, "m") == 0) { /* g_object_set (...) */ }
  else if (g_strcmp0 (linha, "q") == 0) g_main_loop_quit (d->loop);
  g_free (linha);
  return G_SOURCE_CONTINUE;
}
...
GIOChannel *teclado = g_io_channel_unix_new (0);          /* 0 = stdin */
g_io_add_watch (teclado, G_IO_IN | G_IO_HUP, ler_teclado, &d);
```

Para mudar algo com a pipeline rodando é só `g_object_set` no elemento (guarde o ponteiro dele na struct). Propriedades que testei e que mudam em PLAYING:

```
Elemento         |Propriedade        |Exemplo
                 |                   |
volume           |volume, mute       |g_object_set (vol, "volume", 1.5, NULL)
rtpjitterbuffer  |latency            |g_object_set (jb, "latency", 500, NULL)
x264enc          |bitrate (kbit/s)   |g_object_set (enc, "bitrate", 1000, NULL)
videotestsrc     |pattern            |gst_util_set_object_arg (G_OBJECT (src), "pattern", "smpte")
videobalance     |saturation         |g_object_set (bal, "saturation", 0.0, NULL)
textoverlay      |text               |g_object_set (txt, "text", "oi", NULL)
identity         |drop-probability   |g_object_set (id, "drop-probability", 0.1, NULL)
```

Para ler um valor atual (ex.: aumentar o volume em 0.1): `g_object_get (vol, "volume", &v, NULL);` com `gdouble v`. Use `CLAMP (v, 0.0, 2.0)` para limitar.

### Receita 12: texto sobre o vídeo e taxa medida (OSD)

Pronto e testado em `exemplos/receptor_video_osd.c`: receptor H.264/RTP com `textoverlay` antes do sink, atualizado a cada 1 s com pacotes/s, kbit/s, perdas (%) e jitter.

- **Texto no vídeo**: `... ! videoconvert ! textoverlay ! autovideosink` e `g_object_set (overlay, "text", texto, NULL)` dentro de um `g_timeout_add_seconds`. Posição: `valignment=top`, `halignment=left`.
- **Medir a taxa real**: um **pad probe** de buffer conta os bytes que passam por um pad. Em 1 s, `bytes × 8 / 1000` = kbit/s.

```c
static GstPadProbeReturn contar (GstPad *pad, GstPadProbeInfo *info, gpointer user_data) {
  Dados *d = user_data;
  d->bytes += gst_buffer_get_size (GST_PAD_PROBE_INFO_BUFFER (info));
  d->pacotes++;
  return GST_PAD_PROBE_OK;
}
...
GstPad *pad = gst_element_get_static_pad (udpsrc, "src");   /* no transmissor: src do payloader */
gst_pad_add_probe (pad, GST_PAD_PROBE_TYPE_BUFFER, contar, &d, NULL);
gst_object_unref (pad);
```

No timer, depois de imprimir, zere `d->bytes` e `d->pacotes`. Para relógio no vídeo do transmissor: `clockoverlay` depois do `videoconvert`.

### Receita 13: simular perda de pacotes sem sudo

Se no laboratório não houver `sudo` para o `tc netem`, coloque um `identity` antes do `udpsink` do transmissor:

```bash
... ! rtph264pay config-interval=-1 pt=96 ! identity drop-probability=0.05 ! udpsink host=127.0.0.1 port=5002
```

Em C: `identity` criado com `gst_element_factory_make` e `g_object_set (id, "drop-probability", 0.05, NULL)` (é double). Cada pacote tem 5% de chance de ser jogado fora. Testei com o `receptor_video_osd`: apareceram perdas de 2 a 3% no `num-lost` (o jitterbuffer só conta a perda quando o prazo daquele pacote vence, então o número fica um pouco abaixo e vai subindo). Também existe `identity drop-buffer-flags` e `sleep-time` (atraso), mas o `drop-probability` basta.

### Receita 14: gravar o que chega sem recodificar

Gravar o **fluxo comprimido** como chegou (sem decodificar e codificar de novo) economiza CPU e não perde qualidade. Divida depois do depayloader:

Opus em Ogg (testado):

```bash
gst-launch-1.0 -e udpsrc port=5000 caps="application/x-rtp,media=audio,clock-rate=48000,encoding-name=OPUS,payload=96" ! rtpjitterbuffer latency=200 ! rtpopusdepay ! opusparse ! tee name=t t. ! queue ! opusdec ! audioconvert ! autoaudiosink t. ! queue ! oggmux ! filesink location=gravacao.ogg
```

**Pegadinha testada:** sem o `opusparse` depois do `rtpopusdepay`, o `oggmux` grava só o cabeçalho (o arquivo ficou com 281 bytes e não abria). Com ele, o arquivo abriu com a duração certa.

H.264 recebido em MKV (testado): `rtph264depay ! h264parse ! tee ...  t. ! queue ! matroskamux ! filesink location=video.mkv`. O MKV é mais tolerante que o MP4 se o programa fechar de repente; o MP4 (`mp4mux`) só fica válido se receber EOS.

Em C, como na receita 8: Ctrl+C manda `gst_event_new_eos ()` e o programa só sai quando o EOS chegar no bus. Para "gravar por N segundos": `g_timeout_add_seconds (N, mandar_eos, &d)`.

### Receita 15: ligação dinâmica (pad-added) para qualquer demux ou decodebin

Sempre que a fonte for `uridecodebin`, `decodebin`, `tsdemux` ou `qtdemux`, o pad de saída só existe depois que o arquivo é aberto. Molde (o mesmo do `main.c` e do `pipelines.c`):

```c
static void pad_added_handler (GstElement *src, GstPad *novo_pad, gpointer user_data) {
  GstElement *destino = GST_ELEMENT (user_data);            /* ex.: o videoconvert */
  GstPad *sink_pad = gst_element_get_static_pad (destino, "sink");
  GstCaps *caps = gst_pad_get_current_caps (novo_pad);
  if (!caps) caps = gst_pad_query_caps (novo_pad, NULL);
  const gchar *tipo = gst_structure_get_name (gst_caps_get_structure (caps, 0));

  if (g_str_has_prefix (tipo, "video/x-raw") && !gst_pad_is_linked (sink_pad)) {
    if (GST_PAD_LINK_FAILED (gst_pad_link (novo_pad, sink_pad)))
      g_printerr ("Falha ao ligar %s\n", tipo);
  }
  gst_caps_unref (caps);
  gst_object_unref (sink_pad);
}
...
gst_element_link_many (conv, filtro, sink, NULL);           /* liga o resto normalmente */
g_signal_connect (fonte, "pad-added", G_CALLBACK (pad_added_handler), conv);
```

Tipos que aparecem: `video/x-raw` e `audio/x-raw` (depois do `uridecodebin`, já decodificado), `video/x-h264` e `audio/mpeg` (depois de um demux, ainda comprimido).

### Receita 16: interface gráfica (GTK 3)

Se pedirem janela com botões, consulte `servidor.c`/`cliente.c` da atividade final. A ideia em 4 passos: `gtk_init`; criar janela, `GtkBox`, `GtkEntry`/`GtkSpinButton` e `GtkButton`; `g_signal_connect (botao, "clicked", G_CALLBACK (iniciar), &dados)`; na função `iniciar` ler os campos (`gtk_entry_get_text`, `gtk_spin_button_get_value_as_int`), montar a pipeline e dar PLAYING; no botão parar, `GST_STATE_NULL` e `gst_object_unref`. O `gtk_main ()` faz o papel do `g_main_loop_run`, então o `gst_bus_add_watch` funciona igual. Compilar com `$(pkg-config --cflags --libs gtk+-3.0 gstreamer-1.0)` (GTK 3.24 instalado).

### Quando o enunciado pedir..., use...

```
Pedido                                   |Elemento/recurso
                                         |
mudar taxa, canais, formato do áudio     |audioconvert + audioresample + capsfilter
mudar resolução / FPS                    |videoscale / videorate + capsfilter
preto e branco, brilho, contraste        |videobalance
comprimir áudio / vídeo                  |opusenc / x264enc (e o pay/depay certo)
mandar pela rede                         |rtp...pay + udpsink / udpsrc + caps + rtpjitterbuffer
tocar e gravar ao mesmo tempo            |tee + queue em cada ramo + EOS no fim
medir volume                             |level (mensagem no bus)
mostrar estatísticas                     |g_object_get (jb, "stats") + g_timeout_add_seconds
medir taxa / contar pacotes              |pad probe de buffer
texto ou relógio no vídeo                |textoverlay / clockoverlay
controle durante a execução              |GIOChannel no stdin + g_object_set
simular perda                            |identity drop-probability ou tc netem
mostrar FPS                              |fpsdisplaysink
```

---

## 4. Erros comuns e como resolver

| Sintoma | Causa provável |
|---|---|
| `Elemento 'x' não pôde ser criado` / `no element "x"` | Nome errado ou plugin não instalado. Confira com `gst-inspect-1.0 x`. |
| `Elementos não puderam ser ligados` / `not-negotiated` | Caps incompatíveis. Falta `audioconvert`/`videoconvert`/`audioresample` entre eles, ou capsfilter pedindo algo impossível. Rode com `GST_DEBUG=3`. |
| Receptor não toca nada e não dá erro | Iniciou o receptor depois, porta diferente, caps do udpsrc não batem com o transmissor (clock-rate, encoding-name, payload), ou regra `netem` esquecida. |
| `Address already in use` | Outro receptor aberto na mesma porta. Feche (`pkill receptor`) ou troque a porta. |
| Programa trava logo no `g_object_set` ou valor estranho | Tipo errado (int no lugar de double, faltou o `NULL` final). |
| Vídeo não aparece no receptor | Faltam quadros I / SPS-PPS: `key-int-max` e `config-interval=-1`. |
| Pad dinâmico não liga | Esqueceu `g_signal_connect (src, "pad-added", ...)` ou tentou ligar a fonte com `gst_element_link` antes do pad existir. |
| `undefined reference to gst_...` | Faltou `$(pkg-config --cflags --libs gstreamer-1.0)` no fim do `gcc`. |
| WAV gravado não abre | Saiu sem EOS (receita 8). |
| Arquivo .ogg com poucos bytes | Faltou `opusparse` depois do `rtpopusdepay` (receita 14). |
| Programa com `tee` trava no início | Falta `queue` em cada saída do `tee`. |
| `scanf`/`getchar` trava o vídeo | Leitura bloqueante fora do loop. Use `GIOChannel` (receita 11). |

Depuração rápida: `GST_DEBUG=3 ./programa` mostra avisos; `GST_DEBUG=4` mostra tudo. `gst-launch-1.0 -v` mostra caps negociados.

---

## 5. Entrega no GitHub (treine hoje)

Você já está logado no `gh` como EliasGsN. Na pasta da prova:

```bash
git init
```

```bash
git add transmissor.c receptor.c README.md CMakeLists.txt
```

```bash
git commit -m "P2: transmissor e receptor"
```

```bash
gh repo create p2-sistemas-multimidia --public --source=. --push
```

(ou crie o repositório pelo site e use `git remote add origin URL` + `git push -u origin main`). Se o professor pedir repositório privado, troque `--public` por `--private` e adicione ele como colaborador. Confira no navegador se os arquivos subiram. Faça commits durante a prova, não só no fim.

Coloque um `README.md` curto: o que o programa faz, a pipeline em texto, como compilar e como rodar.

---

## 6. Roteiro de estudo para hoje

1. Ler `1_TEORIA.md` inteiro (a parte escrita vem primeiro, sem consulta). Treinar as contas da seção 6.
2. Instalar o Processing e a biblioteca Sound.
3. Compilar e rodar `transmissor.c` e `receptor.c` do repositório (`cmake -S . -B build && cmake --build build`), receptor primeiro.
4. Fazer a receita 2 (Opus) sozinho, sem olhar, modificando uma cópia do `transmissor.c`/`receptor.c`.
5. Compilar e rodar `exemplos/transmissor_av.c` e `exemplos/receptor_av.c`, lendo os comentários.
6. Ler as receitas 7 e 8 e rodar `exemplos/nivel_e_gravacao.c`, que junta as duas (medidor de nível + gravação em WAV com tee, testado).
7. Rodar `exemplos/receptor_teclado.c` com o `transmissor` da aula e testar os comandos (receita 11).
8. Rodar `exemplos/receptor_video_osd.c` com o transmissor de vídeo da receita 3, com e sem `identity drop-probability=0.05` (receitas 12 e 13).
9. Na teoria, fazer as contas da seção 7 (pacotes, cabeçalho, timestamp e o exercício do jitter buffer) sem olhar a resposta.
