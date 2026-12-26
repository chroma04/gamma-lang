// External scanner for the Gamma grammar.
//
// It produces the tokens that need more than a regular expression:
//
//   block_comment a nested block comment
//   raw_string_literal  a string between runs of n backticks on one line, or consecutive
//                 lines that start with `\\`
//   _is_not       the two-word operator `is not`
//   _not_in       the two-word operator `not in`
//   _test_keyword, _bench_keyword  the contextual keywords `test` and `bench`, only before
//                 a string
//
// Newlines are whitespace (spec 2.8), so the scanner keeps no state.

#include "tree_sitter/parser.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum TokenType {
  BLOCK_COMMENT,
  RAW_STRING,
  IS_NOT,
  NOT_IN,
  TEST_KEYWORD,
  BENCH_KEYWORD,
  ERROR_SENTINEL,
};

void *tree_sitter_gamma_external_scanner_create(void) { return NULL; }
void tree_sitter_gamma_external_scanner_destroy(void *payload) { (void)payload; }
unsigned tree_sitter_gamma_external_scanner_serialize(void *payload, char *buffer) {
  (void)payload;
  (void)buffer;
  return 0;
}
void tree_sitter_gamma_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
  (void)payload;
  (void)buffer;
  (void)length;
}

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }
static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static bool is_space(int32_t c) {
  return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v' || c == 0xFEFF;
}

static bool is_ident_start(int32_t c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static bool is_ident_cont(int32_t c) { return is_ident_start(c) || (c >= '0' && c <= '9'); }

// Skips the body of a block comment after its `/*`, including nested comments. Returns
// false at the end of the input.
static bool skip_block_comment_body(TSLexer *lexer) {
  int depth = 1;
  while (depth > 0) {
    if (lexer->eof(lexer)) return false;
    int32_t c = lexer->lookahead;
    advance(lexer);
    if (c == '/' && lexer->lookahead == '*') {
      advance(lexer);
      depth++;
    } else if (c == '*' && lexer->lookahead == '/') {
      advance(lexer);
      depth--;
    }
  }
  return true;
}

static bool match_word(TSLexer *lexer, const char *word) {
  for (const char *p = word; *p; p++) {
    if (lexer->lookahead != (int32_t)*p) return false;
    advance(lexer);
  }
  return !is_ident_cont(lexer->lookahead);
}

static void skip_blanks_advance(TSLexer *lexer) {
  while (is_space(lexer->lookahead)) advance(lexer);
}

bool tree_sitter_gamma_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid) {
  (void)payload;
  if (valid[ERROR_SENTINEL]) return false;

  while (is_space(lexer->lookahead)) skip(lexer);

  int32_t c = lexer->lookahead;

  if (c == '/') {
    advance(lexer);
    if (lexer->lookahead != '*') return false;
    advance(lexer);
    if (!skip_block_comment_body(lexer)) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = BLOCK_COMMENT;
    return true;
  }

  if (c == '`' && valid[RAW_STRING]) {
    int open = 0;
    while (lexer->lookahead == '`') {
      advance(lexer);
      open++;
    }
    for (;;) {
      if (lexer->eof(lexer) || lexer->lookahead == '\n') return false;
      if (lexer->lookahead == '`') {
        int run = 0;
        while (lexer->lookahead == '`') {
          advance(lexer);
          run++;
        }
        if (run == open) break;
      } else {
        advance(lexer);
      }
    }
    lexer->mark_end(lexer);
    lexer->result_symbol = RAW_STRING;
    return true;
  }

  if (c == '\\' && valid[RAW_STRING]) {
    // The token ends before its last line break, so that an editor's ranges stay on the line.
    bool matched = false;
    for (;;) {
      if (lexer->lookahead != '\\') return matched;
      advance(lexer);
      if (lexer->lookahead != '\\') return matched;
      while (!lexer->eof(lexer) && lexer->lookahead != '\n') advance(lexer);
      lexer->mark_end(lexer);
      lexer->result_symbol = RAW_STRING;
      matched = true;
      if (lexer->eof(lexer)) return true;
      advance(lexer);
      while (lexer->lookahead == ' ' || lexer->lookahead == '\t') advance(lexer);
    }
  }

  if (c == 'i' && valid[IS_NOT]) {
    if (!match_word(lexer, "is")) return false;
    if (!is_space(lexer->lookahead)) return false;
    skip_blanks_advance(lexer);
    if (!match_word(lexer, "not")) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = IS_NOT;
    return true;
  }

  if (c == 'n' && valid[NOT_IN]) {
    if (!match_word(lexer, "not")) return false;
    if (!is_space(lexer->lookahead)) return false;
    skip_blanks_advance(lexer);
    if (!match_word(lexer, "in")) return false;
    lexer->mark_end(lexer);
    lexer->result_symbol = NOT_IN;
    return true;
  }

  if ((c == 't' && valid[TEST_KEYWORD]) || (c == 'b' && valid[BENCH_KEYWORD])) {
    if (!match_word(lexer, c == 't' ? "test" : "bench")) return false;
    lexer->mark_end(lexer);
    skip_blanks_advance(lexer);
    if (lexer->lookahead != '"' && lexer->lookahead != '`') return false;
    lexer->result_symbol = c == 't' ? TEST_KEYWORD : BENCH_KEYWORD;
    return true;
  }

  return false;
}
