# P2 Sistemas Multimídia: guia de teoria (do zero)

Leia na ordem. Cada seção termina com "o que cair na prova". No fim há perguntas prováveis com respostas e contas resolvidas.

A ideia que amarra tudo: um som (ou imagem) do mundo real vira números (PCM), esses números são comprimidos (codec), cortados em pacotes (RTP), enviados pela rede (UDP), e do outro lado o receptor precisa remontar tudo na ordem e no tempo certo, apesar de a rede atrasar, embaralhar e perder pacotes (latência, jitter, perda). O GStreamer organiza cada uma dessas etapas como um elemento de um pipeline.

```
CAPTURA  ->  PCM  ->  CODIFICAÇÃO  ->  EMPACOTAMENTO RTP  ->  UDP  ->  REDE
                                                                        |
REPRODUÇÃO  <-  DECODIFICAÇÃO  <-  DESEMPACOTAMENTO  <-  JITTER BUFFER  <-  UDP
```

---

## 1. Som e áudio digital

### 1.1 O que é som

Som é uma **onda mecânica de pressão**. Algo vibra (corda, alto-falante, cordas vocais) e empurra as moléculas do ar, criando regiões de compressão e rarefação que se propagam. As moléculas não viajam, só a perturbação. No ar a cerca de 20 °C a velocidade é ~343 m/s. No vácuo não existe som.

Quatro propriedades da onda:

- **Frequência** (Hz, ciclos por segundo): define se o som é grave ou agudo (a "altura"). O ouvido humano escuta de **20 Hz a 20 kHz**. A nota Lá central tem 440 Hz (é o tom que o `audiotestsrc` gera por padrão).
- **Amplitude**: o tamanho da variação de pressão. Define o volume (intensidade). No digital, é o valor de cada amostra.
- **Forma de onda / timbre**: a mesma nota em instrumentos diferentes soa diferente porque, além da frequência fundamental, existem **harmônicos** (múltiplos inteiros da fundamental) com intensidades diferentes. Pelo teorema de **Fourier**, todo som periódico é uma soma de senoides. A FFT mostra esses picos.
- **Fase**: deslocamento da onda no tempo.

Comprimento de onda: **λ = v / f**. Para 440 Hz: 343 / 440 ≈ 0,78 m.

**Decibel (dB)** é escala logarítmica: `N = 20 · log10(A / Aref)`. Dobrar a amplitude soma ~6 dB; multiplicar por 10 soma 20 dB. Referências: 0 dB limiar da audição, conversa ~60 dB, show ~110 dB, dor ~120-130 dB. No áudio digital, **0 dBFS** é o maior valor representável (valores negativos são abaixo do máximo).

### 1.2 Do analógico ao digital: PCM

O microfone transforma pressão em tensão elétrica (sinal analógico, contínuo). Para o computador guardar isso, usamos **PCM (Pulse Code Modulation, modulação por código de pulso)**, que tem três passos:

1. **Amostragem**: medir a amplitude em instantes regulares (fs amostras por segundo). Discretiza o **tempo**.
2. **Quantização**: arredondar cada medida para um dos 2^b níveis possíveis. Discretiza a **amplitude**.
3. **Codificação**: escrever o nível como número binário (ex.: 0110).

Resultado: o som vira uma lista de números inteiros. PCM é áudio **sem compressão** (o "áudio cru"). No GStreamer, PCM aparece como `audio/x-raw`.

### 1.3 Amostragem e o teorema de Nyquist

**Teorema de Nyquist-Shannon**: para reconstruir um sinal, a taxa de amostragem tem que ser **maior que o dobro da maior frequência** do sinal: `fs > 2 · fmax`. A metade de fs (fs/2) é chamada de **frequência de Nyquist**, o limite máximo que dá para representar.

```
Aplicação           |fs        |Limite fs/2
                    |          |
Telefonia (G.711)   |8 kHz     |4 kHz (voz vai até ~3,4 kHz)
CD de áudio         |44,1 kHz  |22,05 kHz
Vídeo, DVD          |48 kHz    |24 kHz
Alta resolução      |96 kHz    |48 kHz
```

Por que o CD usa 44,1 kHz? Porque cobre os 20 kHz do ouvido (2 × 20 = 40 kHz) com folga para o filtro anti-aliasing.

**Aliasing**: se fs for insuficiente, a frequência alta "se disfarça" de uma frequência baixa que não existia. Fórmula: `f_aparente = |f - k · fs|` (k inteiro que deixa o resultado entre 0 e fs/2).
Exemplo da aula: tom de 7 kHz amostrado a 10 kHz aparece em |7 - 10| = **3 kHz**; amostrado a 8 kHz aparece em |7 - 8| = **1 kHz**.
Como evitar: **filtro passa-baixa (anti-aliasing)** antes de amostrar, cortando o que está acima de fs/2. Ao reduzir a taxa (reamostrar, como o `audioresample` faz), filtra antes de descartar amostras.

### 1.4 Quantização e relação sinal-ruído

Com **b bits** existem **2^b níveis**: 8 bits = 256 níveis, 16 bits = 65.536 níveis, 24 bits = 16,7 milhões.

O arredondamento gera o **erro (ruído) de quantização**: a diferença entre o valor real e o degrau escolhido. Soa como chiado.

Regra prática: **cada bit a mais dá ~6 dB a mais de SNR** (relação sinal-ruído).
Fórmula: `SNR ≈ 6,02 · b + 1,76 dB`.

```
Bits  |Níveis      |SNR       |Uso
      |            |          |
8     |256         |~50 dB    |telefonia (com companding)
16    |65.536      |~98 dB    |CD
24    |16.777.216  |~146 dB   |estúdio
```

**Companding** (compressão + expansão, leis μ e A do G.711): quantização não uniforme, com degraus menores para sons baixos. Permite voz boa com só 8 bits.

Amostragem afeta a **faixa de frequências** (agudos). Quantização afeta o **ruído / faixa dinâmica**. Não confunda.

