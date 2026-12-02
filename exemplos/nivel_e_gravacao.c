/*
 * nivel_e_gravacao.c - exemplo de estudo: medidor de nível (level) + tee gravando WAV
 *
 *   audiotestsrc -> audioconvert -> level -> tee -> queue -> audioconvert -> autoaudiosink
 *                                              -> queue -> audioconvert -> wavenc -> filesink
 *
 * Usa gst_parse_launch (a pipeline escrita como no gst-launch) para ficar curto.
 * Ctrl+C manda EOS, para o wavenc fechar o cabeçalho do arquivo corretamente.
 *
 * Compilar:
 *   gcc nivel_e_gravacao.c -o nivel_e_gravacao $(pkg-config --cflags --libs gstreamer-1.0)
 */
#include <gst/gst.h>
#include <glib-unix.h>
#include <signal.h>

static GMainLoop  *loop;
static GstElement *pipeline;

static gboolean
bus_call (GstBus *bus, GstMessage *msg, gpointer user_data)
{
  switch (GST_MESSAGE_TYPE (msg)) {
    case GST_MESSAGE_ELEMENT: {
      const GstStructure *s = gst_message_get_structure (msg);
      if (gst_structure_has_name (s, "level")) {
        /* "rms" é uma lista com um valor em dB por canal */
        const GValue *valor = gst_structure_get_value (s, "rms");
        GValueArray *rms = g_value_get_boxed (valor);
        gdouble db = g_value_get_double (g_value_array_get_nth (rms, 0));
        g_print ("[LEVEL] %.1f dB %s\n", db, db < -40.0 ? "(sem sinal)" : "");
      }
      break;
    }
    case GST_MESSAGE_ERROR: {
      GError *err = NULL;
      gst_message_parse_error (msg, &err, NULL);
      g_printerr ("Erro em %s: %s\n", GST_OBJECT_NAME (msg->src), err->message);
      g_clear_error (&err);
      g_main_loop_quit (loop);
      break;
    }
    case GST_MESSAGE_EOS:
      g_print ("EOS recebido, arquivo fechado.\n");
      g_main_loop_quit (loop);
      break;
    default:
      break;
  }
  return TRUE;
}

static gboolean
on_sigint (gpointer user_data)
{
  g_print ("\nCtrl+C: enviando EOS...\n");
  gst_element_send_event (pipeline, gst_event_new_eos ());
  return G_SOURCE_REMOVE;
}

int
main (int argc, char *argv[])
{
  GError *erro = NULL;

  gst_init (&argc, &argv);

  pipeline = gst_parse_launch (
      "audiotestsrc is-live=true volume=0.3 ! audioconvert "
      "! level interval=500000000 post-messages=true ! tee name=t "
      "t. ! queue ! audioconvert ! autoaudiosink "
      "t. ! queue ! audioconvert ! wavenc ! filesink location=gravado.wav",
      &erro);
  if (!pipeline) {
    g_printerr ("Pipeline inválida: %s\n", erro->message);
    g_clear_error (&erro);
    return -1;
  }

  loop = g_main_loop_new (NULL, FALSE);
  GstBus *bus = gst_element_get_bus (pipeline);
  gst_bus_add_watch (bus, bus_call, NULL);
  g_unix_signal_add (SIGINT, on_sigint, NULL);

  gst_element_set_state (pipeline, GST_STATE_PLAYING);
  g_main_loop_run (loop);

  gst_element_set_state (pipeline, GST_STATE_NULL);
  gst_object_unref (bus);
  gst_object_unref (pipeline);
  g_main_loop_unref (loop);
  return 0;
}
