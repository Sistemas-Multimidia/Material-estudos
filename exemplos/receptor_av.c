/*
 * receptor_av.c - exemplo de estudo: recebe áudio (Opus) + vídeo (H.264) via RTP/UDP
 *
 * Ramo de áudio:
 *   udpsrc(caps OPUS) -> rtpjitterbuffer -> rtpopusdepay -> opusdec
 *         -> audioconvert -> audioresample -> autoaudiosink
 * Ramo de vídeo:
 *   udpsrc(caps H264) -> rtpjitterbuffer -> rtph264depay -> h264parse -> avdec_h264
 *         -> videoconvert -> autovideosink
 *
 * A cada 2 s imprime as estatísticas dos dois jitterbuffers (como no receptor.c).
 *
 * Compilar:
 *   gcc receptor_av.c -o receptor_av $(pkg-config --cflags --libs gstreamer-1.0)
 * Uso:
 *   ./receptor_av [porta_audio=5000] [porta_video=5002] [latencia_ms=200]
 */
#include <gst/gst.h>
#include <glib-unix.h>
#include <signal.h>
#include <stdlib.h>

typedef struct {
  GstElement *pipeline;
  GstElement *jb_audio;
  GstElement *jb_video;
  GMainLoop  *loop;
} Dados;

static GstElement *
criar (const gchar *fabrica, const gchar *nome)
{
  GstElement *e = gst_element_factory_make (fabrica, nome);
  if (!e)
    g_printerr ("Elemento '%s' não pôde ser criado.\n", fabrica);
  return e;
}

/* Lê a estrutura "stats" de um rtpjitterbuffer e imprime os contadores */
static void
imprimir_stats (const gchar *rotulo, GstElement *jb)
{
  GstStructure *stats = NULL;
  guint64 pushed = 0, lost = 0, late = 0, jitter_ns = 0;

  g_object_get (jb, "stats", &stats, NULL);
  if (!stats)
    return;
  gst_structure_get_uint64 (stats, "num-pushed", &pushed);
  gst_structure_get_uint64 (stats, "num-lost",   &lost);
  gst_structure_get_uint64 (stats, "num-late",   &late);
  gst_structure_get_uint64 (stats, "avg-jitter", &jitter_ns);
  g_print ("[STATS %s] pushed=%" G_GUINT64_FORMAT "  lost=%" G_GUINT64_FORMAT
           "  late=%" G_GUINT64_FORMAT "  jitter=%" G_GUINT64_FORMAT " us\n",
           rotulo, pushed, lost, late, jitter_ns / 1000);
  gst_structure_free (stats);
}