### 1.5 Taxa de bits do PCM (cai conta na prova)

```
taxa (bits/s) = fs × bits por amostra × canais
```

```
Sistema          |fs        |Bits  |Canais  |Taxa
                 |          |      |        |
Telefonia        |8 kHz     |8     |1       |64 kbps
CD               |44,1 kHz  |16    |2       |1.411,2 kbps
Profissional     |48 kHz    |24    |2       |2.304 kbps
```

Exemplo CD: 44.100 × 16 × 2 = 1.411.200 bit/s. Em bytes: ÷ 8 = 176.400 B/s. Um minuto: 176.400 × 60 = 10.584.000 B ≈ **10,6 MB**.

O projeto de vocês tinha exatamente essa comparação: perfil A (44.100 Hz, S16LE, 2 canais) = 176.400 B/s; perfil B (8.000 Hz, S16LE, 1 canal) = 16.000 B/s. A tem 11,025 vezes a taxa de B.

**Formatos de amostra no GStreamer**: `S16LE` = inteiro com sinal (Signed), 16 bits, Little Endian. `S16BE` = Big Endian. O payload RTP **L16** exige S16BE porque a ordem de rede é big endian. Por isso o `transmissor.c` tem um capsfilter forçando `S16BE`.

**WAV** é um contêiner simples para PCM: cabeçalho de **44 bytes** (RIFF, WAVE, fmt, formato=1 PCM, canais, taxa, bytes por segundo, bits por amostra, data) seguido das amostras.

### 1.6 Compressão de áudio

Por que comprimir: 1.411 kbps é muito para a rede e para armazenar. MP3/AAC a 128 kbps reduz cerca de **11:1**.

Dois tipos:

- **Sem perdas (lossless)**: reconstrói exatamente o original. Explora redundância estatística (Huffman, LZW, codificação por diferença). Taxa baixa, ~2:1. Ex.: FLAC, ZIP.
- **Com perdas (lossy)**: joga fora informação, mas escolhe a que o ouvido não percebe. Taxas altas (10:1 ou mais). Ex.: MP3, AAC, Opus.

Fórmulas da aula de compressão: taxa de compressão `C = n / n0` (tamanho original / comprimido) e redundância relativa `R = 1 - 1/C`. Se C = 10, R = 0,9 (90% dos dados eram redundantes).

**Como funciona um codec perceptual (MP3, AAC)** (mesma receita do vídeo: transformar, quantizar, codificar):

1. **Transformada**: banco de filtros / MDCT leva o PCM do tempo para a frequência.
2. **Quantização guiada pelo modelo psicoacústico**: o modelo calcula o que o ouvido não percebe e quantiza essas partes com poucos bits (é aqui que se perde informação). Usa:
   - **limiar absoluto de audição** (sons muito fracos em certas frequências não são ouvidos);
   - **mascaramento em frequência** (um som forte esconde sons fracos de frequência próxima);
   - **mascaramento temporal** (um som forte esconde sons fracos logo antes e logo depois).
3. **Codificação entrópica** (Huffman): compressão sem perdas dos coeficientes.

Codecs que aparecem na disciplina:

- **MP3** = MPEG-1 Audio **Layer III**.
- **AAC** = nasceu no MPEG-2 (Parte 7), é o áudio padrão do MPEG-4 (Parte 3). Melhor que MP3 na mesma taxa.
- **Opus**: codec aberto feito para **tempo real** (VoIP, WebRTC). Baixo atraso (~20 ms por quadro), taxa de 6 a 510 kbps, trabalha a 48 kHz.
- **G.711**: PCM 8 kHz 8 bits com companding (telefonia), 64 kbps.

Trade-off da compressão: menos banda, porém mais **processamento** e mais **atraso** (o codificador precisa juntar um quadro de amostras antes de codificar) e o fluxo fica mais **sensível a perdas** (um pacote perdido leva junto mais "tempo de som").

**Codec ≠ contêiner**. Codec é o algoritmo que comprime (H.264, AAC, Opus). Contêiner é a "caixa" que guarda e sincroniza as trilhas (MP4, MKV, MPEG-TS, WAV). Um .mp4 normalmente tem vídeo H.264 + áudio AAC.

**O que cair na prova**: definição de PCM e seus 3 passos; Nyquist com conta; aliasing com conta; bits x SNR (6 dB por bit); taxa de bits com conta; diferença com/sem perdas; mascaramento; codec x contêiner.

---

## 2. Streaming multimídia: codificação, transmissão e recepção

### 2.1 O que é streaming

**Download**: só toca depois de baixar tudo. **Streaming**: toca **enquanto** recebe; os dados são consumidos à medida que chegam. O desafio é sempre o mesmo: entregar muito dado **com restrição de tempo**.

Três categorias (aula 17-18):

| Critério | Streaming armazenado | Streaming ao vivo | Tempo real interativo |
|---|---|---|---|
| Exemplo | Netflix, YouTube, Spotify | IPTV, lives, jogo de futebol | VoIP, videochamada |
| Conteúdo | Já existe gravado no servidor | Gerado na hora | Gerado na hora, nos dois sentidos |
| Atraso tolerado | Alguns segundos (buffer inicial) | Poucos segundos | Até ~150 ms ideal, acima de 400 ms degrada a conversa |
| Interatividade | Pausa, avança, volta | Nenhuma sobre a linha do tempo | Máxima (as pessoas reagem) |
| Direção | Unicast, um fluxo por espectador | Idealmente multicast, um para muitos | Bidirecional |
| Protocolos típicos | HTTP + DASH/HLS, CDN | DASH/HLS ou RTP | RTP/UDP, SIP, WebRTC |

Quanto mais interativo, menor o atraso tolerado, menor o buffer possível e mais crítico o jitter.

Quatro grandezas que toda aplicação enfrenta: **largura de banda** (bits/s), **atraso**, **jitter**, **perda de pacotes**. As aplicações não diferem em quais enfrentam, e sim em **quanto toleram** de cada uma.

