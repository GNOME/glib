/* GLIB - Library of useful routines for C programming
 * Copyright (C) 1995-1997  Peter Mattis, Spencer Kimball and Josh MacDonald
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
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Modified by the GLib Team and others 1997-2000.  See the AUTHORS
 * file for a list of people on the GLib Team.  See the ChangeLog
 * files for a list of changes.  These files are distributed with
 * GLib at ftp://ftp.gtk.org/pub/gtk/.
 */

#ifndef __G_SCANNER_H__
#define __G_SCANNER_H__

#if !defined (__GLIB_H_INSIDE__) && !defined (GLIB_COMPILATION)
#error "Only <glib.h> can be included directly."
#endif

#include <glib/gdataset.h>
#include <glib/ghash.h>

G_BEGIN_DECLS

typedef struct _GScanner GScanner;

/**
 * GScannerMsgFunc:
 * @scanner: a scanner
 * @message: the message
 * @error: true if the message signals an error; false if it signals a warning
 *
 * Specifies the type of the message handler function.
 */
typedef void            (*GScannerMsgFunc)      (GScanner      *scanner,
                                                 gchar         *message,
                                                 gboolean       error);

/* GScanner: Flexible lexical scanner for general purpose.
 */

/* Character sets */

/**
 * G_CSET_A_2_Z:
 *
 * The set of uppercase ASCII alphabet characters.
 *
 * Used for specifying valid identifier characters
 * in [type@GLib.ScannerConfig].
 */
#define G_CSET_A_2_Z    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"

/**
 * G_CSET_a_2_z:
 *
 * The set of lowercase ASCII alphabet characters.
 *
 * Used for specifying valid identifier characters
 * in [type@GLib.ScannerConfig].
 */
#define G_CSET_a_2_z    "abcdefghijklmnopqrstuvwxyz"

/**
 * G_CSET_DIGITS:
 *
 * The set of ASCII digits.
 *
 * Used for specifying valid identifier characters
 * in [type@GLib.ScannerConfig].
 */
#define G_CSET_DIGITS   "0123456789"

/**
 * G_CSET_LATINC:
 *
 * The set of uppercase ISO 8859-1 alphabet characters
 * which are not ASCII characters.
 *
 * Used for specifying valid identifier characters
 * in [type@GLib.ScannerConfig].
 */
#define G_CSET_LATINC   "\300\301\302\303\304\305\306"\
                        "\307\310\311\312\313\314\315\316\317\320"\
                        "\321\322\323\324\325\326"\
                        "\330\331\332\333\334\335\336"

/**
 * G_CSET_LATINS:
 *
 * The set of lowercase ISO 8859-1 alphabet characters
 * which are not ASCII characters.
 *
 * Used for specifying valid identifier characters
 * in [type@GLib.ScannerConfig].
 */
#define G_CSET_LATINS   "\337\340\341\342\343\344\345\346"\
                        "\347\350\351\352\353\354\355\356\357\360"\
                        "\361\362\363\364\365\366"\
                        "\370\371\372\373\374\375\376\377"

/**
 * GErrorType:
 * @G_ERR_UNKNOWN: unknown error
 * @G_ERR_UNEXP_EOF: unexpected end of file
 * @G_ERR_UNEXP_EOF_IN_STRING: unterminated string constant
 * @G_ERR_UNEXP_EOF_IN_COMMENT: unterminated comment
 * @G_ERR_NON_DIGIT_IN_CONST: non-digit character in a number
 * @G_ERR_DIGIT_RADIX: digit beyond radix in a number
 * @G_ERR_FLOAT_RADIX: non-decimal floating point number
 * @G_ERR_FLOAT_MALFORMED: malformed floating point number
 *
 * The possible errors, used in the @v_error field
 * of [type@GLib.TokenValue], when the token is a [enum@GLib.TokenType.ERROR].
 */
typedef enum
{
  G_ERR_UNKNOWN,
  G_ERR_UNEXP_EOF,
  G_ERR_UNEXP_EOF_IN_STRING,
  G_ERR_UNEXP_EOF_IN_COMMENT,
  G_ERR_NON_DIGIT_IN_CONST,
  G_ERR_DIGIT_RADIX,
  G_ERR_FLOAT_RADIX,
  G_ERR_FLOAT_MALFORMED
} GErrorType;

