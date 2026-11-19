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

#include "config.h"

#include <windows.h>

#include <locale.h>
#include <string.h>

#include <glib.h>
#include <glib/gwin32locale.h>

/* ---- g_win32_locale_name_to_posix -------------------------------------- */

static void
test_to_posix (void)
{
  static const struct
  {
    const char *bcp47;
    const char *expected;
  } tests[] = {
    { "de", "de" },
    { "de-DE", "de_DE" },
    { "en-GB", "en_GB" },
    { "fil-PH", "fil_PH" },
    { "es-419", "es_419" },
    { "zh-CN", "zh_CN" },
    { "zh-Hans-CN", "zh_CN" },
    { "az-Latn-AZ", "az_AZ@latin" },
    { "az-Cyrl-AZ", "az_AZ@cyrillic" },
    { "uz-Latn-UZ", "uz_UZ@latin" },
    { "uz-Cyrl-UZ", "uz_UZ@cyrillic" },
    { "sr-Latn-RS", "sr_RS@latin" },
    { "sr-Cyrl-RS", "sr_RS" },
    { "sr-Latn", "sr@latin" },
    /* a script that is not one of the three that glib tells apart; keyboard
     * layouts use such tags, e.g. Gothic */
    { "got-Goth", "got" },
    { "got-Goth-DE", "got_DE" },
    { "jv-Java", "jv" },
    { "jv-Java-ID", "jv_ID" },
    { "jv-Latn-ID", "jv_ID" },
    { "zgh-Tfng", "zgh" },
    { "zgh-Tfng-MA", "zgh_MA" },
    { "nqo", "nqo" },
    { "nqo-GN", "nqo_GN" },
    /* alternate sort order and variants are dropped */
    { "de-DE_phoneb", "de_DE" },
    { "ca-ES-valencia", "ca_ES@valencia" },
    /* a variant has 5 to 8 characters, or 4 starting with a digit */
    { "de-1901", "de" },
    { "en-1234", "en" },
    { "ca-ES-vale", "C" },
    { "ca-ES-valencia1", "C" },
    { "ca-valencia", "ca@valencia" },
    { "sr-Latn-419", "sr_419@latin" },
    { "en-US-u-ca-gregory", "en_US" },
    /* case is normalised */
    { "DE-de", "de_DE" },
    /* not locale names */
    { "", "C" },
    { "x", "C" },
    { "1234", "C" },
    { "d3-DE", "C" },
    /* malformed tags are not locales of another meaning */
    { "de--DE", "C" },
    { "de-DE-", "C" },
    { "de-@", "C" },
    { "en-12", "C" },
    { "de-DE-DE", "C" },
    /* extensions and the private use need a subtag, and may not be repeated */
    { "en-US-u", "C" },
    { "en-US-x", "C" },
    { "en-US-u-x-foo", "C" },
    { "en-US-u-ca-gregory-u-co-phonebk", "C" },
    { "en-US-u-ca-gregory-x-foo", "en_US" },
    { "en-US-x-a-b-c", "en_US" },
    { "ca-ES-valencia-@@", "C" },
    { "ca-ES-valencia-x-foo", "ca_ES@valencia" },
    { "en-GB-oed", "C" },
    { "i-klingon", "C" },
    /* the extended language subtag is the language */
    { "zh-yue-HK", "yue_HK" },
    /* only the first extended language subtag counts */
    { "zh-yue-cmn-HK", "yue_HK" },
    { "ar-arb", "arb" },
    { "de-1901-1996", "de" },
  };
  gsize i;
  char *null_posix;

  for (i = 0; i < G_N_ELEMENTS (tests); i++)
    {
      wchar_t *wide = (wchar_t *) g_utf8_to_utf16 (tests[i].bcp47, -1, NULL, NULL, NULL);
      char *posix = g_win32_locale_name_to_posix (wide);

      g_assert_nonnull (wide);
      g_test_message ("%s", tests[i].bcp47);
      g_assert_cmpstr (posix, ==, tests[i].expected);

      g_free (posix);
      g_free (wide);
    }

  null_posix = g_win32_locale_name_to_posix (NULL);
  g_assert_cmpstr (null_posix, ==, "C");
  g_free (null_posix);
}

/* The way g_win32_getlocale() converted the locale of a thread, before it
 * followed the C runtime, for comparison. */
