/*
 * transmissor_av.c - exemplo de estudo: áudio (Opus) + vídeo (H.264) via RTP/UDP
 *
 * Integra o que foi feito nas aulas:
 *   - transmissor de áudio RTP (transmissor.c), trocando PCM L16 por Opus (compressão)
 *   - pipeline de vídeo H.264 com os ajustes da atividade final (zerolatency, key-int-max)
 *
 * Ramo de áudio:
 *   audiotestsrc -> audioconvert -> audioresample -> opusenc -> rtpopuspay -> udpsink(porta_audio)
 * Ramo de vídeo:
 *   videotestsrc -> videoconvert -> capsfilter(I420 640x360 25fps) -> x264enc
 *               -> rtph264pay -> udpsink(porta_video)
 *
 * Compilar:
 *   gcc transmissor_av.c -o transmissor_av $(pkg-config --cflags --libs gstreamer-1.0)
 * Uso:
 *   ./transmissor_av [host=127.0.0.1] [porta_audio=5000] [porta_video=5002]
 */
#include <gst/gst.h>
#include <glib-unix.h>
#include <signal.h>
#include <stdlib.h>

typedef struct {
  GstElement *pipeline;
  GMainLoop  *loop;
} Dados;

/* Cria um elemento e avisa qual faltou (plugin não instalado) */
static GstElement *
criar (const gchar *fabrica, const gchar *nome)
{
  GstElement *e = gst_element_factory_make (fabrica, nome);
  if (!e)
    g_printerr ("Elemento '%s' não pôde ser criado.\n", fabrica);
  return e;
}

static gboolean
bus_call (GstBus *bus, GstMessage *msg, gpointer user_data)
{
  Dados *d = user_data;

  switch (GST_MESSAGE_TYPE (msg)) {
    case GST_MESSAGE_ERROR: {
      GError *err = NULL;
      gchar *dbg = NULL;
      gst_message_parse_error (msg, &err, &dbg);
      g_printerr ("[TX] Erro em %s: %s\n", GST_OBJECT_NAME (msg->src), err->message);
      g_clear_error (&err);
      g_free (dbg);
      g_main_loop_quit (d->loop);
      break;
    }
    case GST_MESSAGE_EOS:
      g_print ("[TX] Fim do fluxo (EOS).\n");
      g_main_loop_quit (d->loop);
      break;
    case GST_MESSAGE_STATE_CHANGED:
      if (GST_MESSAGE_SRC (msg) == GST_OBJECT (d->pipeline)) {
        GstState antigo, novo;
        gst_message_parse_state_changed (msg, &antigo, &novo, NULL);
        g_print ("[TX] Pipeline: %s -> %s\n",
            gst_element_state_get_name (antigo), gst_element_state_get_name (novo));
      }
      break;
    default:
      break;
  }
  return TRUE;
}

static gboolean
on_sigint (gpointer user_data)
{
  Dados *d = user_data;
  g_print ("\n[TX] Ctrl+C, encerrando.\n");
  g_main_loop_quit (d->loop);
  return G_SOURCE_REMOVE;
}

