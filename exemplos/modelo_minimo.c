/*
 * modelo_minimo.c - esqueleto mínimo de uma aplicação GStreamer em C
 *
 * Os 6 passos de toda aplicação:
 *   1. gst_init
 *   2. criar elementos (gst_element_factory_make) e a pipeline
 *   3. configurar propriedades (g_object_set)
 *   4. adicionar na pipeline (gst_bin_add_many) e ligar (gst_element_link_many)
 *   5. PLAYING e esperar mensagem de ERRO ou EOS no bus
 *   6. NULL e liberar memória (gst_object_unref)
 *
 * Pipeline deste exemplo (equivale a):
 *   gst-launch-1.0 videotestsrc pattern=ball num-buffers=150 ! videoconvert ! autovideosink
 *
 * Compilar:
 *   gcc modelo_minimo.c -o modelo_minimo $(pkg-config --cflags --libs gstreamer-1.0)
 */
#include <gst/gst.h>

int
main (int argc, char *argv[])
{
  GstElement *pipeline, *fonte, *conversor, *saida;
  GstBus *bus;
  GstMessage *msg;

  /* 1. Inicializa o GStreamer */
  gst_init (&argc, &argv);

  /* 2. Cria os elementos: ("nome da fábrica", "apelido") */
  fonte     = gst_element_factory_make ("videotestsrc",  "fonte");
  conversor = gst_element_factory_make ("videoconvert",  "conversor");
  saida     = gst_element_factory_make ("autovideosink", "saida");
  pipeline  = gst_pipeline_new ("minha-pipeline");

  if (!pipeline || !fonte || !conversor || !saida) {
    g_printerr ("Algum elemento não pôde ser criado.\n");
    return -1;
  }

  /* 3. Propriedades: mesmo que "pattern=ball num-buffers=150" no gst-launch */
  gst_util_set_object_arg (G_OBJECT (fonte), "pattern", "ball");
  g_object_set (fonte, "num-buffers", 150, NULL);

  /* 4. Adiciona e liga (equivale aos "!") */
  gst_bin_add_many (GST_BIN (pipeline), fonte, conversor, saida, NULL);
  if (!gst_element_link_many (fonte, conversor, saida, NULL)) {
    g_printerr ("Elementos não puderam ser ligados.\n");
    gst_object_unref (pipeline);
    return -1;
  }

  /* 5. Começa a tocar e bloqueia até ERRO ou fim do fluxo */
  if (gst_element_set_state (pipeline, GST_STATE_PLAYING) == GST_STATE_CHANGE_FAILURE) {
    g_printerr ("Não foi possível iniciar a pipeline.\n");
    gst_object_unref (pipeline);
    return -1;
  }

  bus = gst_element_get_bus (pipeline);
  msg = gst_bus_timed_pop_filtered (bus, GST_CLOCK_TIME_NONE,
      GST_MESSAGE_ERROR | GST_MESSAGE_EOS);

  if (msg && GST_MESSAGE_TYPE (msg) == GST_MESSAGE_ERROR) {
    GError *err = NULL;
    gchar *dbg = NULL;
    gst_message_parse_error (msg, &err, &dbg);
    g_printerr ("Erro em %s: %s\n", GST_OBJECT_NAME (msg->src), err->message);
    g_clear_error (&err);
    g_free (dbg);
  } else if (msg) {
    g_print ("Fim do fluxo (EOS).\n");
  }

  /* 6. Libera tudo */
  if (msg)
    gst_message_unref (msg);
  gst_object_unref (bus);
  gst_element_set_state (pipeline, GST_STATE_NULL);
  gst_object_unref (pipeline);
  return 0;
}