static char *
reference_getlocale (LCID lcid)
{
  LANGID langid;
  gint primary, sub;
  WCHAR iso639[10];
  WCHAR iso3166[10];
  const gchar *script = NULL;
  gchar *iso639_utf8;
  gchar *iso3166_utf8;
  gchar *result;

  if (!GetLocaleInfoW (lcid, LOCALE_SISO639LANGNAME, iso639, G_N_ELEMENTS (iso639)) ||
      !GetLocaleInfoW (lcid, LOCALE_SISO3166CTRYNAME, iso3166, G_N_ELEMENTS (iso3166)))
    return g_strdup ("C");

  langid = LANGIDFROMLCID (lcid);
  primary = PRIMARYLANGID (langid);
  sub = SUBLANGID (langid);

  switch (primary)
    {
    case LANG_AZERI:
      if (sub == SUBLANG_AZERI_LATIN)
        script = "@latin";
      else if (sub == SUBLANG_AZERI_CYRILLIC)
        script = "@cyrillic";
      break;
    case LANG_SERBIAN:
      if (sub == SUBLANG_SERBIAN_LATIN ||
          sub == SUBLANG_SERBIAN_BOSNIA_HERZEGOVINA_LATIN)
        script = "@latin";
      break;
    case LANG_UZBEK:
      if (sub == SUBLANG_UZBEK_LATIN)
        script = "@latin";
      else if (sub == SUBLANG_UZBEK_CYRILLIC)
        script = "@cyrillic";
      break;
    }

  iso639_utf8 = g_utf16_to_utf8 (iso639, -1, NULL, NULL, NULL);
  iso3166_utf8 = g_utf16_to_utf8 (iso3166, -1, NULL, NULL, NULL);
  result = g_strconcat (iso639_utf8, "_", iso3166_utf8, script, NULL);
  g_free (iso3166_utf8);
  g_free (iso639_utf8);

  return result;
}

typedef struct
{
  guint n_compared;
  guint n_skipped;
  GString *differences;  /* unexpected ones */
  GString *expected_differences;
} CompareData;

static BOOL CALLBACK
compare_cb (LPWSTR name,
            DWORD  flags,
            LPARAM lparam)
{
  CompareData *data = (CompareData *) lparam;
  LCID lcid = LocaleNameToLCID (name, 0);
  wchar_t round_trip[LOCALE_NAME_MAX_LENGTH];
  char *utf8_name;
  char *expected;
  char *actual;

  /* Locales that have no LCID of their own cannot be expressed with the
   * old interface, which is the point of the new one. */
  if (lcid == 0 ||
      LANGIDFROMLCID (lcid) == LOCALE_CUSTOM_UNSPECIFIED ||
      LANGIDFROMLCID (lcid) == LOCALE_CUSTOM_DEFAULT ||
      LANGIDFROMLCID (lcid) == LOCALE_CUSTOM_UI_DEFAULT ||
      LCIDToLocaleName (lcid, round_trip, G_N_ELEMENTS (round_trip), 0) <= 1 ||
      _wcsicmp (round_trip, name) != 0)
    {
      data->n_skipped++;
      return TRUE;
    }

  utf8_name = g_utf16_to_utf8 ((const gunichar2 *) name, -1, NULL, NULL, NULL);
  expected = reference_getlocale (lcid);
  actual = g_win32_locale_name_to_posix (name);

  if (g_strcmp0 (expected, "C") == 0)
    {
      data->n_skipped++;
    }
  else if (g_strcmp0 (expected, actual) == 0)
    {
      data->n_compared++;
    }
  else if (g_str_equal (utf8_name, "ca-ES-valencia") &&
           g_str_equal (actual, "ca_ES@valencia"))
    {
      /* The old code had no variants, but there are translations */
      data->n_compared++;
      g_string_append_printf (data->expected_differences, " %s:%s->%s",
                              utf8_name, expected, actual);
    }
  else if (g_str_has_prefix (expected, "sr_") &&
           !strchr (expected, '@') &&
           g_str_has_prefix (actual, expected) &&
           g_str_equal (actual + strlen (expected), "@latin"))
    {
      /* The old code only noticed two of the many Latin Serbian
       * locales and gave the others the name of the Cyrillic one. */
      data->n_compared++;
      g_string_append_printf (data->expected_differences, " %s:%s->%s",
                              utf8_name, expected, actual);
    }
  else
    {
      data->n_compared++;
      g_string_append_printf (data->differences, " %s:%s->%s",
                              utf8_name, expected, actual);
    }

  g_free (actual);
  g_free (expected);
  g_free (utf8_name);
  return TRUE;
}

