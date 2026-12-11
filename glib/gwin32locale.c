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

#include <errno.h>
#include <locale.h>
#include <stdlib.h>
#include <string.h>

#include "gwin32locale.h"

#include "gconvert.h"
#include "glib-private.h"
#include "ghash.h"
#include "gmem.h"
#include "gstrfuncs.h"
#include "gstring.h"
#include "gthread.h"

/* Private, Windows-only helpers for working with locale names.
 *
 * Windows, the C runtime and POSIX each name locales differently:
 *
 *  - Windows (NLS) uses BCP 47 tags such as "de-DE" or "sr-Latn-RS".
 *  - The C runtime's setlocale() accepts BCP 47 tags, POSIX-like names
 *    ("de_DE.UTF-8"), the legacy English names ("German_Germany.1252") and
 *    a number of aliases ("usa", "american"), and returns whichever form
 *    it was given.
 *  - GLib, like POSIX, wants "de_DE" or "sr_RS@latin".
 *
 * All the functions here are thread-safe, as long as no other thread calls
 * setlocale() at the same time, which the C runtime does not allow.  Locale
 * names are always BCP 47 tags in UTF-16, in buffers of
 * LOCALE_NAME_MAX_LENGTH wide characters, as expected by the "Ex" NLS
 * functions.
 */

/* ---- Helpers ----------------------------------------------------------- */

static void
copy_locale_name (wchar_t       dest[LOCALE_NAME_MAX_LENGTH],
                  const wchar_t *src)
{
  /* Truncates, and always terminates */
  (void) wcsncpy_s (dest, LOCALE_NAME_MAX_LENGTH, src, _TRUNCATE);
}

#ifndef LOCALE_INEUTRAL
#define LOCALE_INEUTRAL 0x00000071
#endif

static gboolean
is_neutral_locale (const wchar_t *locale_name)
{
  DWORD neutral = 0;

  return GetLocaleInfoEx (locale_name, LOCALE_INEUTRAL | LOCALE_RETURN_NUMBER,
                          (LPWSTR) &neutral, sizeof (neutral) / sizeof (wchar_t)) > 0 &&
         neutral != 0;
}

/* UTF-8 value of @type for @locale_name, or NULL */
static char *
get_locale_string (const wchar_t *locale_name,
                   LCTYPE         type)
{
  wchar_t buf[LOCALE_NAME_MAX_LENGTH * 2];

  if (GetLocaleInfoEx (locale_name, type, buf, G_N_ELEMENTS (buf)) <= 0)
    return NULL;

  return g_utf16_to_utf8 ((const gunichar2 *) buf, -1, NULL, NULL, NULL);
}

/* Whether @s is not empty and has only characters of the ASCII classes
 * @types, or listed in @extra */
static gboolean
is_made_of (const char *s,
            GAsciiType  types,
            const char *extra)
{
  if (s[0] == '\0')
    return FALSE;

  for (; *s != '\0'; s++)
    if ((g_ascii_table[(guchar) *s] & types) == 0 && strchr (extra, *s) == NULL)
      return FALSE;

  return TRUE;
}

/* ---- BCP 47 names ------------------------------------------------------ */

/* The parts of a BCP 47 name that matter here, in the case of the canonical
 * form ("sr", "Latn", "RS", "valencia"); empty when they are not there. */
typedef struct
{
  char language[4];
  char script[5];
  char region[4];
  char variant[9];
} LocaleTag;

static gboolean
subtag_is (const char *s,
           size_t      len,
           GAsciiType  type)
{
  return strlen (s) == len && is_made_of (s, type, "");
}

/* Copies @src, which fits, in lower case, in upper case, or as a title */
static void
copy_cased (char       *dest,
            const char *src,
            char        how)
{
  size_t i;

  for (i = 0; src[i] != '\0'; i++)
    dest[i] = (how == 'u' || (how == 't' && i == 0)) ? g_ascii_toupper (src[i])
                                                    : g_ascii_tolower (src[i]);
  dest[i] = '\0';
}

static gboolean
is_variant (const char *s)
{
  size_t len = strlen (s);

  return is_made_of (s, G_ASCII_ALNUM, "") &&
         ((len >= 5 && len <= 8) || (len == 4 && g_ascii_isdigit (s[0])));
}

/* Whether @subtags, which is NULL-terminated, are well-formed extensions
 * followed by the private use: a singleton and then one or more subtags of 2
 * to 8 characters, no singleton twice, and "x" with 1 to 8 characters last. */