static gboolean
timer_stats (gpointer user_data)
{
  Dados *d = user_data;
  imprimir_stats ("audio", d->jb_audio);
  imprimir_stats ("video", d->jb_video);
  return G_SOURCE_CONTINUE;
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
      g_printerr ("[RX] Erro em %s: %s\n", GST_OBJECT_NAME (msg->src), err->message);
      g_clear_error (&err);
      g_free (dbg);
      g_main_loop_quit (d->loop);
      break;
    }
    case GST_MESSAGE_EOS:
      g_print ("[RX] Fim do fluxo (EOS).\n");
      g_main_loop_quit (d->loop);
      break;
    case GST_MESSAGE_STATE_CHANGED:
      if (GST_MESSAGE_SRC (msg) == GST_OBJECT (d->pipeline)) {
        GstState antigo, novo;
        gst_message_parse_state_changed (msg, &antigo, &novo, NULL);
        g_print ("[RX] Pipeline: %s -> %s\n",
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
  g_print ("\n[RX] Ctrl+C. Estatísticas finais:\n");
  timer_stats (d);
  g_main_loop_quit (d->loop);
  return G_SOURCE_REMOVE;
}

int
main (int argc, char *argv[])
{
  Dados d = { 0 };
  gint porta_audio = argc > 1 ? atoi (argv[1]) : 5000;
  gint porta_video = argc > 2 ? atoi (argv[2]) : 5002;
  guint latencia   = argc > 3 ? (guint) atoi (argv[3]) : 200;

  gst_init (&argc, &argv);

  /* ---------- Ramo de áudio ---------- */
  GstElement *a_src    = criar ("udpsrc",          "a_src");
  d.jb_audio           = criar ("rtpjitterbuffer", "a_jb");
  GstElement *a_depay  = criar ("rtpopusdepay",    "a_depay");
  GstElement *a_dec    = criar ("opusdec",         "a_dec");
  GstElement *a_conv   = criar ("audioconvert",    "a_conv");
  GstElement *a_resamp = criar ("audioresample",   "a_resamp");
  GstElement *a_sink   = criar ("autoaudiosink",   "a_sink");

  /* ---------- Ramo de vídeo ---------- */
  GstElement *v_src    = criar ("udpsrc",          "v_src");
  d.jb_video           = criar ("rtpjitterbuffer", "v_jb");
  GstElement *v_depay  = criar ("rtph264depay",    "v_depay");
  GstElement *v_parse  = criar ("h264parse",       "v_parse");
  GstElement *v_dec    = criar ("avdec_h264",      "v_dec");
  GstElement *v_conv   = criar ("videoconvert",    "v_conv");
  GstElement *v_sink   = criar ("autovideosink",   "v_sink");

  d.pipeline = gst_pipeline_new ("receptor-av");

  if (!d.pipeline || !a_src || !d.jb_audio || !a_depay || !a_dec || !a_conv ||
      !a_resamp || !a_sink || !v_src || !d.jb_video || !v_depay || !v_parse ||
      !v_dec || !v_conv || !v_sink)
    return EXIT_FAILURE;

  /* UDP não leva a descrição do formato: os caps RTP são informados à mão
   * e precisam bater com o transmissor (encoding-name, clock-rate, payload). */
  GstCaps *caps_audio = gst_caps_from_string (
      "application/x-rtp, media=audio, clock-rate=48000, encoding-name=OPUS, payload=96");
  g_object_set (a_src, "port", porta_audio, "caps", caps_audio, NULL);
  gst_caps_unref (caps_audio);

  GstCaps *caps_video = gst_caps_from_string (
      "application/x-rtp, media=video, clock-rate=90000, encoding-name=H264, payload=96");
  g_object_set (v_src, "port", porta_video, "caps", caps_video, NULL);
  gst_caps_unref (caps_video);

  /* Buffer de jitter: segura os pacotes "latencia" ms para reordenar e absorver jitter */
  g_object_set (d.jb_audio, "latency", latencia, "do-lost", TRUE, NULL);
  g_object_set (d.jb_video, "latency", latencia, "do-lost", TRUE, NULL);

  gst_bin_add_many (GST_BIN (d.pipeline),
      a_src, d.jb_audio, a_depay, a_dec, a_conv, a_resamp, a_sink,
      v_src, d.jb_video, v_depay, v_parse, v_dec, v_conv, v_sink, NULL);

  if (!gst_element_link_many (a_src, d.jb_audio, a_depay, a_dec, a_conv, a_resamp, a_sink, NULL) ||
      !gst_element_link_many (v_src, d.jb_video, v_depay, v_parse, v_dec, v_conv, v_sink, NULL)) {
    g_printerr ("Não foi possível ligar os elementos.\n");
    gst_object_unref (d.pipeline);
    return EXIT_FAILURE;
  }

  /* ---------- Execução ---------- */
  d.loop = g_main_loop_new (NULL, FALSE);
  GstBus *bus = gst_element_get_bus (d.pipeline);
  gst_bus_add_watch (bus, bus_call, &d);
  g_unix_signal_add (SIGINT, on_sigint, &d);
  g_timeout_add_seconds (2, timer_stats, &d);

  g_print ("[RX] Áudio na porta %d, vídeo na porta %d, latência %u ms\n",
      porta_audio, porta_video, latencia);

  if (gst_element_set_state (d.pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
    g_printerr ("Não foi possível iniciar a pipeline (porta em uso?).\n");
  } else {
    g_main_loop_run (d.loop);
  }

  gst_element_set_state (d.pipeline, GST_STATE_NULL);
  gst_bus_remove_watch (bus);
  gst_object_unref (bus);
  gst_object_unref (d.pipeline);
  g_main_loop_unref (d.loop);
  return 0;
}
