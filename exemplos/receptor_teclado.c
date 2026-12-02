/*
 * receptor_teclado.c - exemplo de estudo: receptor de áudio RTP controlado pelo teclado
 *
 * Mesmo formato do transmissor.c da aula (L16, 44100 Hz, estéreo, PT 96).
 *
 *   udpsrc(caps RTP L16) -> rtpjitterbuffer -> rtpL16depay -> queue -> audioconvert
 *         -> volume -> audioresample -> autoaudiosink
 *
 * Comandos (digite e aperte Enter), sem parar o áudio:
 *   +  / -   volume +0.1 / -0.1 (limite 0.0 a 2.0)
 *   m        liga/desliga o mudo
 *   l N      muda a latência do jitterbuffer para N ms
 *   s        mostra as estatísticas do jitterbuffer
 *   q        encerra
 *
 * Compilar:
 *   gcc receptor_teclado.c -o receptor_teclado $(pkg-config --cflags --libs gstreamer-1.0)
 * Uso:
 *   ./receptor_teclado [porta=5000] [latencia_ms=200]
 */
#include <gst/gst.h>
#include <stdlib.h>

typedef struct {
  GstElement *pipeline;
  GstElement *jitterbuffer;
  GstElement *volume;
  GMainLoop  *loop;
} Dados;

static void
mostrar_stats (Dados *d)
{
  GstStructure *stats = NULL;
  guint64 pushed = 0, lost = 0, late = 0;

  g_object_get (d->jitterbuffer, "stats", &stats, NULL);
  if (!stats)
    return;
  gst_structure_get_uint64 (stats, "num-pushed", &pushed);
  gst_structure_get_uint64 (stats, "num-lost",   &lost);
  gst_structure_get_uint64 (stats, "num-late",   &late);
  g_print ("[STATS] recebidos=%" G_GUINT64_FORMAT "  perdidos=%" G_GUINT64_FORMAT
           "  atrasados=%" G_GUINT64_FORMAT "\n", pushed, lost, late);
  gst_structure_free (stats);
}

static void
mostrar_volume (Dados *d)
{
  gdouble vol;
  gboolean mudo;
  g_object_get (d->volume, "volume", &vol, "mute", &mudo, NULL);
  g_print ("[VOL] %.1f (mudo: %s)\n", vol, mudo ? "sim" : "não");
}

/* Chamada pelo GMainLoop sempre que chega uma linha no teclado (stdin) */
static gboolean
ler_teclado (GIOChannel *canal, GIOCondition cond, gpointer user_data)
{
  Dados *d = user_data;
  gchar *linha = NULL;

  if (g_io_channel_read_line (canal, &linha, NULL, NULL, NULL) != G_IO_STATUS_NORMAL) {
    g_main_loop_quit (d->loop);     /* stdin fechou */
    return G_SOURCE_REMOVE;
  }
  g_strstrip (linha);

  if (g_strcmp0 (linha, "+") == 0 || g_strcmp0 (linha, "-") == 0) {
    gdouble vol;
    g_object_get (d->volume, "volume", &vol, NULL);
    vol += (linha[0] == '+') ? 0.1 : -0.1;
    g_object_set (d->volume, "volume", CLAMP (vol, 0.0, 2.0), NULL);
    mostrar_volume (d);
  } else if (g_strcmp0 (linha, "m") == 0) {
    gboolean mudo;
    g_object_get (d->volume, "mute", &mudo, NULL);
    g_object_set (d->volume, "mute", !mudo, NULL);
    mostrar_volume (d);
  } else if (linha[0] == 'l') {
    guint lat = (guint) atoi (linha + 1);
    g_object_set (d->jitterbuffer, "latency", lat, NULL);
    g_print ("[RX] latência do jitterbuffer = %u ms\n", lat);
  } else if (g_strcmp0 (linha, "s") == 0) {
    mostrar_stats (d);
  } else if (g_strcmp0 (linha, "q") == 0) {
    g_main_loop_quit (d->loop);
  } else if (linha[0] != '\0') {
    g_print ("Comandos: + - m s q, ou l <ms>\n");
  }

  g_free (linha);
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
  gint porta     = argc > 1 ? atoi (argv[1]) : 5000;
  guint latencia = argc > 2 ? (guint) atoi (argv[2]) : 200;

  gst_init (&argc, &argv);

  GstElement *src     = gst_element_factory_make ("udpsrc",          "udp_src");
  d.jitterbuffer      = gst_element_factory_make ("rtpjitterbuffer", "jitterbuffer");
  GstElement *depay   = gst_element_factory_make ("rtpL16depay",     "depay");
  GstElement *queue   = gst_element_factory_make ("queue",           "queue");
  GstElement *conv    = gst_element_factory_make ("audioconvert",    "conv");
  d.volume            = gst_element_factory_make ("volume",          "volume");
  GstElement *resamp  = gst_element_factory_make ("audioresample",   "resamp");
  GstElement *sink    = gst_element_factory_make ("autoaudiosink",   "sink");
  d.pipeline = gst_pipeline_new ("receptor-teclado");

  if (!d.pipeline || !src || !d.jitterbuffer || !depay || !queue || !conv ||
      !d.volume || !resamp || !sink) {
    g_printerr ("Nem todos os elementos puderam ser criados.\n");
    return EXIT_FAILURE;
  }

  GstCaps *caps = gst_caps_from_string ("application/x-rtp, media=audio, clock-rate=44100, "
      "encoding-name=L16, encoding-params=(string)2, channels=2, payload=96");
  g_object_set (src, "port", porta, "caps", caps, NULL);
  gst_caps_unref (caps);
  g_object_set (d.jitterbuffer, "latency", latencia, NULL);

  gst_bin_add_many (GST_BIN (d.pipeline), src, d.jitterbuffer, depay, queue, conv,
      d.volume, resamp, sink, NULL);
  if (!gst_element_link_many (src, d.jitterbuffer, depay, queue, conv, d.volume,
          resamp, sink, NULL)) {
    g_printerr ("Elementos não puderam ser ligados.\n");
    gst_object_unref (d.pipeline);
    return EXIT_FAILURE;
  }

  d.loop = g_main_loop_new (NULL, FALSE);
  GstBus *bus = gst_element_get_bus (d.pipeline);
  gst_bus_add_watch (bus, bus_call, &d);

  /* Teclado: o GMainLoop avisa quando o stdin tem uma linha para ler */
  GIOChannel *teclado = g_io_channel_unix_new (0);
  g_io_add_watch (teclado, G_IO_IN | G_IO_HUP, ler_teclado, &d);

  g_print ("[RX] Porta %d, latência %u ms. Comandos: + - m s q, ou l <ms>\n", porta, latencia);
  gst_element_set_state (d.pipeline, GST_STATE_PLAYING);
  g_main_loop_run (d.loop);

  gst_element_set_state (d.pipeline, GST_STATE_NULL);
  g_io_channel_unref (teclado);
  gst_bus_remove_watch (bus);
  gst_object_unref (bus);
  gst_object_unref (d.pipeline);
  g_main_loop_unref (d.loop);
  return 0;
}