static gboolean
extensions_are_valid (char **subtags)
{
  gboolean seen[128] = { FALSE, };

  while (*subtags != NULL)
    {
      char singleton = g_ascii_tolower ((*subtags)[0]);
      gboolean private_use = singleton == 'x';
      guint n = 0;

      if (!subtag_is (*subtags, 1, G_ASCII_ALNUM) || seen[(guchar) singleton])
        return FALSE;

      seen[(guchar) singleton] = TRUE;
      subtags++;

      for (; *subtags != NULL && (private_use || strlen (*subtags) != 1); subtags++, n++)
        if (!is_made_of (*subtags, G_ASCII_ALNUM, "") || strlen (*subtags) > 8)
          return FALSE;

      if (n == 0)
        return FALSE;
    }

  return TRUE;
}

/* Parses a name with "-" between the subtags, as far as the language, the
 * script, the region and the first variant.  Returns FALSE if the name is not
 * a well-formed language tag (RFC 5646, 2.1), which does not include the
 * tags that were registered before it ("i-klingon", "en-GB-oed").  The
 * extensions and the private use are checked and ignored.  An extended
 * language subtag ("yue" in "zh-yue") replaces the language, as the registry
 * says, and the other ones are ignored. */
static gboolean
parse_locale_tag (const char *name,
                  LocaleTag  *tag)
{
  char **subtags = g_strsplit (name, "-", -1);
  gboolean ok = FALSE;
  guint i = 1;

  memset (tag, 0, sizeof (*tag));

  if (subtags[0] == NULL ||
      !(subtag_is (subtags[0], 2, G_ASCII_ALPHA) || subtag_is (subtags[0], 3, G_ASCII_ALPHA)))
    goto out;

  copy_cased (tag->language, subtags[0], 'l');

  if (subtags[i] != NULL && subtag_is (subtags[i], 3, G_ASCII_ALPHA))
    {
      copy_cased (tag->language, subtags[i], 'l');
      for (i++; i < 4 && subtags[i] != NULL && subtag_is (subtags[i], 3, G_ASCII_ALPHA); i++)
        ;
    }

  if (subtags[i] != NULL && subtag_is (subtags[i], 4, G_ASCII_ALPHA))
    copy_cased (tag->script, subtags[i++], 't');

  if (subtags[i] != NULL &&
      (subtag_is (subtags[i], 2, G_ASCII_ALPHA) || subtag_is (subtags[i], 3, G_ASCII_DIGIT)))
    copy_cased (tag->region, subtags[i++], 'u');

  for (; subtags[i] != NULL && is_variant (subtags[i]); i++)
    if (tag->variant[0] == '\0')
      copy_cased (tag->variant, subtags[i], 'l');

  ok = extensions_are_valid (subtags + i);
out:
  g_strfreev (subtags);
  return ok;
}

/* Like parse_locale_tag() for the name of NLS.  What follows an underscore,
 * the alternate sort order ("de-DE_phoneb"), is not part of the language. */
static gboolean
tag_from_wide (const wchar_t *name,
               LocaleTag     *tag)
{
  char buf[LOCALE_NAME_MAX_LENGTH];
  size_t i;

  if (name == NULL)
    return FALSE;

  for (i = 0; name[i] != L'\0' && name[i] != L'_'; i++)
    {
      if (i + 1 >= sizeof (buf) || name[i] > 127)
        return FALSE;
      buf[i] = (char) name[i];
    }
  buf[i] = '\0';

  return parse_locale_tag (buf, tag);
}

static char *
format_locale_tag (const LocaleTag *tag)
{
  return g_strdup_printf ("%s%s%s%s%s%s%s", tag->language,
                          tag->script[0] != '\0' ? "-" : "", tag->script,
                          tag->region[0] != '\0' ? "-" : "", tag->region,
                          tag->variant[0] != '\0' ? "-" : "", tag->variant);
}

/* ---- BCP 47 -> POSIX --------------------------------------------------- */

/* The modifier of the POSIX-like name for a script, for the languages for
 * which Windows has locales in several scripts, so that translations can be
 * told apart.  The modifiers are spelled like those of the translation
 * catalogs and of glibc ("sr@latin"), not like the ISO 15924 codes that GLib
 * used to produce.  The usual script of a language does not need one. */
static const char *
posix_script_modifier (const LocaleTag *tag)
{
  gboolean latin_too = strcmp (tag->language, "az") == 0 ||
                       strcmp (tag->language, "uz") == 0;

  if (strcmp (tag->script, "Latn") == 0 &&
      (latin_too || strcmp (tag->language, "sr") == 0))
    return "@latin";
  if (strcmp (tag->script, "Cyrl") == 0 && latin_too)
    return "@cyrillic";

  return "";
}

