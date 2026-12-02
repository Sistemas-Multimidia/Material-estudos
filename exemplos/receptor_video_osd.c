/*
 * receptor_video_osd.c - exemplo de estudo: receptor de vídeo H.264/RTP que escreve
 * a qualidade da recepção sobre o próprio vídeo (textoverlay)
 *
 *   udpsrc(caps RTP H264) -> rtpjitterbuffer -> rtph264depay -> h264parse -> avdec_h264
 *         -> videoconvert -> textoverlay -> autovideosink
 *
 * A cada 1 s calcula: pacotes/s, taxa em kbit/s (contando os bytes num pad probe do
 * udpsrc), perdas (stats do jitterbuffer) e jitter médio. Mostra no vídeo e no terminal.
 *
 * Compilar:
 *   gcc receptor_video_osd.c -o receptor_video_osd $(pkg-config --cflags --libs gstreamer-1.0)
 * Uso:
 *   ./receptor_video_osd [porta=5002] [latencia_ms=200]
 */
#include <gst/gst.h>
#include <stdlib.h>

typedef struct {
  GstElement *pipeline;
  GstElement *jitterbuffer;
  GstElement *overlay;
  GMainLoop  *loop;
  guint64     bytes;      /* bytes recebidos no último segundo */
  guint64     pacotes;    /* pacotes recebidos no último segundo */
} Dados;

/* Probe de buffer no src do udpsrc: cada buffer é um pacote UDP que chegou */
static GstPadProbeReturn
contar_pacotes (GstPad *pad, GstPadProbeInfo *info, gpointer user_data)
{
  Dados *d = user_data;
  d->bytes += gst_buffer_get_size (GST_PAD_PROBE_INFO_BUFFER (info));
  d->pacotes++;
  return GST_PAD_PROBE_OK;
}

static gboolean
atualizar_osd (gpointer user_data)
{
  Dados *d = user_data;
  GstStructure *stats = NULL;
  guint64 pushed = 0, lost = 0, jitter_ns = 0;

  g_object_get (d->jitterbuffer, "stats", &stats, NULL);
  if (stats) {
    gst_structure_get_uint64 (stats, "num-pushed", &pushed);
    gst_structure_get_uint64 (stats, "num-lost",   &lost);
    gst_structure_get_uint64 (stats, "avg-jitter", &jitter_ns);
    gst_structure_free (stats);
  }

  gdouble perda = (pushed + lost) ? 100.0 * lost / (pushed + lost) : 0.0;
  gchar *texto = g_strdup_printf ("%" G_GUINT64_FORMAT " pac/s  %.0f kbit/s\n"
      "perdidos: %" G_GUINT64_FORMAT " (%.1f%%)  jitter: %.1f ms",
      d->pacotes, d->bytes * 8 / 1000.0, lost, perda, jitter_ns / 1e6);

  g_object_set (d->overlay, "text", texto, NULL);
  g_print ("[OSD] %s\n", texto);
  g_free (texto);

  d->bytes = 0;
  d->pacotes = 0;
  return G_SOURCE_CONTINUE;
}

static gboolean
bus_call (GstBus *bus, GstMessage *msg, gpointer user_data)
{
  Dados *d = user_data;

  if (GST_MESSAGE_TYPE (msg) == GST_MESSAGE_ERROR) {
    GError *err = NULL;
    gst_message_parse_error (msg, &err, NULL);
    g_printerr ("[RX] Erro em %s: %s\n", GST_OBJECT_NAME (msg->src), err->message);
    g_clear_error (&err);
    g_main_loop_quit (d->loop);
  } else if (GST_MESSAGE_TYPE (msg) == GST_MESSAGE_EOS) {
    g_main_loop_quit (d->loop);
  }
  return TRUE;
}

int
main (int argc, char *argv[])
{
  Dados d = { 0 };
  gint porta     = argc > 1 ? atoi (argv[1]) : 5002;
  guint latencia = argc > 2 ? (guint) atoi (argv[2]) : 200;

  gst_init (&argc, &argv);

  GstElement *src    = gst_element_factory_make ("udpsrc",          "udp_src");
  d.jitterbuffer     = gst_element_factory_make ("rtpjitterbuffer", "jitterbuffer");
  GstElement *depay  = gst_element_factory_make ("rtph264depay",    "depay");
  GstElement *parse  = gst_element_factory_make ("h264parse",       "parse");
  GstElement *dec    = gst_element_factory_make ("avdec_h264",      "dec");
  GstElement *conv   = gst_element_factory_make ("videoconvert",    "conv");
  d.overlay          = gst_element_factory_make ("textoverlay",     "overlay");
  GstElement *sink   = gst_element_factory_make ("autovideosink",   "sink");
  d.pipeline = gst_pipeline_new ("receptor-video-osd");

  if (!d.pipeline || !src || !d.jitterbuffer || !depay || !parse || !dec || !conv ||
      !d.overlay || !sink) {
    g_printerr ("Nem todos os elementos puderam ser criados.\n");
    return EXIT_FAILURE;
  }

  GstCaps *caps = gst_caps_from_string (
      "application/x-rtp, media=video, clock-rate=90000, encoding-name=H264, payload=96");
  g_object_set (src, "port", porta, "caps", caps, NULL);
  gst_caps_unref (caps);
  g_object_set (d.jitterbuffer, "latency", latencia, "do-lost", TRUE, NULL);

  /* Texto no canto superior esquerdo */
  g_object_set (d.overlay, "text", "aguardando...", "font-desc", "Sans 14", NULL);
  gst_util_set_object_arg (G_OBJECT (d.overlay), "valignment", "top");
  gst_util_set_object_arg (G_OBJECT (d.overlay), "halignment", "left");

  gst_bin_add_many (GST_BIN (d.pipeline), src, d.jitterbuffer, depay, parse, dec,
      conv, d.overlay, sink, NULL);
  if (!gst_element_link_many (src, d.jitterbuffer, depay, parse, dec, conv,
          d.overlay, sink, NULL)) {
    g_printerr ("Elementos não puderam ser ligados.\n");
    gst_object_unref (d.pipeline);
    return EXIT_FAILURE;
  }

  GstPad *pad = gst_element_get_static_pad (src, "src");
  gst_pad_add_probe (pad, GST_PAD_PROBE_TYPE_BUFFER, contar_pacotes, &d, NULL);
  gst_object_unref (pad);

  d.loop = g_main_loop_new (NULL, FALSE);
  GstBus *bus = gst_element_get_bus (d.pipeline);
  gst_bus_add_watch (bus, bus_call, &d);
  g_timeout_add_seconds (1, atualizar_osd, &d);

  g_print ("[RX] Vídeo na porta %d, latência %u ms\n", porta, latencia);
  gst_element_set_state (d.pipeline, GST_STATE_PLAYING);
  g_main_loop_run (d.loop);

  gst_element_set_state (d.pipeline, GST_STATE_NULL);
  gst_bus_remove_watch (bus);
  gst_object_unref (bus);
  gst_object_unref (d.pipeline);
  g_main_loop_unref (d.loop);
  return 0;
}