### 2.2 A cadeia completa e onde cada coisa acontece no GStreamer

**Lado do transmissor:**

1. **Captura / fonte**: microfone (`autoaudiosrc`), câmera (`autovideosrc`), arquivo (`uridecodebin`, `filesrc`) ou sinal de teste (`audiotestsrc`, `videotestsrc`).
2. **Conversão / preparação**: ajustar formato, taxa, canais (`audioconvert`, `audioresample`, `videoconvert`, `videoscale`, `capsfilter`).
3. **Codificação** (compressão): `opusenc`, `x264enc`. Pode ser omitida (PCM L16 vai sem compressão).
4. **Empacotamento (payloader)**: corta o fluxo em pedaços que cabem num pacote e coloca o cabeçalho RTP: `rtpL16pay`, `rtpopuspay`, `rtph264pay`. Ou multiplexa em MPEG-TS (`mpegtsmux`).
5. **Transmissão**: `udpsink host=IP port=PORTA`.

**Rede**: atrasa, varia o atraso (jitter), embaralha a ordem, perde pacotes.

**Lado do receptor:**

1. **Recepção**: `udpsrc port=PORTA caps=...`.
2. **Jitter buffer**: `rtpjitterbuffer latency=200`. Segura os pacotes, reordena por número de sequência e libera no tempo certo.
3. **Desempacotamento (depayloader)**: tira o cabeçalho RTP e remonta o fluxo: `rtpL16depay`, `rtpopusdepay`, `rtph264depay`.
4. **Decodificação**: `opusdec`, `avdec_h264`.
5. **Conversão e reprodução**: `audioconvert ! audioresample ! autoaudiosink`, `videoconvert ! autovideosink`.

O receptor é o espelho do transmissor: cada etapa de ida tem a etapa inversa na volta (pay/depay, enc/dec, mux/demux).

### 2.3 Codificação de vídeo (o mínimo para entender o streaming)

Vídeo cru é enorme (720×480, 24 bits, 30 fps ≈ 249 Mbps). Os codecs MPEG/H.264 exploram 3 redundâncias: **espacial** (dentro do quadro: DCT + quantização como no JPEG), **temporal** (entre quadros: só manda a diferença) e **perceptual** (o olho percebe menos cor que brilho: subamostragem 4:2:0).

Tipos de quadro:

- **I (intra)**: imagem completa, independente. É o maior. É o **ponto de acesso**: o decodificador só consegue começar num quadro I. Também interrompe a propagação de erros.
- **P (preditivo)**: guarda só a diferença em relação ao I ou P anterior (vetores de movimento + resíduo). Menor.
- **B (bidirecional)**: usa um quadro anterior e um posterior. O menor, mas obriga a esperar o quadro futuro, o que **acrescenta atraso**.

**GOP** (Group of Pictures): sequência que começa com um I (ex.: I B B P B B P...). Ordem de transmissão difere da ordem de exibição por causa dos B.

Por que isso importa no streaming (atividade final de vocês):

- `x264enc tune=zerolatency`: desliga quadros B e lookahead. A latência do codificador caiu de **440 ms para 2,5 ms** nos testes.
- `x264enc key-int-max=25` (com 25 fps): um quadro I por segundo. Sem isso o padrão é 250 quadros (10 s); quem entrasse no meio da transmissão ficava até ~8 s sem imagem.
- `h264parse config-interval=-1` (ou `rtph264pay config-interval=-1`): reenvia **SPS/PPS** (parâmetros de configuração do decodificador) antes de cada quadro I. Sem eles o receptor não decodifica.
- `mpegtsmux alignment=7`: junta 7 pacotes TS de **188 bytes** = 1.316 bytes por datagrama, que cabe na **MTU de 1.500 bytes** (evita fragmentação IP).

**MPEG-TS** (Transport Stream): contêiner com pacotes pequenos de tamanho fixo (188 bytes), com identificadores (PID), feito para transmissão com erros (TV digital). **Program Stream**: pacotes variáveis, para mídia sem erros (DVD).

### 2.4 Panorama de protocolos

```
Protocolo       |Papel
                |
HTTP DASH/HLS   |streaming armazenado (e ao vivo com atraso maior), segmentos, qualidade adaptativa
RTP / RTCP      |transporte de mídia em tempo real / controle e relatórios de qualidade
RTSP            |controle da sessão (play, pause, seek), tipo "controle remoto"
SIP             |estabelecer chamadas de voz/vídeo (VoIP)
WebRTC          |tempo real direto no navegador
SRT             |transporte confiável de baixa latência (usado no AED EduStream)
```

**Streaming adaptativo (DASH/HLS)**: o vídeo é dividido em segmentos de poucos segundos, codificados em várias qualidades; o player troca de qualidade conforme a banda disponível.

**CDN**: servidores réplica perto do usuário, reduzindo atraso e carga no servidor de origem.

**O que cair na prova**: diferença das 3 categorias; etapas da cadeia transmissão/recepção; por que o receptor precisa de quadro I; codec x contêiner; papel de cada protocolo.

---

## 3. Protocolos UDP e RTP

### 3.1 TCP x UDP

| | TCP | UDP |
|---|---|---|
| Conexão | Orientado a conexão (handshake) | Sem conexão, só manda |
| Confiabilidade | Garante entrega, retransmite perdidos | Não garante, perdeu, perdeu |
| Ordem | Entrega em ordem | Pode chegar fora de ordem |
| Controle de congestionamento | Sim, reduz a taxa quando a rede congestiona | Não |
| Cabeçalho | 20 bytes ou mais | 8 bytes (porta origem, porta destino, tamanho, checksum) |
| Atraso | Maior e variável (espera retransmissões) | Mínimo |
| Uso | Web, e-mail, arquivos, streaming armazenado (HTTP) | VoIP, videoconferência, jogos, streaming ao vivo de baixa latência |