/*
 * g_win32_locale_name_to_posix:
 * @bcp47: (nullable): a BCP 47 locale name such as `de-DE` or `sr-Latn-RS`
 *
 * Converts a BCP 47 locale name to the POSIX-like form used by GLib:
 * `de_DE`, `sr@latin`.
 *
 * Only the language, the script (for the languages where the script
 * selects different translations) and the region are kept; variants,
 * extensions and the sort order suffix (`_phoneb`) are dropped.  The result
 * is not a BCP 47 tag but the name of a translation catalog, so a script
 * without a catalog of its own is not told apart (`zh-Hans` and `zh-Hant`
 * are both `zh`, `bs-Cyrl-BA` and `bs-Latn-BA` are both `bs_BA`).
 *
 * The tag has to be well-formed (RFC 5646, 2.1): an extended language
 * subtag replaces the language (`zh-yue-HK` is `yue_HK`), and the tags that
 * were registered before it (`i-klingon`, `en-GB-oed`) are not valid.
 *
 * Returns: (transfer full) (not nullable): the new name, `C` if @bcp47 is `NULL`, empty or
 *   is not a valid locale name
 */
char *
g_win32_locale_name_to_posix (const wchar_t *bcp47)
{
  LocaleTag tag;
  const char *modifier;

  if (!tag_from_wide (bcp47, &tag))
    return g_strdup ("C");

  /* The only variant that has translations: "ca-ES-valencia" */
  if (strcmp (tag.language, "ca") == 0 && strcmp (tag.variant, "valencia") == 0)
    modifier = "@valencia";
  else
    modifier = posix_script_modifier (&tag);

  return g_strdup_printf ("%s%s%s%s", tag.language,
                          tag.region[0] != '\0' ? "_" : "", tag.region, modifier);
}

/* ---- C runtime name -> BCP 47 ------------------------------------------ */

typedef struct
{
  const char *alias;  /* lower case */
  const char *name;   /* BCP 47 */
} AliasEntry;

/* Names that setlocale() has accepted since before it understood BCP 47
 * tags.  They are documented for the Microsoft C runtime and used by
 * programs written for it, so they are worth keeping working.
 *
 * The list is the one of "Supported language strings" in
 * https://learn.microsoft.com/en-us/cpp/c-runtime-library/language-strings
 * (keep it in step with that page).  Where the page gives a neutral locale
 * ("chinese" is "zh", "norwegian" is "no"), the default locale of the
 * language that Windows picks for it is used, and "chinese-traditional" is
 * Hong Kong, as the UCRT says, not Taiwan as the page does. */
static const AliasEntry language_aliases[] = {
  { "american",                  "en-US" },
  { "american english",          "en-US" },
  { "american-english",          "en-US" },
  { "australian",                "en-AU" },
  { "belgian",                   "nl-BE" },
  { "canadian",                  "en-CA" },
  { "chh",                       "zh-HK" },
  { "chi",                       "zh-SG" },
  { "chinese",                   "zh-CN" },
  { "chinese-hongkong",          "zh-HK" },
  { "chinese-simplified",        "zh-CN" },
  { "chinese-singapore",         "zh-SG" },
  { "chinese-traditional",       "zh-HK" },  /* what the UCRT picks */
  { "dutch-belgian",             "nl-BE" },
  { "english-american",          "en-US" },
  { "english-aus",               "en-AU" },
  { "english-belize",            "en-BZ" },
  { "english-can",               "en-CA" },
  { "english-caribbean",         "en-029" },
  { "english-ire",               "en-IE" },
  { "english-jamaica",           "en-JM" },
  { "english-nz",                "en-NZ" },
  { "english-south africa",      "en-ZA" },
  { "english-trinidad y tobago", "en-TT" },
  { "english-uk",                "en-GB" },
  { "english-us",                "en-US" },
  { "english-usa",               "en-US" },
  { "french-belgian",            "fr-BE" },
  { "french-canadian",           "fr-CA" },
  { "french-luxembourg",         "fr-LU" },
  { "french-swiss",              "fr-CH" },
  { "german-austrian",           "de-AT" },
  { "german-lichtenstein",       "de-LI" },
  { "german-luxembourg",         "de-LU" },
  { "german-swiss",              "de-CH" },
  { "irish-english",             "en-IE" },
  { "italian-swiss",             "it-CH" },
  { "norwegian",                 "nb-NO" },
  { "norwegian-bokmal",          "nb-NO" },
  { "norwegian-nynorsk",         "nn-NO" },
  { "portuguese-brazilian",      "pt-BR" },
  { "spanish-argentina",         "es-AR" },
  { "spanish-bolivia",           "es-BO" },
  { "spanish-chile",             "es-CL" },
  { "spanish-colombia",          "es-CO" },
  { "spanish-costa rica",        "es-CR" },
  { "spanish-dominican republic", "es-DO" },
  { "spanish-ecuador",           "es-EC" },
  { "spanish-el salvador",       "es-SV" },
  { "spanish-guatemala",         "es-GT" },
  { "spanish-honduras",          "es-HN" },
  { "spanish-mexican",           "es-MX" },
  { "spanish-modern",            "es-ES" },
  { "spanish-nicaragua",         "es-NI" },
  { "spanish-panama",            "es-PA" },
  { "spanish-paraguay",          "es-PY" },
  { "spanish-peru",              "es-PE" },
  { "spanish-puerto rico",       "es-PR" },
  { "spanish-uruguay",           "es-UY" },
  { "spanish-venezuela",         "es-VE" },
  { "swedish-finland",           "sv-FI" },
  { "swiss",                     "de-CH" },
  /* The United Kingdom and the United States, not Ukrainian: this is what
   * the C runtime does. */
  { "uk",                        "en-GB" },
  { "us",                        "en-US" },
  { "usa",                       "en-US" },
};