int
main (int argc, char *argv[])
{
  Dados d = { 0 };
  const gchar *host = argc > 1 ? argv[1] : "127.0.0.1";
  gint porta_audio  = argc > 2 ? atoi (argv[2]) : 5000;
  gint porta_video  = argc > 3 ? atoi (argv[3]) : 5002;

  gst_init (&argc, &argv);

  /* ---------- Ramo de áudio ---------- */
  GstElement *a_src     = criar ("audiotestsrc",  "a_src");
  GstElement *a_conv    = criar ("audioconvert",  "a_conv");
  GstElement *a_resamp  = criar ("audioresample", "a_resamp");
  GstElement *a_enc     = criar ("opusenc",       "a_enc");
  GstElement *a_pay     = criar ("rtpopuspay",    "a_pay");
  GstElement *a_sink    = criar ("udpsink",       "a_sink");

  /* ---------- Ramo de vídeo ---------- */
  GstElement *v_src     = criar ("videotestsrc",  "v_src");
  GstElement *v_conv    = criar ("videoconvert",  "v_conv");
  GstElement *v_caps    = criar ("capsfilter",    "v_caps");
  GstElement *v_enc     = criar ("x264enc",       "v_enc");
  GstElement *v_pay     = criar ("rtph264pay",    "v_pay");
  GstElement *v_sink    = criar ("udpsink",       "v_sink");

  d.pipeline = gst_pipeline_new ("transmissor-av");

  if (!d.pipeline || !a_src || !a_conv || !a_resamp || !a_enc || !a_pay || !a_sink ||
      !v_src || !v_conv || !v_caps || !v_enc || !v_pay || !v_sink)
    return EXIT_FAILURE;

  /* Propriedades do áudio */
  g_object_set (a_src, "is-live", TRUE, "freq", 440.0, NULL);
  g_object_set (a_enc, "bitrate", 64000, NULL);          /* 64 kbps, contra 1411 kbps do PCM */
  g_object_set (a_pay, "pt", 96, NULL);
  g_object_set (a_sink, "host", host, "port", porta_audio, NULL);

  /* Propriedades do vídeo */
  g_object_set (v_src, "is-live", TRUE, NULL);
  gst_util_set_object_arg (G_OBJECT (v_src), "pattern", "ball");

  /* I420 = 4:2:0, formato aceito por qualquer decodificador H.264 */
  GstCaps *caps = gst_caps_new_simple ("video/x-raw",
      "format",    G_TYPE_STRING,     "I420",
      "width",     G_TYPE_INT,        640,
      "height",    G_TYPE_INT,        360,
      "framerate", GST_TYPE_FRACTION, 25, 1,
      NULL);
  g_object_set (v_caps, "caps", caps, NULL);
  gst_caps_unref (caps);

  g_object_set (v_enc, "bitrate", 500, "key-int-max", 25, NULL);
  gst_util_set_object_arg (G_OBJECT (v_enc), "tune", "zerolatency");
  gst_util_set_object_arg (G_OBJECT (v_enc), "speed-preset", "ultrafast");

  /* Reenvia SPS/PPS em todo quadro-chave: o receptor pode entrar no meio */
  g_object_set (v_pay, "pt", 96, "config-interval", -1, NULL);
  g_object_set (v_sink, "host", host, "port", porta_video, NULL);

  /* Adiciona tudo na mesma pipeline e liga cada ramo */
  gst_bin_add_many (GST_BIN (d.pipeline),
      a_src, a_conv, a_resamp, a_enc, a_pay, a_sink,
      v_src, v_conv, v_caps, v_enc, v_pay, v_sink, NULL);

  if (!gst_element_link_many (a_src, a_conv, a_resamp, a_enc, a_pay, a_sink, NULL) ||
      !gst_element_link_many (v_src, v_conv, v_caps, v_enc, v_pay, v_sink, NULL)) {
    g_printerr ("Não foi possível ligar os elementos.\n");
    gst_object_unref (d.pipeline);
    return EXIT_FAILURE;
  }

  /* ---------- Execução ---------- */
  d.loop = g_main_loop_new (NULL, FALSE);
  GstBus *bus = gst_element_get_bus (d.pipeline);
  gst_bus_add_watch (bus, bus_call, &d);
  g_unix_signal_add (SIGINT, on_sigint, &d);

  g_print ("[TX] Enviando para %s: áudio Opus na porta %d, vídeo H.264 na porta %d\n",
      host, porta_audio, porta_video);

  if (gst_element_set_state (d.pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
    g_printerr ("Não foi possível iniciar a pipeline.\n");
  } else {
    g_main_loop_run (d.loop);
  }

  /* ---------- Liberação ---------- */
  gst_element_set_state (d.pipeline, GST_STATE_NULL);
  gst_bus_remove_watch (bus);
  gst_object_unref (bus);
  gst_object_unref (d.pipeline);
  g_main_loop_unref (d.loop);
  return 0;
}