**Por que tempo real usa UDP**: um pacote de áudio retransmitido chega tarde demais para ser tocado, então a retransmissão é inútil. Pior: no TCP, enquanto espera o pacote perdido, **todos os seguintes ficam travados** (bloqueio na cabeça da fila), e o controle de congestionamento derruba a taxa. "É melhor perder um pacote antigo do que atrasar toda a conversa."

Streaming armazenado (Netflix) pode usar TCP/HTTP porque tem buffer de segundos para absorver retransmissões.

**Problema do UDP puro**: o receptor não sabe a ordem dos pacotes, não sabe se algum se perdeu, não sabe em que instante tocar cada um e não sabe qual codec está vindo. É isso que o RTP resolve.

### 3.2 RTP (Real-time Transport Protocol, RFC 3550)

RTP roda **em cima do UDP** e acrescenta um cabeçalho de **12 bytes** com as informações que a mídia precisa:

```
Campo              |Tamanho  |Para que serve
                   |         |
Versão (V)         |2 bits   |sempre 2
Marcador (M)       |1 bit    |marca evento (ex.: fim de um quadro de vídeo)
Payload Type (PT)  |7 bits   |qual formato/codec está no pacote
Sequence number    |16 bits  |+1 a cada pacote: detectar PERDA e REORDENAR
Timestamp          |32 bits  |instante de amostragem: quando TOCAR, calcular jitter, sincronizar
SSRC               |32 bits  |identifica a fonte do fluxo
```

Encapsulamento de um pacote na rede:

```
[ IP 20 B ][ UDP 8 B ][ RTP 12 B ][ payload: áudio/vídeo ]
```

Pontos importantes:

- **Número de sequência** x **timestamp**: o número de sequência conta **pacotes** (detecta buraco e ordem). O timestamp conta **amostras** no relógio da mídia (diz quando tocar). Em vídeo, vários pacotes do mesmo quadro têm o mesmo timestamp e números de sequência diferentes.
- **clock-rate**: unidade do timestamp. Áudio usa a própria fs (44.100 para L16 do projeto, 48.000 para Opus, 8.000 para G.711). **Vídeo usa 90.000 Hz**.
- **Payload type**: 0 a 95 são estáticos (0 = PCMU, 8 = PCMA, 10 = L16 44,1 kHz estéreo, 11 = L16 mono). **96 a 127 são dinâmicos** (combinados fora do RTP, por SDP ou configuração manual). O projeto usa PT 96.
- RTP **não garante** entrega, ordem nem qualidade de serviço. Ele só **dá ao receptor as informações** para detectar e lidar com esses problemas.

**RTCP** (RTP Control Protocol): protocolo irmão, geralmente na porta RTP + 1. Envia relatórios periódicos (Sender Report / Receiver Report) com **fração de pacotes perdidos, jitter, atraso de ida e volta**, e permite **sincronizar áudio e vídeo** (lip sync) associando timestamp RTP a hora real (NTP). Consome pouca banda (~5%). No GStreamer é tratado pelo `rtpbin`.

**Por que o receptor precisa dos caps à mão**: UDP não carrega descrição do formato. No `receptor.c`, o `udpsrc` recebe `caps = application/x-rtp, media=audio, clock-rate=44100, encoding-name=L16, channels=2, payload=96`, e isso tem que **bater exatamente** com o transmissor. Em sistemas reais essa descrição viaja por **SDP** (via RTSP ou SIP).

**Payloader / depayloader**: o payloader (`rtpL16pay`) corta o fluxo em pacotes que cabem na MTU e preenche o cabeçalho RTP. O depayloader (`rtpL16depay`) faz o inverso.

**O que cair na prova**: por que UDP e não TCP; o que o RTP acrescenta (sequência, timestamp, PT, SSRC); diferença sequência x timestamp; papel do RTCP; RTP não garante entrega.

---

## 4. Latência, jitter, buffering e perda de pacotes

### 4.1 Latência (atraso)

Tempo do instante em que o som/imagem é capturado até ser reproduzido do outro lado (atraso **fim a fim**). Soma de:

- captura e bufferização da placa de som;
- **codificação** (o codificador junta um quadro; x264 sem zerolatency acumulava 440 ms);
- empacotamento;
- **propagação** (distância física) e **transmissão** (tamanho do pacote / banda);
- **filas nos roteadores** (a parte variável, que gera o jitter);
- **jitter buffer** no receptor (atraso proposital);
- decodificação e buffer do dispositivo de saída.

Limites para conversa: até ~150 ms é bom, 150 a 400 ms aceitável, acima de 400 ms a conversa degrada (as pessoas falam ao mesmo tempo). Streaming armazenado tolera segundos.

Nos testes de vocês: jitterbuffer de 200 ms resultou em latência do pipeline de **330 ms** (200 do buffer + ~130 do sink de áudio); com 1000 ms, **1130 ms**.

### 4.2 Jitter

**Jitter é a variação do atraso** entre pacotes consecutivos. O transmissor manda um pacote a cada 20 ms certinho, mas eles chegam com intervalos de 5, 38, 12, 25 ms...

Exemplo: atrasos de 50, 50, 50 ms = jitter zero (atraso alto mas constante não incomoda o áudio). Atrasos de 10, 90, 30, 70 ms = jitter alto, mesmo com média de 50 ms.

Causas: **filas variáveis nos roteadores** (congestionamento), Wi-Fi (retransmissões de camada de enlace, interferência), rotas diferentes, carga na máquina.

Efeito: se tocar cada pacote assim que chega, o som sai picotado; pacotes podem até chegar **fora de ordem**.

O RTP permite medir o jitter comparando o espaçamento dos timestamps com o espaçamento da chegada (RFC 3550: média móvel `J = J + (|D| - J) / 16`). O `rtpjitterbuffer` mostra isso no `avg-jitter` das stats.

No `netem` dos experimentos: `delay 50ms 40ms` = atraso médio de 50 ms variando ±40 ms (cada pacote entre ~10 e ~90 ms).