/* Country names, as the second part of "Language_Country", that are not
 * what Windows calls the country; the value is the ISO 3166 code.
 *
 * The list is the one of "Other supported country and region strings" in
 * https://learn.microsoft.com/en-us/cpp/c-runtime-library/country-region-strings
 * (keep it in step with that page). */
static const AliasEntry country_aliases[] = {
  { "america",            "US" },
  { "britain",            "GB" },
  { "china",              "CN" },
  { "czech",              "CZ" },
  { "england",            "GB" },
  { "great britain",      "GB" },
  { "holland",            "NL" },
  { "hong-kong",          "HK" },
  { "new-zealand",        "NZ" },
  { "nz",                 "NZ" },
  { "pr china",           "CN" },
  { "pr-china",           "CN" },
  { "puerto-rico",        "PR" },
  { "slovak",             "SK" },
  { "south africa",       "ZA" },
  { "south korea",        "KR" },
  { "south-africa",       "ZA" },
  { "south-korea",        "KR" },
  { "trinidad & tobago",  "TT" },
  { "uk",                 "GB" },
  { "united-kingdom",     "GB" },
  { "united-states",      "US" },
  { "us",                 "US" },
  { "usa",                "US" },
};

static const char *
lookup_alias (const AliasEntry *table,
              size_t            n,
              const char       *key)
{
  size_t i;

  for (i = 0; i < n; i++)
    if (g_ascii_strcasecmp (table[i].alias, key) == 0)
      return table[i].name;

  return NULL;
}

typedef struct
{
  const char *language;     /* "English", "ENU", "German" */
  const char *country;      /* "United Kingdom", "GBR", or NULL */
  const char *region_code;  /* ISO 3166 from the alias table, or NULL */
  wchar_t found[LOCALE_NAME_MAX_LENGTH];
  wchar_t language_only[LOCALE_NAME_MAX_LENGTH];
} EnumData;

static gboolean
string_equal_nocase (const char *a,
                     const char *b)
{
  return a != NULL && b != NULL && g_ascii_strcasecmp (a, b) == 0;
}

static BOOL CALLBACK
enum_locales_cb (LPWSTR  name,
                 DWORD   flags,
                 LPARAM  lparam)
{
  EnumData *data = (EnumData *) lparam;
  char *english_language = get_locale_string (name, LOCALE_SENGLISHLANGUAGENAME);
  char *abbrev_language = get_locale_string (name, LOCALE_SABBREVLANGNAME);
  BOOL keep_going = TRUE;

  if (string_equal_nocase (data->language, english_language) ||
      string_equal_nocase (data->language, abbrev_language))
    {
      if (data->country == NULL)
        {
          /* Remember it, but the caller decides which region is the
           * default one for the language. */
          copy_locale_name (data->language_only, name);
          keep_going = FALSE;
        }
      else
        {
          gboolean match;

          if (data->region_code != NULL)
            {
              char *region = get_locale_string (name, LOCALE_SISO3166CTRYNAME);

              match = string_equal_nocase (data->region_code, region);
              g_free (region);
            }
          else
            {
              char *english_country = get_locale_string (name, LOCALE_SENGLISHCOUNTRYNAME);
              char *abbrev_country = get_locale_string (name, LOCALE_SABBREVCTRYNAME);

              match = string_equal_nocase (data->country, english_country) ||
                      string_equal_nocase (data->country, abbrev_country);
              g_free (english_country);
              g_free (abbrev_country);
            }

          if (match && !is_neutral_locale (name))
            {
              copy_locale_name (data->found, name);
              keep_going = FALSE;
            }
          else if (match && data->language_only[0] == L'\0')
            {
              /* A neutral locale ("de") reports the country of its default
               * region, which would match before the real "de-DE" does: keep
               * it for the languages that have no specific locale of that
               * country, as the UCRT names "Chinese_China.936" and
               * "Norwegian_Norway.1252" are those of the neutral locales. */
              copy_locale_name (data->language_only, name);
            }
        }
    }

  g_free (english_language);
  g_free (abbrev_language);
  return keep_going;
}