/**
 * GTokenType:
 * @G_TOKEN_EOF: the end of the file
 * @G_TOKEN_LEFT_PAREN: a `(` character
 * @G_TOKEN_LEFT_CURLY: a `{` character
 * @G_TOKEN_LEFT_BRACE: a `[` character
 * @G_TOKEN_RIGHT_CURLY: a `}` character
 * @G_TOKEN_RIGHT_PAREN: a `)` character
 * @G_TOKEN_RIGHT_BRACE: a `]` character
 * @G_TOKEN_EQUAL_SIGN: a `=` character
 * @G_TOKEN_COMMA: a `,` character
 * @G_TOKEN_NONE: not a token
 * @G_TOKEN_ERROR: an error occurred
 * @G_TOKEN_CHAR: a character
 * @G_TOKEN_BINARY: a binary integer
 * @G_TOKEN_OCTAL: an octal integer
 * @G_TOKEN_INT: an integer
 * @G_TOKEN_HEX: a hex integer
 * @G_TOKEN_FLOAT: a floating point number
 * @G_TOKEN_STRING: a string
 * @G_TOKEN_SYMBOL: a symbol
 * @G_TOKEN_IDENTIFIER: an identifier
 * @G_TOKEN_IDENTIFIER_NULL: a null identifier
 * @G_TOKEN_COMMENT_SINGLE: one line comment
 * @G_TOKEN_COMMENT_MULTI: multi line comment
 *
 * The possible types of token returned from each
 * [method@GLib.Scanner.get_next_token] call.
 */
typedef enum
{
  G_TOKEN_EOF                   =   0,
  
  G_TOKEN_LEFT_PAREN            = '(',
  G_TOKEN_RIGHT_PAREN           = ')',
  G_TOKEN_LEFT_CURLY            = '{',
  G_TOKEN_RIGHT_CURLY           = '}',
  G_TOKEN_LEFT_BRACE            = '[',
  G_TOKEN_RIGHT_BRACE           = ']',
  G_TOKEN_EQUAL_SIGN            = '=',
  G_TOKEN_COMMA                 = ',',
  
  G_TOKEN_NONE                  = 256,
  
  G_TOKEN_ERROR,
  
  G_TOKEN_CHAR,
  G_TOKEN_BINARY,
  G_TOKEN_OCTAL,
  G_TOKEN_INT,
  G_TOKEN_HEX,
  G_TOKEN_FLOAT,
  G_TOKEN_STRING,
  
  G_TOKEN_SYMBOL,
  G_TOKEN_IDENTIFIER,
  G_TOKEN_IDENTIFIER_NULL,
  
  G_TOKEN_COMMENT_SINGLE,
  G_TOKEN_COMMENT_MULTI,

  /*< private >*/
  G_TOKEN_LAST
} GTokenType;

/**
 * GTokenValue:
 * @v_symbol: token symbol value
 * @v_identifier: token identifier value
 * @v_binary: token binary integer value
 * @v_octal: octal integer value
 * @v_int: integer value
 * @v_int64: 64-bit integer value
 * @v_float: floating point value
 * @v_hex: hex integer value
 * @v_string: string value
 * @v_comment: comment value
 * @v_char: character value
 * @v_error: error value
 *
 * A union holding the value of the token.
 */
typedef union
{
  gpointer      v_symbol;
  gchar         *v_identifier;
  gulong        v_binary;
  gulong        v_octal;
  gulong        v_int;
  guint64       v_int64;
  gdouble       v_float;
  gulong        v_hex;
  gchar         *v_string;
  gchar         *v_comment;
  guchar        v_char;
  guint         v_error;
} GTokenValue;