### 4.3 Buffering (buffer de reprodução / jitter buffer)

**Solução para o jitter**: o receptor **atrasa de propósito** a reprodução por um intervalo L. Os pacotes ficam guardados no buffer, são **reordenados pelo número de sequência** e liberados no ritmo certo segundo o **timestamp**. Pacote que chega dentro da janela L é aproveitado; pacote que chega depois do instante em que deveria tocar é **descartado** (para a aplicação, é como se tivesse sido perdido).

**Trade-off (a frase mais importante da prova)**: buffer **maior** absorve mais jitter (menos cortes), mas **aumenta a latência**. Buffer **menor** dá menos atraso, mas mais pacotes chegam tarde e são descartados. O tamanho ideal deve ser um pouco maior que o jitter máximo esperado da rede.

Resultados de vocês (jitter emulado 50 ± 40 ms):

```
Latência do buffer  |Latência total  |Perdas/descartes          |Áudio
                    |                |                          |
0 ms                |-               |muitos LOSS e DROP late   |cortes frequentes
200 ms              |330 ms          |lost=0 late=0             |contínuo, atraso moderado
1000 ms             |1130 ms         |lost=0 late=0             |contínuo, atraso alto
```

Leitura: com 0 ms não há tempo para reordenar, então pacotes atrasados são jogados fora mesmo sem perda real na rede. 200 ms já cobre o atraso máximo de ~90 ms. 1000 ms não melhorou nada (não havia jitter que justificasse) e só piorou o atraso, inviável para conversa.

**Limitação do jitter buffer**: ele resolve **jitter e desordem**, mas **não recupera pacotes que realmente se perderam**.

Tamanho do buffer por categoria: streaming armazenado usa segundos (pré-carregamento antes de tocar, "carregando..."); tempo real interativo usa dezenas de milissegundos. Existem buffers **adaptativos** que mudam o tamanho conforme o jitter medido.

O `queue` do GStreamer é outra coisa: é uma fila entre elementos que cria uma **thread nova**, desacoplando partes do pipeline (ex.: rede x reprodução, ou ramo de áudio x ramo de vídeo). Não reordena nada.

### 4.4 Perda de pacotes

Fração de pacotes que **não chega** ou **chega tarde demais**.

Causas: **estouro de fila em roteadores congestionados** (o roteador descarta o que não cabe), erros em enlaces sem fio, e chegada após o prazo do jitter buffer.

**Detecção**: buraco no **número de sequência** RTP (chegou 101, 102, 104: o 103 sumiu). RTCP informa a taxa de perda ao transmissor.

**Tratamento** (nenhum elimina o problema, todos trocam um recurso por outro):

- **Retransmissão (ARQ / RTX)**: pede de novo. Só serve se houver tempo (streaming armazenado). Ruim para interativo.
- **FEC (Forward Error Correction)**: manda redundância junto (ex.: um pacote de paridade a cada N). O receptor reconstrói o perdido sem pedir de novo. Custa **banda**.
- **PLC (Packet Loss Concealment, ocultação)**: o receptor "disfarça" o buraco: repete o último pacote, interpola, ou toca silêncio. Opus tem PLC embutido.
- **Intercalação (interleaving)**: espalha amostras vizinhas em pacotes diferentes, para que uma perda vire vários buracos pequenos, menos audíveis.
- **Vídeo**: um erro num quadro I ou P se **propaga** para os P/B seguintes até o próximo I. Por isso quadros-chave frequentes ajudam (custam bits).

Áudio PCM sem compressão (L16) é relativamente robusto: cada pacote perdido é só ~8 ms de som faltando. Áudio comprimido perde mais "tempo" por pacote.

No experimento de vocês com `netem loss 30%`: `pushed=5141, lost=1671` = 1671 / 6812 ≈ **24,5%** de perda medida, áudio com falhas constantes, e `late=0` (os pacotes nunca chegaram: perda real, não atraso).

**Três coisas diferentes que confundem**:

- **pacote perdido na rede** (`num-lost`, evento `GstRTPPacketLost`): nunca chegou;
- **pacote descartado por atraso** (`num-late`, `drop-msg` com motivo `too-late`): chegou, mas depois do prazo do buffer;
- **quadro descartado pelo sink** (`fpsdisplaysink` dropped): problema de processamento/sincronização local, não da rede.

### 4.5 Mecanismos do GStreamer para isso (usados no `receptor.c`)

- `rtpjitterbuffer latency=N`: tamanho do buffer em ms (padrão 200).
- `do-lost=TRUE`: quando dá um pacote por perdido, manda um **evento** `GstRTPPacketLost` para os elementos seguintes (capturado com um **pad probe**). Gerou os logs `[LOSS]`.
- `post-drop-messages=TRUE`: posta **mensagem no bus** `drop-msg` a cada pacote descartado, com o motivo. Gerou os logs `[DROP]`.
- Propriedade `stats` (lida a cada 2 s com `g_object_get`): `num-pushed`, `num-lost`, `num-late`, `num-duplicates`, `avg-jitter`. Gerou os logs `[STATS]`.
- `drop-on-latency=TRUE`: descarta pacotes velhos se o buffer encher, em vez de crescer.
- `udpsrc timeout`: mensagem `GstUDPSrcTimeout` se ficar N segundos sem pacotes.
- Emulação de rede no Linux: `sudo tc qdisc add dev lo root netem delay 50ms 40ms loss 30%` e remover com `sudo tc qdisc del dev lo root`.

**O que cair na prova**: definir latência, jitter e perda e as causas; explicar o jitter buffer e o trade-off; o que o buffer resolve e o que não resolve; técnicas contra perda (FEC, PLC, retransmissão) e quando cada uma serve; interpretar os números dos experimentos.

---

## 5. Estrutura e funcionamento de pipelines multimídia (GStreamer)

**Pipeline**: cadeia de **elementos** ligados, por onde os dados fluem da fonte até a saída. Ideia básica: `Fonte -> Processamento -> Saída`.