typedef struct
{
  LocaleTag wanted;
  char default_script[5];  /* the script that the language has by default */
  guint best_score;
  wchar_t found[LOCALE_NAME_MAX_LENGTH];
} RegionSearch;

static BOOL CALLBACK
enum_region_cb (LPWSTR  name,
                DWORD   flags,
                LPARAM  param)
{
  RegionSearch *search = (RegionSearch *) param;
  LocaleTag tag;
  guint score;

  if (!tag_from_wide (name, &tag) ||
      strcmp (tag.language, search->wanted.language) != 0 ||
      strcmp (tag.region, search->wanted.region) != 0)
    return TRUE;

  /* A locale with the script that was asked for in this region would have
   * been returned by ResolveLocaleName(), so there is no better one than the
   * script that the language has by default. */
  if (strcmp (tag.script, search->default_script) == 0)
    score = 2;
  else
    score = 1;

  if (score > search->best_score)
    {
      search->best_score = score;
      copy_locale_name (search->found, name);
    }

  return TRUE;
}

/* Names that are not current: ISO 639 codes that were changed or merged,
 * and the names of the Chinese scripts that Windows had before BCP 47.
 * A code with a "-" is a whole name, the others are the language of a name.
 *
 * The codes are the deprecated languages of the IANA language subtag
 * registry (https://www.iana.org/assignments/language-subtag-registry), and
 * the language aliases of CLDR, which ICU canonicalises with
 * (https://github.com/unicode-org/cldr/blob/main/common/supplemental/supplementalMetadata.xml,
 * "languageAlias"): "in", "iw", "ji", "jw", "mo" and "sh" are there, and
 * "no" and "tl" are the names that Windows and the C runtime use for "nb" and
 * "fil".  "zh-CHS" and "zh-CHT" are the names of the Chinese scripts before
 * BCP 47, see
 * https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-lcid/a9eac961-e77d-41a6-90a5-ce1a8b0cdb9c
 * (keep the lists in step with these pages). */
static const AliasEntry legacy_codes[] = {
  { "in",      "id" },
  { "iw",      "he" },
  { "ji",      "yi" },
  { "jw",      "jv" },
  { "mo",      "ro" },
  { "no",      "nb" },
  { "sh",      "sr-Latn" },
  { "tl",      "fil" },
  { "zh-chs",  "zh-CN" },
  /* Windows (ResolveLocaleName()) picks Hong Kong for the traditional script,
   * like the "chinese-traditional" alias above, CLDR would pick Taiwan */
  { "zh-cht",  "zh-HK" },
  { "zh-hant", "zh-HK" },
};

/* Returns @name with "-" between the subtags and the legacy code replaced,
 * as newly allocated memory */
static char *
update_legacy_name (const char *name)
{
  char *normalized = g_strdelimit (g_strdup (name), "_", '-');
  gsize i;

  for (i = 0; i < G_N_ELEMENTS (legacy_codes); i++)
    {
      const char *legacy = legacy_codes[i].alias;
      size_t len = strlen (legacy);

      if (g_ascii_strncasecmp (normalized, legacy, len) == 0 &&
          (normalized[len] == '\0' ||
           (normalized[len] == '-' && strchr (legacy, '-') == NULL)))
        {
          char *result = g_strconcat (legacy_codes[i].name, normalized + len, NULL);

          g_free (normalized);
          return result;
        }
    }

  return normalized;
}

static gboolean
resolve_bcp47 (const char *name,
               wchar_t     out[LOCALE_NAME_MAX_LENGTH])
{
  char *current = update_legacy_name (name);
  wchar_t *wname = g_utf8_to_utf16 (current, -1, NULL, NULL, NULL);
  wchar_t resolved[LOCALE_NAME_MAX_LENGTH];
  RegionSearch search;
  LocaleTag got;
  gboolean ok = FALSE;

  g_free (current);
  if (wname == NULL)
    return FALSE;

  memset (&search, 0, sizeof (search));

  /* ResolveLocaleName() is happy to return something unrelated, e.g. the
   * user's locale, for names it does not know: insist that the language
   * is the one asked for. */
  if (ResolveLocaleName (wname, resolved, G_N_ELEMENTS (resolved)) > 1 &&
      tag_from_wide (wname, &search.wanted) && tag_from_wide (resolved, &got) &&
      strcmp (search.wanted.language, got.language) == 0)
    {
      /* It also replaces a region that the language does not have in Windows
       * by the default one ("pa-PK" is "pa-IN"), but the region decides the
       * formats: look for a locale of the language in that region. */
      if (search.wanted.region[0] != '\0' &&
          strcmp (search.wanted.region, got.region) != 0)
        {
          g_strlcpy (search.default_script, got.script, sizeof (search.default_script));
          EnumSystemLocalesEx (enum_region_cb, LOCALE_WINDOWS | LOCALE_SUPPLEMENTAL,
                               (LPARAM) &search, NULL);
          if (search.found[0] != L'\0')
            copy_locale_name (resolved, search.found);
        }

      copy_locale_name (out, resolved);
      ok = TRUE;
    }

  g_free (wname);
  return ok;
}

