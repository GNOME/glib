/* GIO - GLib Input, Output and Streaming Library
 *
 * Copyright (C) 2026 Dimitriy Ryazantcev
 *
 * SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General
 * Public License along with this library; if not, see <http://www.gnu.org/licenses/>.
 */

#include <gio/gio.h>
#include <glib/gstdio.h>

#ifdef G_OS_WIN32
#include <shlobj.h>
#endif

#define GIO_COMPILATION 1
#include "../gdbusauthmechanism.h"

static gboolean
server_connection_cb (GDBusServer     *server,
                      GDBusConnection *connection,
                      gpointer         user_data)
{
  GDBusConnection **accepted = user_data;

  *accepted = g_object_ref (connection);

  return TRUE;
}

static void
async_result_cb (GObject      *source_object,
                 GAsyncResult *res,
                 gpointer      user_data)
{
  GAsyncResult **result = user_data;

  g_assert_null (*result);
  *result = g_object_ref (res);
  g_main_context_wakeup (g_main_context_get_thread_default ());
}

/* The type of the mechanism is registered when a connection is made */
static GType
get_sha1_mechanism_type (void)
{
  GDBusServer *server;
  GDBusConnection *accepted = NULL, *connected;
  GAsyncResult *connect_result = NULL;
  gchar *guid = g_dbus_generate_guid ();
  GError *error = NULL;
  GType type;

  server = g_dbus_server_new_sync ("tcp:host=127.0.0.1", G_DBUS_SERVER_FLAGS_NONE,
                                   guid, NULL, NULL, &error);
  g_assert_no_error (error);
  g_signal_connect (server, "new-connection", G_CALLBACK (server_connection_cb), &accepted);
  g_dbus_server_start (server);

  g_dbus_connection_new_for_address (g_dbus_server_get_client_address (server),
                                     G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT,
                                     NULL, NULL, async_result_cb, &connect_result);

  while (accepted == NULL || connect_result == NULL)
    g_main_context_iteration (NULL, TRUE);

  connected = g_dbus_connection_new_for_address_finish (connect_result, &error);
  g_assert_no_error (error);
  g_clear_object (&connect_result);

  g_dbus_connection_close_sync (connected, NULL, NULL);
  g_dbus_connection_close_sync (accepted, NULL, NULL);
  g_object_unref (connected);
  g_object_unref (accepted);
  g_dbus_server_stop (server);
  g_object_unref (server);

  type = g_type_from_name ("GDBusAuthMechanismSha1");
  g_free (guid);

  return type;
}

/* A server asks for a challenge, which adds an entry to the keyring, and a
 * client looks the entry up.  Returns the state of the client.
 */
static GDBusAuthMechanismState
authenticate (void)
{
  GType type = get_sha1_mechanism_type ();
  GDBusAuthMechanism *server, *client;
  GDBusAuthMechanismClass *server_class, *client_class;
  GDBusAuthMechanismState state;
  gchar *response, *challenge, *answer;
  gsize response_length = 0, challenge_length = 0, answer_length = 0;

  g_assert_cmpuint (type, !=, 0);

  server = g_object_new (type, NULL);
  client = g_object_new (type, NULL);
  server_class = G_DBUS_AUTH_MECHANISM_GET_CLASS (server);
  client_class = G_DBUS_AUTH_MECHANISM_GET_CLASS (client);

  response = client_class->client_initiate (client, G_DBUS_CONNECTION_FLAGS_AUTHENTICATION_CLIENT,
                                            &response_length);
  server_class->server_initiate (server, response, response_length);
  g_assert_cmpint (server_class->server_get_state (server), ==,
                   G_DBUS_AUTH_MECHANISM_STATE_HAVE_DATA_TO_SEND);

  challenge = server_class->server_data_send (server, &challenge_length);
  g_assert_nonnull (challenge);
  g_assert_cmpint (server_class->server_get_state (server), ==,
                   G_DBUS_AUTH_MECHANISM_STATE_WAITING_FOR_DATA);

  client_class->client_data_receive (client, challenge, challenge_length);
  state = client_class->client_get_state (client);

  if (state == G_DBUS_AUTH_MECHANISM_STATE_HAVE_DATA_TO_SEND)
    {
      answer = client_class->client_data_send (client, &answer_length);
      g_free (answer);
    }

  server_class->server_shutdown (server);
  client_class->client_shutdown (client);
  g_object_unref (server);
  g_object_unref (client);
  g_free (response);
  g_free (challenge);

  return state;
}

/* On Unix the keyring is in the home directory. On Windows it is in the
 * profile folder, and not in g_get_home_dir(), which can be $HOME (as MSYS2
 * sets it). The keyring in the profile folder is made if it is not there, as
 * every use of GDBus does, and left, as other programs can be using it.
 */
static void
test_keyring_default (void)
{
  gchar *keyrings, *file, *home_keyrings;
  gboolean found;
#ifdef G_OS_WIN32
  wchar_t *wprofile = NULL;
  gchar *profile;
#endif

  g_test_summary ("Where the keyring is when no directory is given");

  g_unsetenv ("G_DBUS_COOKIE_SHA1_KEYRING_DIR");

  home_keyrings = g_build_filename (g_get_home_dir (), ".dbus-keyrings", NULL);
#ifdef G_OS_WIN32
  g_assert_true (SUCCEEDED (SHGetKnownFolderPath (&FOLDERID_Profile, 0, NULL, &wprofile)));
  profile = g_utf16_to_utf8 ((const gunichar2 *) wprofile, -1, NULL, NULL, NULL);
  CoTaskMemFree (wprofile);
  g_assert_nonnull (profile);
  keyrings = g_build_filename (profile, ".dbus-keyrings", NULL);
  g_free (profile);
#else
  keyrings = g_strdup (home_keyrings);
#endif
  file = g_build_filename (keyrings, "org_gtk_gdbus_general", NULL);

  g_assert_cmpint (authenticate (), ==, G_DBUS_AUTH_MECHANISM_STATE_HAVE_DATA_TO_SEND);

  found = g_file_test (file, G_FILE_TEST_IS_REGULAR);
#ifdef G_OS_WIN32
  g_assert_false (g_file_test (home_keyrings, G_FILE_TEST_EXISTS));
#else
  /* Clean up before the assertion, which would skip it */
  g_remove (file);
  g_rmdir (keyrings);
#endif
  g_assert_true (found);

  g_free (file);
  g_free (keyrings);
  g_free (home_keyrings);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);

  g_test_add_func ("/gdbus/keyring-home/default", test_keyring_default);

  return g_test_run ();
}