Vocabulário (decore):

- **Elemento**: bloco que faz uma tarefa. Tipos:
  - **source** (fonte, só produz): `videotestsrc`, `audiotestsrc`, `filesrc`, `udpsrc`, `autoaudiosrc`;
  - **filter / transform** (recebe e devolve): `videoconvert`, `audioconvert`, `audioresample`, `videobalance`, `volume`, encoders, decoders, payloaders;
  - **sink** (só consome): `autovideosink`, `autoaudiosink`, `udpsink`, `filesink`, `fakesink`;
  - **demuxer** (separa trilhas: `qtdemux`, `tsdemux`) e **muxer** (junta: `mpegtsmux`, `mp4mux`);
  - **bin**: elemento que contém outros (`uridecodebin`, `decodebin`, a própria pipeline).
- **Pad**: a "porta" de um elemento. **src pad** = saída, **sink pad** = entrada (atenção: o nome é do ponto de vista do elemento, o sink pad recebe). Disponibilidade:
  - **always** (sempre existe, estático);
  - **sometimes** (dinâmico, aparece durante a execução, ex.: `uridecodebin` e `tsdemux` só criam o pad depois de descobrir o que tem no arquivo: por isso o sinal **`pad-added`** e a ligação feita no callback);
  - **request** (criado sob pedido, ex.: cada saída do `tee`).
- **Caps (capabilities)**: o formato dos dados num pad, ex.: `audio/x-raw, format=S16LE, rate=44100, channels=2` ou `video/x-raw, width=640, height=360, framerate=25/1`. Dois elementos só se ligam se tiverem caps compatíveis (**negociação**).
- **capsfilter**: elemento que **força** um formato. No gst-launch é escrito direto entre `!`: `... ! video/x-raw,width=320,height=240 ! ...`.
- **Buffer**: pedaço de dados que passa pelo pipeline, com **timestamp (PTS)** e duração.
- **Evento**: informação que viaja junto com o fluxo (EOS, seek, `GstRTPPacketLost`).
- **Bus**: canal de **mensagens** da pipeline para a aplicação: ERROR, WARNING, EOS (fim do fluxo), STATE_CHANGED, mensagens de elementos (`level`, `drop-msg`).
- **Clock** e **sincronização**: a pipeline tem um relógio; os sinks tocam cada buffer no instante do seu timestamp (`sync=true`). Fonte "ao vivo" (`is-live=true`) gera dados em tempo real.
- **Thread / queue**: cada `queue` cria uma thread nova. Necessário depois de um `tee` ou de um demux, para um ramo não travar o outro.
- **tee**: duplica o fluxo em vários ramos (ex.: tocar e gravar ao mesmo tempo).

**Estados** (`gst_element_set_state`):

```
NULL  ->  READY  ->  PAUSED  ->  PLAYING
```

- **NULL**: estado inicial, nada alocado.
- **READY**: recursos alocados (abre dispositivo, porta), sem dados.
- **PAUSED**: dados fluem até o sink e param (**preroll**: o sink segura o primeiro buffer, pronto para tocar). Fontes ao vivo não fazem preroll.
- **PLAYING**: relógio andando, mídia tocando.
- Para encerrar: volta para NULL e libera com `gst_object_unref`.

Atenção (atividade final): **PLAYING não significa que o receptor está recebendo dados**. Um `udpsrc` vai a PLAYING mesmo sem nenhum pacote chegando.

**Ferramentas de linha de comando**:

- `gst-launch-1.0 elem1 prop=valor ! elem2 ! elem3`: monta e roda uma pipeline (o `!` liga a saída de um na entrada do outro). `-v` mostra os caps negociados, `-e` manda EOS ao dar Ctrl+C.
- `gst-inspect-1.0 elemento`: mostra descrição, pads, caps e propriedades.
- `gst-discoverer-1.0 arquivo`: mostra codecs e duração de um arquivo.
- `GST_DEBUG=3`: liga logs de depuração.

Exemplo clássico de reprodução de arquivo (aula 15-16), que é o próprio decodificador MPEG em blocos:

```
filesrc location=a.mp4 ! qtdemux ! h264parse ! avdec_h264 ! videoconvert ! autovideosink
 (lê)      (separa trilhas, Systems)  (organiza)  (decodifica)  (converte)   (tela)
```

**O que cair na prova**: desenhar e explicar uma pipeline de transmissão e de recepção; definir elemento, pad, caps, bin, bus; estados; por que pads dinâmicos precisam de `pad-added`; para que servem `queue`, `tee` e `capsfilter`.

---

## 6. Perguntas prováveis com respostas curtas

**1. O que é PCM e quais as etapas?**
Representação digital do áudio sem compressão. Amostragem (medir em intervalos regulares, fs), quantização (arredondar para 2^b níveis) e codificação (escrever em binário).

**2. Enuncie Nyquist. Qual a fs mínima para um sinal com componentes até 15 kHz?**
fs > 2 · fmax. Para 15 kHz, fs > 30 kHz.

**3. Um tom de 6 kHz é amostrado a 8 kHz. O que acontece?**
fs/2 = 4 kHz, então há aliasing. f_aparente = |6 - 8| = 2 kHz. Aparece um tom de 2 kHz que não existia. Solução: filtro anti-aliasing (passa-baixa) antes de amostrar.

**4. Taxa e tamanho de 3 minutos de áudio a 48 kHz, 16 bits, estéreo.**
48.000 × 16 × 2 = 1.536.000 bit/s = 1.536 kbps = 192.000 B/s. 3 min = 180 s: 192.000 × 180 = 34.560.000 B ≈ 34,6 MB.

**5. Qual a taxa de compressão se o áudio acima vira 128 kbps?**
C = 1536 / 128 = 12 (12:1). R = 1 - 1/12 ≈ 0,92.

**6. Qual o efeito de reduzir de 16 para 8 bits?**
Menos níveis (65.536 para 256), mais ruído de quantização: SNR cai cerca de 6 dB por bit, de ~98 dB para ~50 dB.