/* The names that setlocale() returns are in the code page of the locale (the
 * number after the dot): "Norwegian Bokm\xe5l_Norway.1252".  Returns the name
 * in UTF-8, to be compared with the names of NLS. */
static char *
crt_name_to_utf8 (const char *name)
{
  const char *dot;
  UINT code_page = CP_ACP;
  wchar_t *wide;
  char *utf8;
  int len;

  if (g_utf8_validate (name, -1, NULL))
    return g_strdup (name);

  dot = strrchr (name, '.');
  if (dot != NULL && is_made_of (dot + 1, G_ASCII_DIGIT, "") && dot[1] != '\0')
    {
      guint64 number;

      errno = 0;
      number = g_ascii_strtoull (dot + 1, NULL, 10);
      if (errno == 0 && number < G_MAXUINT)
        code_page = (UINT) number;
    }

  len = MultiByteToWideChar (code_page, 0, name, -1, NULL, 0);
  if (len <= 0 && code_page != CP_ACP)
    {
      code_page = CP_ACP;
      len = MultiByteToWideChar (code_page, 0, name, -1, NULL, 0);
    }
  if (len <= 0)
    return g_strdup (name);

  wide = g_new (wchar_t, len);
  MultiByteToWideChar (code_page, 0, name, -1, wide, len);
  utf8 = g_utf16_to_utf8 ((const gunichar2 *) wide, -1, NULL, NULL, NULL);
  g_free (wide);

  return utf8 != NULL ? utf8 : g_strdup (name);
}

/* "sr_RS" and "latin" is "sr-Latn-RS", "ca_ES" and "valencia" is
 * "ca-ES-valencia".  Returns NULL if @modifier is not one of those of
 * g_win32_locale_name_to_posix(), or @base already has a script. */
static char *
modifier_to_tag (const char *base,
                 const char *modifier)
{
  char *normalized = g_strdelimit (g_strdup (base), "_", '-');
  LocaleTag tag;
  char *result = NULL;

  if (modifier != NULL && parse_locale_tag (normalized, &tag) &&
      tag.script[0] == '\0' && tag.variant[0] == '\0')
    {
      if (g_ascii_strcasecmp (modifier, "latin") == 0 ||
          g_ascii_strcasecmp (modifier, "Latn") == 0)
        g_strlcpy (tag.script, "Latn", sizeof (tag.script));
      else if (g_ascii_strcasecmp (modifier, "cyrillic") == 0 ||
               g_ascii_strcasecmp (modifier, "Cyrl") == 0)
        g_strlcpy (tag.script, "Cyrl", sizeof (tag.script));
      else if (g_ascii_strcasecmp (modifier, "valencia") == 0 &&
               strcmp (tag.language, "ca") == 0)
        g_strlcpy (tag.variant, "valencia", sizeof (tag.variant));
      else
        goto out;

      result = format_locale_tag (&tag);
    }

out:
  g_free (normalized);
  return result;
}

/* "German", "German_Germany", "English_United Kingdom", "ENU_USA" */
static gboolean
map_by_names (const char *base,
              wchar_t     out[LOCALE_NAME_MAX_LENGTH])
{
  EnumData data;
  const char *underscore = strchr (base, '_');
  char *language = underscore != NULL ? g_strndup (base, underscore - base) : g_strdup (base);
  gboolean ok = TRUE;

  memset (&data, 0, sizeof (data));
  data.language = language;
  if (underscore != NULL)
    {
      data.country = underscore + 1;
      data.region_code = lookup_alias (country_aliases,
                                       G_N_ELEMENTS (country_aliases),
                                       data.country);
    }

  /* Without alternate sorts: "de-DE_phoneb" has the same English names
   * as "de-DE" and must not be found instead of it. */
  EnumSystemLocalesEx (enum_locales_cb, LOCALE_WINDOWS | LOCALE_SUPPLEMENTAL,
                       (LPARAM) &data, NULL);

  if (data.found[0] != L'\0')
    copy_locale_name (out, data.found);
  else if (data.language_only[0] != L'\0')
    {
      wchar_t resolved[LOCALE_NAME_MAX_LENGTH];
      char *iso639 = NULL;

      if (is_neutral_locale (data.language_only))
        {
          /* Keeps the script ("sr-Cyrl", "zh-Hant") and picks the default
           * region */
          if (ResolveLocaleName (data.language_only, resolved, G_N_ELEMENTS (resolved)) > 1)
            copy_locale_name (out, resolved);
          else
            copy_locale_name (out, data.language_only);
        }
      else
        {
          /* The first locale of the language is not necessarily the default
           * one: ask for the language alone, which picks it. */
          iso639 = get_locale_string (data.language_only, LOCALE_SISO639LANGNAME);
          if (iso639 == NULL || !resolve_bcp47 (iso639, out))
            copy_locale_name (out, data.language_only);
        }

      g_free (iso639);
    }
  else
    ok = FALSE;

  g_free (language);
  return ok;
}

