/* GLIB - Library of useful routines for C programming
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

/* Private, Windows-only helpers for working with locale names. */

#ifndef __G_WIN32_LOCALE_H__
#define __G_WIN32_LOCALE_H__

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <stdbool.h>
#include <wchar.h>

/* See the documentation of each function in gwin32locale.c */

char *g_win32_locale_name_to_posix (const wchar_t *bcp47);

bool g_win32_locale_name_from_crt (const char *crt_name,
                                   wchar_t     out[LOCALE_NAME_MAX_LENGTH]);

bool g_win32_locale_crt_name (int     category,
                              wchar_t out[LOCALE_NAME_MAX_LENGTH]);

bool g_win32_locale_get_user_default_locale_name (wchar_t out[LOCALE_NAME_MAX_LENGTH]);

#endif /* _WIN32 */

#endif /* __G_WIN32_LOCALE_H__ */