static void
test_to_posix_compat (void)
{
  CompareData data = { 0, 0, g_string_new (NULL), g_string_new (NULL) };

  EnumSystemLocalesEx (compare_cb, LOCALE_WINDOWS | LOCALE_SUPPLEMENTAL,
                       (LPARAM) &data, NULL);

  g_test_message ("compared %u locales, skipped %u", data.n_compared, data.n_skipped);
  if (data.expected_differences->len > 0)
    g_test_message ("expected differences:%s", data.expected_differences->str);

  g_assert_cmpuint (data.n_compared, >, 50);
  g_assert_cmpstr (data.differences->str, ==, "");

  g_string_free (data.differences, TRUE);
  g_string_free (data.expected_differences, TRUE);
}

/* ---- g_win32_locale_name_from_crt -------------------------------------- */

static void
test_from_crt_exact (void)
{
  static const struct
  {
    const char *crt_name;
    const char *expected;
  } tests[] = {
    { "de-DE", "de-DE" },
    { "de_DE", "de-DE" },
    { "sr-Latn-RS", "sr-Latn-RS" },
    { "sr_Latn_RS", "sr-Latn-RS" },
    { "en_GB.utf-8", "en-GB" },
    { "en_GB.UTF-8", "en-GB" },
    { "fa_IR@foo", "fa-IR" },
    { "ru_RU.1251", "ru-RU" },
    { "usa", "en-US" },
    { "USA", "en-US" },
    { "american", "en-US" },
    { "chh", "zh-HK" },
    { "chi", "zh-SG" },
    { "spanish-peru", "es-PE" },
    { "spanish-puerto rico", "es-PR" },
    { "spanish-modern", "es-ES" },
    { "uk", "en-GB" },
    { "chinese-simplified", "zh-CN" },
    { "norwegian-nynorsk", "nn-NO" },
    /* the default alternate sort order must never be selected */
    { "German_Germany", "de-DE" },
    { "German_Germany.1252", "de-DE" },
    { "English_United Kingdom.1252", "en-GB" },
    /* the default ANSI and OEM code pages, in any case */
    { "French_Canada.ACP", "fr-CA" },
    { "French_Canada.OCP", "fr-CA" },
    { "de_DE.acp", "de-DE" },
    { "de-DE.Ocp", "de-DE" },
    { "English_USA", "en-US" },
    { "English_United States", "en-US" },
    { "ENU_USA", "en-US" },
    { "Russian_Russia.1251", "ru-RU" },
    /* non-Latin scripts with a script subtag, and 3-letter languages */
    { "jv-Java-ID", "jv-Java-ID" },
    { "jv_Java_ID", "jv-Java-ID" },
    { "jv-Latn-ID", "jv-Latn-ID" },
    { "zgh-Tfng-MA", "zgh-Tfng-MA" },
    { "zgh_Tfng_MA", "zgh-Tfng-MA" },
    { "zgh-MA", "zgh-Tfng-MA" },
    { "nqo-GN", "nqo-GN" },
    { "nqo_GN", "nqo-GN" },
    { "nqo_GN.UTF-8", "nqo-GN" },
    /* names in the code page of the locale, as setlocale() returns them */
    { "Norwegian Bokm\xe5l_Norway.1252", "nb-NO" },
    /* the region is not replaced by the default of the language */
    { "sr_ME", "sr-Latn-ME" },
    { "sr_RS@latin", "sr-Latn-RS" },
    { "sr_RS.UTF-8@latin", "sr-Latn-RS" },
    { "sr_RS@latin@foo", "sr-Latn-RS" },
    { "uz_UZ@cyrillic", "uz-Cyrl-UZ" },
    { "uz_UZ@Latn", "uz-Latn-UZ" },
    { "ca_ES@valencia", "ca-ES-valencia" },
    { "pa_PK", "pa-Arab-PK" },
    /* codes that were changed or merged */
    { "no", "nb-NO" },
    { "no_NO", "nb-NO" },
    { "iw_IL", "he-IL" },
    { "in_ID", "id-ID" },
    { "tl_PH", "fil-PH" },
    { "sh", "sr-Latn-RS" },
    { "zh-CHS", "zh-CN" },
    { "zh-CHT", "zh-HK" },
    { "zh-Hant", "zh-HK" },
    { "chinese-traditional", "zh-HK" },
    /* a name with parentheses and a space, as the UCRT returns it */
    { "Chinese (Traditional)_Hong Kong SAR.950", "zh-HK" },
    /* names that the UCRT builds on the neutral locales */
    { "Chinese_China.936", "zh-CN" },
    { "Norwegian_Norway.1252", "nb-NO" },
  };
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (tests); i++)
    {
      wchar_t name[LOCALE_NAME_MAX_LENGTH];
      char *utf8;

      g_test_message ("%s", tests[i].crt_name);
      g_assert_true (g_win32_locale_name_from_crt (tests[i].crt_name, name));
      utf8 = g_utf16_to_utf8 ((const gunichar2 *) name, -1, NULL, NULL, NULL);
      g_assert_cmpstr (utf8, ==, tests[i].expected);
      g_free (utf8);

      /* the second time, from the memo */
      g_assert_true (g_win32_locale_name_from_crt (tests[i].crt_name, name));
      utf8 = g_utf16_to_utf8 ((const gunichar2 *) name, -1, NULL, NULL, NULL);
      g_assert_cmpstr (utf8, ==, tests[i].expected);
      g_free (utf8);
    }
}