/* @base has no "@modifier" and no ".codepage" and is not the C locale */
static gboolean
map_stripped_name (const char *base,
                   const char *modifier,
                   wchar_t     out[LOCALE_NAME_MAX_LENGTH])
{
  const char *alias = lookup_alias (language_aliases, G_N_ELEMENTS (language_aliases), base);
  size_t first_len = strcspn (base, "_-");
  char *tag;
  gboolean ok;

  if (alias != NULL && resolve_bcp47 (alias, out))
    return TRUE;

  /* "sr_RS@latin", "uz_UZ@cyrillic", "ca_ES@valencia": the modifiers of
   * g_win32_locale_name_to_posix() */
  tag = modifier_to_tag (base, modifier);
  ok = tag != NULL && resolve_bcp47 (tag, out);
  g_free (tag);
  if (ok)
    return TRUE;

  /* "de", "de_DE", "sr-Latn-RS": ISO 639 language with optional script
   * and territory */
  if ((first_len == 2 || first_len == 3) &&
      is_made_of (base, G_ASCII_ALNUM, "_-") &&
      resolve_bcp47 (base, out))
    return TRUE;

  return map_by_names (base, out);
}

/* Maps a name as returned by or given to setlocale().  Not memoised. */
static gboolean
map_crt_locale_name (const char *crt_name,
                     wchar_t     out[LOCALE_NAME_MAX_LENGTH])
{
  char *base;
  char *s;
  const char *modifier = NULL;
  gboolean ok = FALSE;

  out[0] = L'\0';

  if (crt_name == NULL || crt_name[0] == '\0')
    return FALSE;

  /* Drop "@modifier" and ".codepage" (a number, "UTF-8", or "ACP" or "OCP"
   * for the default ANSI or OEM code page).  Only the last dot can start a
   * code page: country names may contain dots. */
  base = crt_name_to_utf8 (crt_name);
  s = strchr (base, '@');
  if (s != NULL)
    {
      modifier = s + 1;
      *s = '\0';
    }
  s = strrchr (base, '.');
  if (s != NULL &&
      (is_made_of (s + 1, G_ASCII_DIGIT, "") ||
       g_ascii_strcasecmp (s + 1, "UTF-8") == 0 ||
       g_ascii_strcasecmp (s + 1, "UTF8") == 0 ||
       g_ascii_strcasecmp (s + 1, "ACP") == 0 ||
       g_ascii_strcasecmp (s + 1, "OCP") == 0))
    *s = '\0';

  if (base[0] != '\0' && strcmp (base, "C") != 0 && strcmp (base, "POSIX") != 0)
    ok = map_stripped_name (base, modifier, out);

  g_free (base);
  return ok;
}

/* The most names that are remembered; the table is emptied when it is full */
#define MEMO_MAX_ENTRIES 256

/* One lock for the memo of the names, process-wide.  The set of names a
 * program uses is tiny, so it is held while a name is mapped. */
static GMutex locale_lock;

/* char * -> wchar_t[LOCALE_NAME_MAX_LENGTH] */
static GHashTable *memo = NULL;  /* (locale_lock) */

static gboolean
is_c_locale_name (const char *name)
{
  return name[0] == '\0' || strcmp (name, "C") == 0 || strcmp (name, "POSIX") == 0;
}

/* Mapping a name can enumerate all the locales of the system, so remember
 * the result, including failures (an empty name). */
static void
name_from_crt_locked (const char *crt_name,
                      wchar_t     out[LOCALE_NAME_MAX_LENGTH])
{
  wchar_t *mapped;

  if (memo == NULL)
    {
      memo = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, g_free);
      /* Kept until the process exits */
      g_ignore_leak (memo);
    }

  mapped = g_hash_table_lookup (memo, crt_name);
  if (mapped == NULL)
    {
      /* A program that passes arbitrary names (a LANG from a user) must not
       * make the table grow without bound */
      if (g_hash_table_size (memo) >= MEMO_MAX_ENTRIES)
        g_hash_table_remove_all (memo);

      mapped = g_new0 (wchar_t, LOCALE_NAME_MAX_LENGTH);
      map_crt_locale_name (crt_name, mapped);
      g_hash_table_insert (memo, g_strdup (crt_name), mapped);
    }
  copy_locale_name (out, mapped);
}