/**
 * GScannerConfig:
 * @cset_skip_characters: specifies which characters should be skipped by the
 *   scanner (the default is the whitespace characters: space, tab,
 *   carriage-return and line-feed)
 * @cset_identifier_first: specifies the characters which can start identifiers
 *   (the default is [const@GLib.CSET_a_2_z], `_`, and [const@GLib.CSET_A_2_Z])
 * @cset_identifier_nth: specifies the characters which can be used in
 *   identifiers, after the first character (the default is
 *   [const@GLib.CSET_a_2_z], `_0123456789`, [const@GLib.CSET_A_2_Z],
 *   `G_CSET_LATINS`, `G_CSET_LATINC`)
 * @cpair_comment_single: specifies the characters at the start and end of
 *   single-line comments. The default is `#\n` which means that single-line
 *   comments start with a `#` and continue until a `\n` (end of line)
 * @case_sensitive: specifies if symbols are case sensitive (the default is
 *   false)
 * @skip_comment_multi: specifies if multi-line comments are skipped and not
 *   returned as tokens (the default is true)
 * @skip_comment_single: specifies if single-line comments are skipped and not
 *   returned as tokens (the default is true)
 * @scan_comment_multi: specifies if multi-line comments are recognized (the
 *   default is true)
 * @scan_identifier: specifies if identifiers are recognized (the default is
 *   true)
 * @scan_identifier_1char: specifies if single-character identifiers are
 *   recognized (the default is false)
 * @scan_identifier_NULL: specifies if `NULL` is reported as
 *   [enum@GLib.TokenType.IDENTIFIER_NULL] (the default is false)
 * @scan_symbols: specifies if symbols are recognized (the default is true)
 * @scan_binary: specifies if binary numbers are recognized (the default is
 *   false)
 * @scan_octal: specifies if octal numbers are recognized (the default is true)
 * @scan_float: specifies if floating point numbers are recognized (the default
 *   is true)
 * @scan_hex: specifies if hexadecimal numbers are recognized (the default is
 *   true)
 * @scan_hex_dollar: specifies if `$` is recognized as a prefix for hexadecimal
 *   numbers (the default is false)
 * @scan_string_sq: specifies if strings can be enclosed in single quotes (the
 *   default is true)
 * @scan_string_dq: specifies if strings can be enclosed in double quotes (the
 *   default is true)
 * @numbers_2_int: specifies if binary, octal and hexadecimal numbers are
 *   reported as [enum@GLib.TokenType.INT] (the default is true)
 * @int_2_float: specifies if all numbers are reported as
 *   [enum@GLib.TokenType.FLOAT] (the default is false)
 * @identifier_2_string: specifies if identifiers are reported as strings (the
 *   default is false)
 * @char_2_token: specifies if characters are reported by setting `token = ch`
 *   or as [enum@GLib.TokenType.CHAR] (the default is true)
 * @symbol_2_token: specifies if symbols are reported by setting
 *   `token = v_symbol` or as [enum@GLib.TokenType.SYMBOL] (the default is
 *   false)
 * @scope_0_fallback: specifies if a symbol is searched for in the default scope
 *   in addition to the current scope (the default is false)
 * @store_int64: use `value.v_int64` rather than `v_int`
 *
 * Specifies the [type@GLib.Scanner] parser configuration.
 *
 * Most settings can be changed during the parsing phase and will affect the
 * lexical parsing of the next unpeeked token.
 */
typedef struct
{
  /* Character sets
   */
  gchar         *cset_skip_characters;          /* default: " \t\n" */
  gchar         *cset_identifier_first;
  gchar         *cset_identifier_nth;
  gchar         *cpair_comment_single;          /* default: "#\n" */
  
  /* Should symbol lookup work case sensitive?
   */
  guint         case_sensitive : 1;
  
  /* Boolean values to be adjusted "on the fly"
   * to configure scanning behaviour.
   */
  guint         skip_comment_multi : 1;         /* C like comment */
  guint         skip_comment_single : 1;        /* single line comment */
  guint         scan_comment_multi : 1;         /* scan multi line comments? */
  guint         scan_identifier : 1;
  guint         scan_identifier_1char : 1;
  guint         scan_identifier_NULL : 1;
  guint         scan_symbols : 1;
  guint         scan_binary : 1;
  guint         scan_octal : 1;
  guint         scan_float : 1;
  guint         scan_hex : 1;                   /* '0x0ff0' */
  guint         scan_hex_dollar : 1;            /* '$0ff0' */
  guint         scan_string_sq : 1;             /* string: 'anything' */
  guint         scan_string_dq : 1;             /* string: "\\-escapes!\n" */
  guint         numbers_2_int : 1;              /* bin, octal, hex => int */
  guint         int_2_float : 1;                /* int => G_TOKEN_FLOAT? */
  guint         identifier_2_string : 1;
  guint         char_2_token : 1;               /* return G_TOKEN_CHAR? */
  guint         symbol_2_token : 1;
  guint         scope_0_fallback : 1;           /* try scope 0 on lookups? */
  guint         store_int64 : 1;                /* use value.v_int64 rather than v_int */

  /*< private >*/
  guint         padding_dummy;
} GScannerConfig;