static void
test_from_crt_language_only (void)
{
  static const struct
  {
    const char *crt_name;
    const char *language;
    const char *unwanted;  /* prefix of a locale with another script, or NULL */
  } tests[] = {
    { "de", "de", NULL },
    { "ru", "ru", NULL },
    { "German", "de", NULL },
    { "russian", "ru", NULL },
    { "French.1252", "fr", NULL },
    { "zgh", "zgh", NULL },
    { "nqo", "nqo", NULL },
    { "jv", "jv", NULL },
    /* the first locale of these languages in the enumeration is not neutral */
    { "Bengali", "bn", NULL },
    { "Alsatian", "gsw", NULL },
    { "Sakha", "sah", NULL },
    /* the script of the locale is not lost */
    { "Serbian (Cyrillic)", "sr", "sr-Latn" },
    { "Uzbek (Cyrillic)", "uz", "uz-Latn" },
    { "Chinese (Traditional)", "zh", "zh-CN" },
  };
  /* a language alone selects the default region of the language */
  static const struct
  {
    const char *crt_name;
    const char *expected;
  } defaults[] = {
    { "German", "de-DE" },
    { "English", "en-US" },
    { "French", "fr-FR" },
    { "russian", "ru-RU" },
  };
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (defaults); i++)
    {
      wchar_t name[LOCALE_NAME_MAX_LENGTH];
      char *utf8;

      g_test_message ("%s", defaults[i].crt_name);
      g_assert_true (g_win32_locale_name_from_crt (defaults[i].crt_name, name));
      utf8 = g_utf16_to_utf8 ((const gunichar2 *) name, -1, NULL, NULL, NULL);
      g_assert_cmpstr (utf8, ==, defaults[i].expected);
      g_free (utf8);
    }

  for (i = 0; i < G_N_ELEMENTS (tests); i++)
    {
      wchar_t name[LOCALE_NAME_MAX_LENGTH];
      char *utf8;
      char *posix;

      g_test_message ("%s", tests[i].crt_name);
      g_assert_true (g_win32_locale_name_from_crt (tests[i].crt_name, name));
      utf8 = g_utf16_to_utf8 ((const gunichar2 *) name, -1, NULL, NULL, NULL);
      posix = g_win32_locale_name_to_posix (name);
      g_assert_true (g_str_has_prefix (posix, tests[i].language));
      /* a language alone selects a particular region, not a bare language */
      g_assert_nonnull (strchr (utf8, '-'));
      if (tests[i].unwanted != NULL)
        g_assert_false (g_str_has_prefix (utf8, tests[i].unwanted));
      g_free (posix);
      g_free (utf8);
    }
}