**7. Diferencie compressão com e sem perdas e explique como o MP3 descarta informação.**
Sem perdas reconstrói o original exato (Huffman, FLAC). Com perdas descarta o imperceptível. O MP3 usa um modelo psicoacústico: mascaramento em frequência, mascaramento temporal e limiar de audição definem o que pode ser quantizado grosseiramente.

**8. Por que aplicações de tempo real usam UDP e não TCP?**
TCP retransmite e entrega em ordem, o que causa espera: um pacote retransmitido chega tarde demais para tocar e trava os seguintes. UDP não espera; perder um pacote é menos ruim que atrasar tudo. O controle de congestionamento do TCP também reduz a taxa.

**9. O que o RTP acrescenta ao UDP?**
Número de sequência (detectar perda e reordenar), timestamp (quando tocar, medir jitter, sincronizar), payload type (codec) e SSRC (fonte). Não garante entrega nem qualidade.

**10. Qual a diferença entre número de sequência e timestamp?**
Sequência conta pacotes (+1 cada). Timestamp marca o instante da mídia em unidades do clock-rate (amostras). Pacotes do mesmo quadro de vídeo têm mesmo timestamp e sequências diferentes.

**11. Para que serve o RTCP?**
Controle: relatórios de perda, jitter e atraso entre transmissor e receptor, e sincronização entre fluxos (áudio e vídeo).

**12. Defina latência, jitter e perda de pacotes.**
Latência: atraso fim a fim. Jitter: variação do atraso entre pacotes. Perda: pacotes que não chegam ou chegam depois do prazo.

**13. Como o jitter buffer funciona e qual o compromisso?**
Retém os pacotes por L ms, reordena pelo número de sequência e libera pelo timestamp em ritmo constante. Buffer maior: mais tolerância ao jitter, mais atraso. Buffer menor: menos atraso, mais descartes. Não recupera pacotes realmente perdidos.

**14. Por que um buffer de 1000 ms não serve para videoconferência?**
Porque o atraso total passa de 1 s, acima do limite de ~150-400 ms para conversa interativa.

**15. Que técnicas tratam perda de pacotes?**
Retransmissão (só com tempo sobrando), FEC (redundância, custa banda), PLC (ocultação no receptor: repetir/interpolar), intercalação, quadros-chave frequentes no vídeo.

**16. Explique a pipeline do transmissor e do receptor de áudio implementada.**
TX: `audiotestsrc/autoaudiosrc -> audioconvert -> audioresample -> capsfilter(S16BE, 44100, 2) -> rtpL16pay(pt=96) -> udpsink(host, port)`.
RX: `udpsrc(port, caps RTP) -> rtpjitterbuffer(latency) -> rtpL16depay -> queue -> audioconvert -> audioresample -> autoaudiosink`.
audioconvert ajusta formato/canais, audioresample ajusta a taxa, capsfilter fixa o formato exigido pelo L16 (big endian), payloader coloca o cabeçalho RTP, udpsink envia. No receptor, cada etapa é o inverso, mais o jitterbuffer e um queue para separar a thread da rede da thread de reprodução.

**17. Por que o receptor precisa declarar caps no udpsrc?**
UDP não transporta descrição de formato. Sem caps o jitterbuffer/depayloader não sabe clock-rate, codec e canais.

**18. Quais os estados de uma pipeline?**
NULL, READY, PAUSED (preroll), PLAYING.

**19. O que é um pad dinâmico e por que o uridecodebin precisa de pad-added?**
Pad do tipo "sometimes", criado em execução quando o elemento descobre as trilhas do arquivo. Não dá para ligar antes de existir, então se liga no callback do sinal `pad-added`.

**20. Codec e contêiner são a mesma coisa?**
Não. Codec comprime (H.264, AAC, Opus); contêiner organiza e sincroniza trilhas (MP4, MKV, MPEG-TS, WAV).

**21. Por que o receptor de vídeo que entra no meio da transmissão pode ficar sem imagem?**
O decodificador só começa num quadro I e precisa do SPS/PPS. Com GOP grande (250 quadros) espera até 10 s. Solução: `key-int-max` pequeno e `config-interval=-1`.

**22. Por que o L16 usa S16BE?**
O payload L16 (RFC 3551) define amostras em ordem de rede, que é big endian.

---

## 7. Contas e exercícios de raciocínio (podem cair na parte escrita)

### 7.1 Quantos pacotes, quanto cabeçalho

Cada pacote RTP carrega **40 bytes de cabeçalho**: IP 20 + UDP 8 + RTP 12 (sem contar o cabeçalho Ethernet). Quanto menor o pacote, maior o peso relativo desse cabeçalho.

**Exemplo 1: Opus a 64 kbps em quadros de 20 ms.**
Pacotes por segundo: 1 s / 20 ms = **50 pacotes/s**.
Payload por pacote: 64.000 bit/s × 0,020 s = 1.280 bits = **160 bytes**.
Pacote inteiro: 160 + 40 = 200 bytes. Taxa na rede: 200 × 8 × 50 = **80 kbps**.
Cabeçalhos: 40 × 8 × 50 = 16 kbps, ou seja, 40/200 = **20%** do que trafega é cabeçalho.

**Exemplo 2: G.711 (64 kbps) com 20 ms por pacote.** Mesma conta: 160 bytes de áudio + 40 de cabeçalho, 50 pacotes/s, **80 kbps** na rede.

**Exemplo 3: o L16 do projeto (44,1 kHz, 16 bits, estéreo).**
Cada "quadro de amostras" (um valor por canal) tem 2 canais × 2 bytes = 4 bytes.
O `rtpL16pay` usa MTU de 1.400 bytes, sobrando 1.400 - 12 = 1.388 bytes de payload: 1.388 / 4 = **347 amostras por canal**.
Duração de um pacote: 347 / 44.100 ≈ **7,9 ms**. Pacotes por segundo: ≈ **127** (nos experimentos de vocês, ~250 a cada 2 s).
Por isso cada `[LOSS]` do receptor dizia "duração 7 ms": cada pacote perdido é ~8 ms de som faltando.