/**
 * GScanner:
 * @user_data: unused
 * @max_parse_errors: unused
 * @parse_errors: [method@GLib.Scanner.error] increments this field
 * @input_name: name of input stream, featured by the default message handler
 * @qdata: quarked data
 * @config: link into the scanner configuration
 * @token: token parsed by the last [method@GLib.Scanner.get_next_token]
 * @value: value of the last token from [method@GLib.Scanner.get_next_token]
 * @line: line number of the last token from
 *   [method@GLib.Scanner.get_next_token]
 * @position: char number of the last token from
 *   [method@GLib.Scanner.get_next_token]
 * @next_token: token parsed by the last
 *   [method@GLib.Scanner.peek_next_token]
 * @next_value: value of the last token from
 *   [method@GLib.Scanner.peek_next_token]
 * @next_line: line number of the last token from
 *   [method@GLib.Scanner.peek_next_token]
 * @next_position: char number of the last token from
 *   [method@GLib.Scanner.peek_next_token]
 * @msg_handler: handler function for `_warn` and `_error`
 *
 * `GScanner` provides a general-purpose lexical scanner.
 *
 * You should set @input_name after creating the scanner, since
 * it is used by the default message handler when displaying
 * warnings and errors. If you are scanning a file, the filename
 * would be a good choice.
 *
 * The @user_data and @max_parse_errors fields are not used.
 * If you need to associate extra data with the scanner you
 * can place them here.
 *
 * If you want to use your own message handler you can set the
 * @msg_handler field. The type of the message handler function
 * is declared by [type@GLib.ScannerMsgFunc].
 */
struct _GScanner
{
  /* unused fields */
  gpointer              user_data;
  guint                 max_parse_errors;
  
  /* g_scanner_error() increments this field */
  guint                 parse_errors;
  
  /* name of input stream, featured by the default message handler */
  const gchar           *input_name;
  
  /* quarked data */
  GData                 *qdata;
  
  /* link into the scanner configuration */
  GScannerConfig        *config;
  
  /* fields filled in after g_scanner_get_next_token() */
  GTokenType            token;
  GTokenValue           value;
  guint                 line;
  guint                 position;
  
  /* fields filled in after g_scanner_peek_next_token() */
  GTokenType            next_token;
  GTokenValue           next_value;
  guint                 next_line;
  guint                 next_position;

  /*< private >*/
  /* to be considered private */
  GHashTable            *symbol_table;
  gint                  input_fd;
  const gchar           *text;
  const gchar           *text_end;
  gchar                 *buffer;
  guint                 scope_id;

  /*< public >*/
  /* handler function for _warn and _error */
  GScannerMsgFunc       msg_handler;
};