static void
test_from_crt_not_a_locale (void)
{
  static const char *const tests[] = {
    "", "C", "POSIX", "C.UTF-8", "xx_YY", "Klingon_Qo'noS",
    /* only a code page: the locale of the user, which is not a name */
    ".ACP", ".OCP", ".1252", ".UTF8",
    /* has keyboard layouts, but is not a locale of Windows */
    "got-Goth", "got_Goth", "got", "12", "_", "-",
  };
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (tests); i++)
    {
      wchar_t name[LOCALE_NAME_MAX_LENGTH] = L"garbage";

      g_test_message ("\"%s\"", tests[i]);
      g_assert_false (g_win32_locale_name_from_crt (tests[i], name));
      g_assert_cmpint (name[0], ==, L'\0');
    }

  {
    wchar_t name[LOCALE_NAME_MAX_LENGTH] = L"garbage";

    g_assert_false (g_win32_locale_name_from_crt (NULL, name));
    g_assert_cmpint (name[0], ==, L'\0');
  }
}

/* More names than the memo keeps: the oldest must still be resolved */
static void
test_from_crt_many_names (void)
{
  unsigned int i;

  for (i = 0; i < 300; i++)
    {
      wchar_t name[LOCALE_NAME_MAX_LENGTH];
      char *crt_name = g_strdup_printf ("de_DE.%u", 1000 + i);

      g_assert_true (g_win32_locale_name_from_crt (crt_name, name));
      g_assert_cmpint (wcscmp (name, L"de-DE"), ==, 0);
      g_free (crt_name);
    }

  for (i = 0; i < 300; i += 50)
    {
      wchar_t name[LOCALE_NAME_MAX_LENGTH];
      char *crt_name = g_strdup_printf ("de_DE.%u", 1000 + i);

      g_assert_true (g_win32_locale_name_from_crt (crt_name, name));
      g_assert_cmpint (wcscmp (name, L"de-DE"), ==, 0);
      g_free (crt_name);
    }
}

/* What setlocale() answers for a name is what g_win32_locale_crt_name (LC_TIME)
 * has to understand, whatever form the C runtime chose for it.
 *
 * This sets LC_TIME of the whole process, and restores it at the end.  A name
 * that the C runtime does not accept is skipped, so if it accepts none of
 * them the loop passes without checking anything. */
static void
test_crt_time_name (void)
{
  static const struct
  {
    const char *setlocale_name;
    const char *expected_posix;
  } tests[] = {
    { "de-DE", "de_DE" },
    { "en-GB", "en_GB" },
    { "ru-RU", "ru_RU" },
    { "fr-FR", "fr_FR" },
    { "ja-JP", "ja_JP" },
    { "tr-TR", "tr_TR" },
    { "sr-Latn-RS", "sr_RS@latin" },
    { "de_DE", "de_DE" },
    { "German_Germany", "de_DE" },
    { "Russian_Russia", "ru_RU" },
    { "English_United Kingdom", "en_GB" },
  };
  char *saved = g_strdup (setlocale (LC_TIME, NULL));
  wchar_t name[LOCALE_NAME_MAX_LENGTH];
  gsize i;

  setlocale (LC_TIME, "C");
  g_assert_false (g_win32_locale_crt_name (LC_TIME, name));
  g_assert_cmpint (name[0], ==, L'\0');

  for (i = 0; i < G_N_ELEMENTS (tests); i++)
    {
      char *posix;

      if (setlocale (LC_TIME, tests[i].setlocale_name) == NULL)
        {
          g_test_message ("setlocale (LC_TIME, \"%s\") is not supported",
                          tests[i].setlocale_name);
          continue;
        }

      g_test_message ("%s -> %s", tests[i].setlocale_name, setlocale (LC_TIME, NULL));
      g_assert_true (g_win32_locale_crt_name (LC_TIME, name));

      posix = g_win32_locale_name_to_posix (name);
      g_assert_cmpstr (posix, ==, tests[i].expected_posix);
      g_free (posix);
    }

  setlocale (LC_TIME, saved != NULL ? saved : "C");
  g_free (saved);
}

/* ---- Sources ----------------------------------------------------------- */

static void
test_user_default_name (void)
{
  wchar_t name[LOCALE_NAME_MAX_LENGTH];
  wchar_t expected[LOCALE_NAME_MAX_LENGTH];

  g_assert_true (g_win32_locale_get_user_default_locale_name (name));
  g_assert_cmpint (GetUserDefaultLocaleName (expected, G_N_ELEMENTS (expected)), >, 1);
  g_assert_cmpint (wcscmp (name, expected), ==, 0);
}