Trade-off do tamanho do pacote: pacote **grande** gasta menos com cabeçalho, mas demora mais para encher (mais latência) e cada perda leva mais som junto. Pacote **pequeno** tem menos latência e perdas menores, mas mais cabeçalho e mais pacotes por segundo.

### 7.2 Quanto anda o timestamp RTP

O timestamp conta no **clock-rate** do fluxo:

- L16 do projeto (clock-rate 44.100): aumenta **347** a cada pacote (o número de amostras do pacote).
- Opus (clock-rate 48.000) com 20 ms: aumenta 48.000 × 0,02 = **960** por pacote.
- Vídeo (clock-rate 90.000) a 25 fps: aumenta 90.000 / 25 = **3.600** por quadro. Todos os pacotes de um mesmo quadro têm o mesmo timestamp; só o número de sequência muda.

### 7.3 Exercício de jitter buffer na linha do tempo

O transmissor envia 5 pacotes, um a cada 20 ms (instantes 0, 20, 40, 60 e 80 ms). Eles chegam em:

```
Pacote  |Enviado  |Chegou  |Atraso
        |         |        |
P0      |0        |30      |30
P1      |20       |70      |50
P2      |40       |65      |25
P3      |60       |95      |35
P4      |80       |160     |80
```

Atrasos diferentes (de 25 a 80 ms) = **jitter**. O P2 chega **antes** do P1 = chegada **fora de ordem**.

**Buffer de 50 ms.** O P0 chega em 30 e só toca em 30 + 50 = **80 ms**. Os seguintes tocam a cada 20 ms: P1 em 100, P2 em 120, P3 em 140, P4 em 160.
Todos chegam até o seu horário (o P4 chega exatamente em 160). O P2 chegou antes do P1, mas o buffer reordena pelo número de sequência. **Nenhum descarte**, ao custo de 50 ms a mais de atraso.

**Buffer de 20 ms.** P0 toca em 50, depois P1 em 70, P2 em 90, P3 em 110, P4 em 130.
O P4 chega em 160, depois do seu horário (130): é **descartado por atraso**. Para quem ouve, é igual a um pacote perdido.

Conclusão: o buffer precisa ser maior que a variação de atraso que a rede produz. Aqui, para não perder nada, o buffer precisa ser de pelo menos 50 ms.

### 7.4 Por que áudio e vídeo vão em portas diferentes, e a sincronia labial

No RTP, cada **sessão** carrega um tipo de mídia, com sua própria sequência, seu próprio timestamp e seu próprio clock-rate (48.000 no áudio, 90.000 no vídeo). Por isso áudio e vídeo vão em portas (sessões) separadas, cada um com seu jitter buffer.

Os timestamps dos dois fluxos não têm relação entre si (cada um começa num número aleatório). Para tocar áudio e vídeo **sincronizados** (lip sync) é preciso o **RTCP**: os relatórios do transmissor (Sender Report) ligam o timestamp RTP de cada fluxo a uma hora real comum (NTP). No GStreamer quem faz isso é o `rtpbin`. Com dois `udpsrc` soltos, como nos exemplos, cada fluxo toca no seu ritmo e pode haver defasagem.

### 7.5 Unicast, multicast e broadcast

- **Unicast**: um emissor para um receptor (uma cópia do fluxo por espectador). Ex.: Netflix, o transmissor de vocês com IP de destino.
- **Multicast**: um emissor para um **grupo** de receptores interessados; a rede copia os pacotes só onde precisa (endereços 224.0.0.0 a 239.255.255.255). Ideal para streaming ao vivo e IPTV. No GStreamer, basta usar um endereço multicast no `udpsink host=` e no `udpsrc address=`.
- **Broadcast**: para todos da rede local.

### 7.6 "Ache o erro": pipelines com defeito

**a)** Receptor: `udpsrc port=5000 ! rtpL16depay ! autoaudiosink`
Faltam três coisas: os **caps** no `udpsrc` (UDP não diz o formato; sem eles dá erro de negociação), o **`rtpjitterbuffer`** (sem ele qualquer jitter vira estalo) e **`audioconvert ! audioresample`** antes do sink (a placa de som pode não aceitar S16BE a 44,1 kHz).

**b)** Transmissor de webcam: `v4l2src ! x264enc ! rtph264pay ! udpsink host=... port=...`
Falta **`videoconvert`** (a câmera entrega YUY2 ou MJPEG e o x264 quer I420). Sem **`tune=zerolatency`** o x264 acumula centenas de ms de atraso. Sem **`config-interval=-1`** no `rtph264pay`, quem entra depois não recebe SPS/PPS e não decodifica.

**c)** `audiotestsrc ! rtpL16pay ! udpsink ...` com o receptor esperando `clock-rate=44100, channels=2`
Sem capsfilter, o payloader aceita o que a fonte oferecer. O `audiotestsrc` sai por padrão em **mono** (testei: 44.100 Hz, 1 canal), então o transmissor manda `channels=1` e o receptor, configurado para 2 canais, interpreta os dados errado (som distorcido, na velocidade errada). Com microfone seria pior, porque ele costuma gravar a 48 kHz. Falta `audioconvert ! audioresample ! capsfilter(S16BE, 44100, 2 canais)`, que é exatamente o que o `transmissor.c` tem. Os caps dos dois lados precisam ser iguais.

**d)** `filesrc location=video.mp4 ! avdec_h264 ! autovideosink`
O MP4 é um **contêiner**: falta o demux (`qtdemux`) e o `h264parse` antes do decodificador, e o `videoconvert` antes do sink.

**e)** Programa que usa `tee` para tocar e gravar e trava logo no começo.
Falta um **`queue`** em cada saída do `tee`. Sem fila, os ramos ficam na mesma thread e um bloqueia o outro.