GLIB_AVAILABLE_IN_ALL
GScanner*       g_scanner_new                   (const GScannerConfig *config_templ);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_destroy               (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_input_file            (GScanner       *scanner,
                                                 gint           input_fd);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_sync_file_offset      (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_input_text            (GScanner       *scanner,
                                                 const  gchar   *text,
                                                 guint          text_len);
GLIB_AVAILABLE_IN_ALL
GTokenType      g_scanner_get_next_token        (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
GTokenType      g_scanner_peek_next_token       (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
GTokenType      g_scanner_cur_token             (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
GTokenValue     g_scanner_cur_value             (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
guint           g_scanner_cur_line              (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
guint           g_scanner_cur_position          (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
gboolean        g_scanner_eof                   (GScanner       *scanner);
GLIB_AVAILABLE_IN_ALL
guint           g_scanner_set_scope             (GScanner       *scanner,
                                                 guint           scope_id);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_scope_add_symbol      (GScanner       *scanner,
                                                 guint           scope_id,
                                                 const gchar    *symbol,
                                                 gpointer       value);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_scope_remove_symbol   (GScanner       *scanner,
                                                 guint           scope_id,
                                                 const gchar    *symbol);
GLIB_AVAILABLE_IN_ALL
gpointer        g_scanner_scope_lookup_symbol   (GScanner       *scanner,
                                                 guint           scope_id,
                                                 const gchar    *symbol);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_scope_foreach_symbol  (GScanner       *scanner,
                                                 guint           scope_id,
                                                 GHFunc          func,
                                                 gpointer        user_data);
GLIB_AVAILABLE_IN_ALL
gpointer        g_scanner_lookup_symbol         (GScanner       *scanner,
                                                 const gchar    *symbol);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_unexp_token           (GScanner       *scanner,
                                                 GTokenType     expected_token,
                                                 const gchar    *identifier_spec,
                                                 const gchar    *symbol_spec,
                                                 const gchar    *symbol_name,
                                                 const gchar    *message,
                                                 gint            is_error);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_error                 (GScanner       *scanner,
                                                 const gchar    *format,
                                                 ...) G_GNUC_PRINTF (2,3);
GLIB_AVAILABLE_IN_ALL
void            g_scanner_warn                  (GScanner       *scanner,
                                                 const gchar    *format,
                                                 ...) G_GNUC_PRINTF (2,3);

/* keep downward source compatibility: */

/**
 * g_scanner_add_symbol:
 * @scanner: a scanner
 * @symbol: the symbol to add
 * @value: the value of the symbol
 *
 * Adds a symbol to the default scope.
 *
 * Deprecated: 2.2: Use [method@GLib.Scanner.scope_add_symbol] instead.
 */
#define         g_scanner_add_symbol( scanner, symbol, value )  G_STMT_START { \
  g_scanner_scope_add_symbol ((scanner), 0, (symbol), (value)); \
} G_STMT_END GLIB_DEPRECATED_MACRO_IN_2_26_FOR(g_scanner_scope_add_symbol)

/**
 * g_scanner_remove_symbol:
 * @scanner: a scanner
 * @symbol: the symbol to remove
 *
 * Removes a symbol from the default scope.
 *
 * Deprecated: 2.2: Use [method@GLib.Scanner.scope_remove_symbol] instead.
 */
#define         g_scanner_remove_symbol( scanner, symbol )      G_STMT_START { \
  g_scanner_scope_remove_symbol ((scanner), 0, (symbol)); \
} G_STMT_END GLIB_DEPRECATED_MACRO_IN_2_26_FOR(g_scanner_scope_remove_symbol)

/**
 * g_scanner_foreach_symbol:
 * @scanner: a scanner
 * @func: the function to call with each symbol
 * @data: data to pass to the function
 *
 * Calls a function for each symbol in the default scope.
 *
 * Deprecated: 2.2: Use [method@GLib.Scanner.scope_foreach_symbol] instead.
 */
#define         g_scanner_foreach_symbol( scanner, func, data ) G_STMT_START { \
  g_scanner_scope_foreach_symbol ((scanner), 0, (func), (data)); \
} G_STMT_END GLIB_DEPRECATED_MACRO_IN_2_26_FOR(g_scanner_scope_foreach_symbol)

/* The following two functions are deprecated and will be removed in
 * the next major release. They do no good. */

/**
 * g_scanner_freeze_symbol_table:
 * @scanner: a scanner
 *
 * There is no reason to use this macro, since it does nothing.
 *
 * Deprecated: 2.2: This macro does nothing.
 */
#define g_scanner_freeze_symbol_table(scanner) ((void)0) GLIB_DEPRECATED_MACRO_IN_2_26

/**
 * g_scanner_thaw_symbol_table:
 * @scanner: a scanner
 *
 * There is no reason to use this macro, since it does nothing.
 *
 * Deprecated: 2.2: This macro does nothing.
 */
#define g_scanner_thaw_symbol_table(scanner) ((void)0) GLIB_DEPRECATED_MACRO_IN_2_26

G_END_DECLS

#endif /* __G_SCANNER_H__ */