/* ---- g_win32_getlocale ------------------------------------------------- */

static void
test_getlocale (void)
{
  char *old_lc_all = g_strdup (g_getenv ("LC_ALL"));
  char *old_lc_messages = g_strdup (g_getenv ("LC_MESSAGES"));
  char *old_lang = g_strdup (g_getenv ("LANG"));
  char *old_ctype = g_strdup (setlocale (LC_CTYPE, NULL));
  wchar_t user[LOCALE_NAME_MAX_LENGTH];
  char *locale, *expected;

  g_unsetenv ("LC_ALL");
  g_unsetenv ("LC_MESSAGES");
  g_unsetenv ("LANG");

  /* No locale chosen: the user's regional settings */
  setlocale (LC_CTYPE, "C");
  g_assert_true (g_win32_locale_get_user_default_locale_name (user));
  expected = g_win32_locale_name_to_posix (user);
  locale = g_win32_getlocale ();
  g_assert_cmpstr (locale, ==, expected);
  g_free (locale);
  g_free (expected);

  /* LC_ALL=C is a choice, an empty LC_ALL is none */
  g_setenv ("LC_ALL", "C", TRUE);
  locale = g_win32_getlocale ();
  g_assert_cmpstr (locale, ==, "C");
  g_free (locale);

  g_setenv ("LC_ALL", "", TRUE);
  expected = g_win32_locale_name_to_posix (user);
  locale = g_win32_getlocale ();
  g_assert_cmpstr (locale, ==, expected);
  g_free (locale);
  g_free (expected);
  g_unsetenv ("LC_ALL");

  /* The locale of the C runtime */
  if (setlocale (LC_CTYPE, "de-DE") != NULL || setlocale (LC_CTYPE, "de_DE") != NULL)
    {
      locale = g_win32_getlocale ();
      g_assert_cmpstr (locale, ==, "de_DE");
      g_free (locale);
    }
  else
    g_test_message ("cannot test setlocale() with de-DE");

  /* The environment wins, in this order */
  g_setenv ("LANG", "xx_LANG", TRUE);
  locale = g_win32_getlocale ();
  g_assert_cmpstr (locale, ==, "xx_LANG");
  g_free (locale);

  g_setenv ("LC_MESSAGES", "xx_MESSAGES", TRUE);
  locale = g_win32_getlocale ();
  g_assert_cmpstr (locale, ==, "xx_MESSAGES");
  g_free (locale);

  g_setenv ("LC_ALL", "xx_ALL", TRUE);
  locale = g_win32_getlocale ();
  g_assert_cmpstr (locale, ==, "xx_ALL");
  g_free (locale);

  setlocale (LC_CTYPE, old_ctype != NULL ? old_ctype : "C");
  g_free (old_ctype);

  if (old_lc_all != NULL)
    g_setenv ("LC_ALL", old_lc_all, TRUE);
  else
    g_unsetenv ("LC_ALL");
  if (old_lc_messages != NULL)
    g_setenv ("LC_MESSAGES", old_lc_messages, TRUE);
  else
    g_unsetenv ("LC_MESSAGES");
  if (old_lang != NULL)
    g_setenv ("LANG", old_lang, TRUE);
  else
    g_unsetenv ("LANG");

  g_free (old_lc_all);
  g_free (old_lc_messages);
  g_free (old_lang);
}

int
main (int   argc,
      char *argv[])
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/win32-locale/crt-time-name", test_crt_time_name);
  g_test_add_func ("/win32-locale/from-crt/exact", test_from_crt_exact);
  g_test_add_func ("/win32-locale/from-crt/language-only", test_from_crt_language_only);
  g_test_add_func ("/win32-locale/from-crt/many-names", test_from_crt_many_names);
  g_test_add_func ("/win32-locale/from-crt/not-a-locale", test_from_crt_not_a_locale);
  g_test_add_func ("/win32-locale/getlocale", test_getlocale);
  g_test_add_func ("/win32-locale/to-posix", test_to_posix);
  g_test_add_func ("/win32-locale/to-posix/compat", test_to_posix_compat);
  g_test_add_func ("/win32-locale/user-default-name", test_user_default_name);

  return g_test_run ();
}