/*
 * g_win32_locale_name_from_crt:
 * @crt_name: (nullable): a locale name as accepted by the C runtime's
 *   `setlocale()`, or as found in the `LANG` environment variable
 * @out: (out caller-allocates): the BCP 47 locale name, in a buffer of
 *   `LOCALE_NAME_MAX_LENGTH` wide characters
 *
 * Maps @crt_name to a BCP 47 locale name.  It understands:
 *
 *  - BCP 47 tags: `de-DE`, `sr-Latn-RS`, `de`
 *  - POSIX-like names: `de_DE`, `sr_Latn_RS`, `en_GB.utf-8`, `fa_IR@foo`
 *  - the English names `setlocale()` returns for the user's locale:
 *    `English_United Kingdom.1252`, also with the Windows three letter
 *    abbreviations (`ENU_USA`) and the historical aliases that the C
 *    runtime documents (`usa`, `american`, `German_Austria`,
 *    `chinese-simplified`)
 *  - a language alone: `German`, which selects the default region
 *
 * `uk` and `us` are the United Kingdom and the United States, as for the C
 * runtime, not Ukrainian; `uk-UA` or `uk_UA` is the Ukrainian locale.
 *
 * The first lookup of a given name can enumerate all the locales of the
 * system, so the result (including a failure) is remembered.
 *
 * If conversion is unsuccessful, or if @crt_name is `NULL`, `"C"`, `"POSIX"`
 * or the empty string, @out is set to the empty string.
 *
 * Returns: true if @crt_name was successfully mapped to an installed locale;
 *   false otherwise
 */
bool
g_win32_locale_name_from_crt (const char *crt_name,
                              wchar_t     out[LOCALE_NAME_MAX_LENGTH])
{
  out[0] = L'\0';

  /* The common case of a program that never calls setlocale(): no lock */
  if (crt_name == NULL || is_c_locale_name (crt_name))
    return false;

  g_mutex_lock (&locale_lock);
  name_from_crt_locked (crt_name, out);
  g_mutex_unlock (&locale_lock);

  return out[0] != L'\0';
}

/* ---- Where the locale comes from --------------------------------------- */

/* Longer than any name setlocale() returns ("Chinese (Traditional)_Hong Kong
 * SAR.950" is 39 characters); a longer name is not mapped. */
#define CRT_LOCALE_NAME_MAX 128

/*
 * g_win32_locale_crt_name:
 * @category: a `setlocale()` category (`LC_TIME`, `LC_CTYPE`, ...)
 * @out: (out caller-allocates): the BCP 47 locale name, in a buffer of
 *   `LOCALE_NAME_MAX_LENGTH` wide characters
 *
 * Gets the locale the C runtime uses for @category, that is the name
 * returned by `setlocale (@category, NULL)` mapped with
 * g_win32_locale_name_from_crt().
 *
 * If getting the locale is unsuccessful, or if it is the `C` locale,
 * @out is set to the empty string.
 *
 * Returns: true if the locale could be determined and is not the `C`
 * locale; false otherwise
 */
bool
g_win32_locale_crt_name (int     category,
                         wchar_t out[LOCALE_NAME_MAX_LENGTH])
{
  char buf[CRT_LOCALE_NAME_MAX];
  const char *name = setlocale (category, NULL);

  out[0] = L'\0';

  /* Copy the name: the next setlocale() may overwrite it.  The C runtime
   * does not allow another thread to call setlocale() at the same time, so
   * this is not a race we can close here; the copy only keeps the name valid
   * while it is mapped, which can take a while. */
  if (name == NULL || g_strlcpy (buf, name, sizeof (buf)) >= sizeof (buf))
    return false;

  return g_win32_locale_name_from_crt (buf, out);
}

/*
 * g_win32_locale_get_user_default_locale_name:
 * @out: (out caller-allocates): the BCP 47 locale name, in a buffer of
 *   `LOCALE_NAME_MAX_LENGTH` wide characters
 *
 * Gets the regional format of the user account (not of the thread).
 *
 * Returns: %false, leaving @out empty, if it cannot be determined
 */
bool
g_win32_locale_get_user_default_locale_name (wchar_t out[LOCALE_NAME_MAX_LENGTH])
{
  if (GetUserDefaultLocaleName (out, LOCALE_NAME_MAX_LENGTH) <= 1)
    {
      out[0] = L'\0';
      return false;
    }

  return true;
}
