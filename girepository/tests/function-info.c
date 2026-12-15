/*
 * Copyright 2024 Philip Chimento
 * Copyright 2024 GNOME Foundation, Inc.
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
 *
 * Author: Philip Withnall <pwithnall@gnome.org>
 */

#include "girepository.h"
#include "girffi.h"
#include "glib.h"
#include "test-common.h"

static void
test_function_info_invoker (RepositoryFixture *fx,
                            const void        *unused)
{
  GIFunctionInfo *function_info = NULL;
  GIFunctionInvoker invoker;
  GError *local_error = NULL;

  g_test_summary ("Test preparing a function invoker");

  function_info = GI_FUNCTION_INFO (gi_repository_find_by_name (fx->repository, "GLib", "get_locale_variants"));
  g_assert_nonnull (function_info);

  gi_function_info_prep_invoker (function_info, &invoker, &local_error);
  g_assert_no_error (local_error);

  gi_function_invoker_clear (&invoker);
  g_clear_pointer (&function_info, gi_base_info_unref);
}

static void
test_function_info_get_property_non_property (RepositoryFixture *fx,
                                              const void        *unused)
{
  GIObjectInfo *object_info = NULL;
  GIFunctionInfo *function_info = NULL;
  GIPropertyInfo *property_info = NULL;

  object_info = GI_OBJECT_INFO (gi_repository_find_by_name (fx->repository, "Gio", "Application"));
  g_assert_nonnull (object_info);
  function_info = GI_FUNCTION_INFO (gi_object_info_find_method (object_info, "activate"));
  g_assert_nonnull (function_info);

  property_info = GI_PROPERTY_INFO (gi_function_info_get_property (function_info));
  g_assert_null (property_info);

  g_clear_pointer (&object_info, gi_base_info_unref);
  g_clear_pointer (&function_info, gi_base_info_unref);

  object_info = GI_OBJECT_INFO (gi_repository_find_by_name (fx->repository, "Gio", "NativeSocketAddress"));
  g_assert_nonnull (object_info);
  function_info = GI_FUNCTION_INFO (gi_object_info_find_method (object_info, "new"));
  g_assert_nonnull (function_info);

  property_info = GI_PROPERTY_INFO (gi_function_info_get_property (function_info));
  g_assert_null (property_info);

  g_clear_pointer (&object_info, gi_base_info_unref);
  g_clear_pointer (&function_info, gi_base_info_unref);
}

static void
test_function_info_get_property (RepositoryFixture *fx,
                                 const void        *unused)
{
  GIObjectInfo *object_info = NULL;
  GIFunctionInfo *function_info = NULL;
  GIPropertyInfo *property_info = NULL;
  const char* property = NULL;

  object_info = GI_OBJECT_INFO (gi_repository_find_by_name (fx->repository, "Gio", "Application"));
  g_assert_nonnull (object_info);
  function_info = GI_FUNCTION_INFO (gi_object_info_find_method (object_info, "get_is_remote"));
  g_assert_nonnull (function_info);

  property_info = GI_PROPERTY_INFO (gi_function_info_get_property (function_info));
  g_assert_nonnull (property_info);

  property = gi_base_info_get_name (GI_BASE_INFO (property_info));
  g_assert_cmpstr (property, ==, "is-remote");

  g_clear_pointer (&object_info, gi_base_info_unref);
  g_clear_pointer (&function_info, gi_base_info_unref);
  g_clear_pointer (&property_info, gi_base_info_unref);
}

int
main (int   argc,
      char *argv[])
{
  repository_init (&argc, &argv);

  ADD_REPOSITORY_TEST ("/function-info/invoker", test_function_info_invoker, &typelib_load_spec_glib);
  ADD_REPOSITORY_TEST ("/function-info/get-property", test_function_info_get_property, &typelib_load_spec_gio);
  ADD_REPOSITORY_TEST ("/function-info/get-property-non-property", test_function_info_get_property_non_property, &typelib_load_spec_gio);

  return g_test_run ();
}
