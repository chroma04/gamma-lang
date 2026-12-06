/**
 * Tree-sitter grammar for Gamma (gamma-spec.md, Appendix A).
 *
 * Types are expressions in Gamma. Type positions use the `_type` rules, which add the
 * infix `E!T` operator; expression positions reach the same prefix type forms through
 * the primary expressions.
 *
 * Statement termination (spec 2.8) is implemented by the external scanner in
 * `src/scanner.c`. The scanner emits `_newline` only where the grammar can use it, so
 * newlines inside parentheses and brackets are ordinary whitespace, and it applies the
 * continuation rules for the next line (`else`, `and`, `or`, `.name`).
 */

/* eslint-disable arrow-parens */
/* eslint-disable camelcase */
/* eslint-disable-next-line spaced-comment */
/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

const PREC = {
  ELSE: 1,
  AND: 2,
  LET: 3,
  OR: 4,
  NOT: 5,
  CMP: 6,
  RANGE: 7,
  BIT: 8,
  SHIFT: 9,
  ADD: 10,
  MUL: 11,
  PREFIX: 12,
  POSTFIX: 13,
};

const ASSIGN_OPS = [
  '=', '+=', '-=', '*=', '/=', '%=', '<<=', '>>=', '&=', '|=', '~=',
  '+%=', '-%=', '*%=', '<<%=', '+|=', '-|=', '*|=', '<<|=',
];

const INT_SUFFIX = /(u|i)[1-9][0-9]*|usize|isize/;
const FLOAT_SUFFIX = /f16|f32|f64/;
const IMAG_SUFFIX = /j(16|32|64)?/;

/** @param {RuleOrLiteral} rule */
function commaSep1(rule) {
  return seq(rule, repeat(seq(',', rule)));
}

/**
 * The inside of a brace-delimited list: items separated by one or more separators, with
 * optional separators at both ends.
 * @param {RuleOrLiteral} item
 * @param {RuleOrLiteral} sep
 */
function listBody(item, sep) {
  return seq(
    optional(sep),
    optional(seq(item, repeat(seq(sep, item)), optional(sep))),
  );
}

/** @param {RuleOrLiteral} rule */
function commaSep(rule) {
  return optional(commaSep1(rule));
}

module.exports = grammar({
  name: 'gamma',

  word: $ => $._word,

  externals: $ => [
    $._newline,
    $._arm_newline,
    $.block_comment,
    $.raw_string_literal,
    $._is_not,
    $._not_in,
    $._test_keyword,
    $._bench_keyword,
    $._error_sentinel,
  ],

  extras: $ => [
    /[ \t\r\n\f\v\uFEFF]/,
    $.comment,
    $.doc_comment,
    $.block_comment,
  ],

  supertypes: $ => [
    $._expression,
    $._type_atom,
  ],

  conflicts: $ => [
    [$._item, $._primary_expression],
    [$._item, $._statement],
    [$._primary_expression, $.label],
    [$.label, $.named_element],
    [$.label, $.named_argument],
    [$.result_unwrap_expression, $.error_union_expression],
    [$.if_expression],
    [$.when_expression],
    [$.when_declaration, $.when_expression],
    [$.block, $.declaration_block],
    [$.foreign_block, $.identifier],
    [$.handler_expression, $.identifier],
    [$.handler_declaration, $.identifier],
    [$._installed_effect, $._primary_expression],
    [$._installed_effect, $.label],
  ],

  rules: {
    // ------------------------------------------------------------------
    // Files and declarations
    // ------------------------------------------------------------------

    source_file: $ => listBody($._item, $._terminators),

    _terminators: $ => repeat1(choice($._newline, ';')),
    _arm_terminators: $ => repeat1(choice($._arm_newline, ';')),
    _separators: $ => repeat1(choice($._newline, ';', ',')),

    _item: $ => choice(
      $.when_declaration,
      $.handler_declaration,
      $.test_declaration,
      $.bench_declaration,
      $.intrinsic_expression,
      seq(
        optional($._attributes),
        optional($.visibility),
        choice($.const_declaration, $.typed_declaration, $.short_declaration),
      ),
    ),

    // `pub` or `pub(package)` (§3.3).
    visibility: $ => prec.right(seq('pub', optional(seq('(', 'package', ')')))),

    _attribute_line: $ => seq($.attribute, optional($._newline)),
    _attributes: $ => repeat1($._attribute_line),

    attribute: $ => prec.right(seq(
      field('name', $.attribute_name),
      optional(field('arguments', $.arguments)),
    )),
    attribute_name: _ => token(seq('#', /[A-Za-z_][A-Za-z0-9_]*/)),

    when_declaration: $ => seq(
      'when',
      field('condition', $._expression),
      field('consequence', $.declaration_block),
      optional(field('alternative', $.when_else_declaration)),
    ),
    when_else_declaration: $ => seq(
      'else',
      choice($.when_declaration, $.declaration_block),
    ),
    declaration_block: $ => seq('{', listBody($._item, $._terminators), '}'),

    handler_declaration: $ => seq(
      'handler',
      optional(field('parameters', $.parameters)),
      field('effect', $._type_path),
      'for',
      field('type', $._type),
      optional(field('effects', $.effect_set)),
      field('body', $.handler_body),
    ),

    test_declaration: $ => seq(
      alias($._test_keyword, 'test'),
      field('name', $._string),
      field('body', $.block),
    ),

    bench_declaration: $ => seq(
      alias($._bench_keyword, 'bench'),
      field('name', $._string),
      field('body', $.block),
    ),

    // name :: value      names : T = value      names := value
    const_declaration: $ => prec.dynamic(1, seq(
      field('name', $._lhs_list),
      '::',
      field('value', $._rhs_list),
    )),
    typed_declaration: $ => seq(
      field('name', $._lhs_list),
      ':',
      field('type', $._type),
      '=',
      field('value', $._rhs_list),
    ),
    short_declaration: $ => seq(
      field('name', $._lhs_list),
      ':=',
      field('value', $._rhs_list),
    ),

    _lhs_list: $ => commaSep1($._expression),
    _rhs_list: $ => commaSep1($._value),

    // A value; a type with attributes in front (`#packed struct { ... }`, `#simd [4]f32`)
    // is one of the expressions.
    _value: $ => $._expression,

    // ------------------------------------------------------------------
    // Statements
    // ------------------------------------------------------------------

    block: $ => seq('{', listBody($._statement, $._terminators), '}'),

    _statement: $ => choice(
      seq($._attributes, choice($.const_declaration, $.typed_declaration, $.short_declaration)),
      $.const_declaration,
      $.typed_declaration,
      $.short_declaration,
      $.assignment_statement,
      $.defer_statement,
      $.while_statement,
      $._expression,
    ),

    assignment_statement: $ => seq(
      field('left', $._lhs_list),
      field('operator', choice(...ASSIGN_OPS)),
      field('right', $._rhs_list),
    ),

    defer_statement: $ => seq(
      choice('defer', 'errdefer'),
      choice($.assignment_statement, $._expression),
    ),

    when_expression: $ => seq(
      'when',
      field('condition', $._expression),
      field('consequence', $.block),
      repeat($.else_when_clause),
      optional($.when_else_clause),
    ),
    else_when_clause: $ => prec.dynamic(1, seq(
      'else',
      'when',
      field('condition', $._expression),
      field('consequence', $.block),
    )),
    when_else_clause: $ => prec.dynamic(1, seq('else', field('body', $.block))),

    while_statement: $ => seq(
      optional(seq(field('label', $.label), ':')),
      'while',
      field('condition', $._condition),
      field('body', $.block),
    ),

    label: $ => $.identifier,

    // ------------------------------------------------------------------
    // Conditions
    // ------------------------------------------------------------------

    _condition: $ => choice($._expression, $.let_condition, $.condition_chain),

    // `a and p := e and b`: conditions joined by `and`, at least one of which binds.
    condition_chain: $ => choice(
      prec.left(PREC.AND, seq(
        field('left', choice($._expression, $.let_condition, $.condition_chain)),
        'and',
        field('right', $.let_condition),
      )),
      prec.left(PREC.AND, seq(
        field('left', choice($.let_condition, $.condition_chain)),
        'and',
        field('right', $._expression),
      )),
    ),

    let_condition: $ => prec.left(PREC.LET, seq(
      field('pattern', $._expression),
      ':=',
      field('value', $._expression),
    )),

    // ------------------------------------------------------------------
    // Expressions
    // ------------------------------------------------------------------

    _expression: $ => choice(
      $.else_expression,
      $.and_expression,
      $.binary_expression,
      $.not_expression,
      $.unary_expression,
      $.optional_unwrap_expression,
      $.result_unwrap_expression,
      $.dereference_expression,
      $.error_union_expression,
      $.call_expression,
      $.index_expression,
      $.slice_expression,
      $.field_expression,
      $._primary_expression,
    ),

    _primary_expression: $ => choice(
      $.identifier,
      $.discard,
      $.integer_literal,
      $.float_literal,
      $.imaginary_literal,
      $._string,
      $.character_literal,
      $.boolean_literal,
      $.null,
      $.uninitialized,
      $.parenthesized_expression,
      $.tuple_expression,
      $.variant_expression,
      $._type_forms,
      $.attributed_type,
      $.function_expression,
      $.handler_expression,
      $.import_expression,
      $.foreign_block,
      $.if_expression,
      $.match_expression,
      $.with_expression,
      $.for_expression,
      $.when_expression,
      $.block,
      $.return_expression,
      $.break_expression,
      $.continue_expression,
      $.resume_expression,
      $.intrinsic_expression,
    ),

    // Forms that are types and that also appear in expression positions.
    _type_forms: $ => choice(
      $.optional_type,
      $.pointer_type,
      $.slice_type,
      $.array_type,
      $.many_pointer_type,
      $.function_type,
      $.struct_type,
      $.union_type,
      $.effect_type,
    ),

    discard: _ => '_',
    null: _ => 'null',
    uninitialized: _ => '---',
    boolean_literal: _ => choice('true', 'false'),

    parenthesized_expression: $ => seq('(', $._expression, ')'),

    tuple_expression: $ => choice(
      seq('(', ')'),
      seq('(', $._expression, ',', optional(seq(commaSep1($._tuple_element), optional(','))), ')'),
      seq('(', choice($.named_element, $.spread_argument), repeat(seq(',', $._tuple_element)), optional(','), ')'),
    ),
    _tuple_element: $ => choice($.named_element, $.spread_argument, $._expression),
    named_element: $ => seq(
      field('name', $.identifier),
      ':',
      field('value', $._expression),
    ),

    variant_expression: $ => seq('.', field('name', $.identifier)),

    // Logical, comparison and arithmetic operators, loosest first.

    else_expression: $ => prec.right(PREC.ELSE, seq(
      field('left', $._expression),
      'else',
      choice(
        seq(field('capture', choice($.identifier, $.discard)), '=>', field('right', $._expression)),
        field('right', $._expression),
      ),
    )),

    and_expression: $ => prec.left(PREC.AND, seq(
      field('left', $._expression),
      'and',
      field('right', $._expression),
    )),

    not_expression: $ => prec(PREC.NOT, seq('not', $._expression)),

    binary_expression: $ => {
      /** @type {[number, any][]} */
      const table = [
        [PREC.OR, 'or'],
        [PREC.CMP, 'is'],
        [PREC.CMP, alias($._is_not, 'is not')],
        [PREC.CMP, 'in'],
        [PREC.CMP, alias($._not_in, 'not in')],
        [PREC.CMP, choice('<', '<=', '>', '>=')],
        [PREC.RANGE, choice('..', '..=')],
        [PREC.BIT, choice('&', '|', '~')],
        [PREC.SHIFT, choice('<<', '>>', '<<%', '<<|', '<<?')],
        [PREC.ADD, choice('+', '-', '+%', '-%', '+|', '-|', '+?', '-?')],
        [PREC.MUL, choice('*', '/', '%', '*%', '*|', '*?')],
      ];
      return choice(...table.map(([precedence, operator]) => prec.left(precedence, seq(
        field('left', $._expression),
        field('operator', operator),
        field('right', $._expression),
      ))));
    },

    unary_expression: $ => prec(PREC.PREFIX, seq(
      field('operator', choice('-', '~', '&', '!', 'try')),
      field('operand', $._expression),
    )),

    // Postfix operators.

    optional_unwrap_expression: $ => prec(PREC.POSTFIX, seq($._expression, '?')),
    result_unwrap_expression: $ => prec(PREC.POSTFIX, seq($._expression, '!')),
    dereference_expression: $ => prec(PREC.POSTFIX, seq($._expression, '^')),

    // `E!T` in an expression position (A.7 rule 3).
    error_union_expression: $ => prec.dynamic(-1, prec.right(PREC.POSTFIX, seq(
      field('error', $._expression),
      '!',
      field('ok', $._type),
    ))),

    call_expression: $ => prec(PREC.POSTFIX, seq(
      field('function', $._expression),
      field('arguments', $.arguments),
    )),

    arguments: $ => seq(
      '(',
      commaSep($._argument),
      optional(','),
      ')',
    ),
    _argument: $ => choice(
      $.named_argument,
      $.spread_argument,
      $._expression,
    ),
    named_argument: $ => seq(
      field('name', choice($.identifier, $.discard)),
      ':',
      field('value', $._expression),
    ),
    spread_argument: $ => seq('..', $._expression),

    index_expression: $ => prec(PREC.POSTFIX, seq(
      field('value', $._expression),
      '[',
      field('index', $._expression),
      ']',
    )),

    slice_expression: $ => prec(PREC.POSTFIX, seq(
      field('value', $._expression),
      '[',
      choice(
        seq(field('start', $._expression), choice('..', '..=')),
        seq(optional(field('start', $._expression)), choice('..', '..='), field('end', $._expression)),
        '..',
      ),
      ']',
    )),

    field_expression: $ => prec(PREC.POSTFIX, seq(
      field('value', $._expression),
      '.',
      field('field', choice($.identifier, $.integer_literal)),
    )),

    // Control flow.

    if_expression: $ => seq(
      'if',
      field('condition', $._condition),
      field('consequence', $.block),
      repeat($.else_if_clause),
      optional($.else_clause),
    ),
    else_if_clause: $ => prec.dynamic(1, seq(
      'else',
      'if',
      field('condition', $._condition),
      field('consequence', $.block),
    )),
    else_clause: $ => prec.dynamic(1, seq(
      'else',
      choice(
        field('body', $.block),
        seq(field('capture', choice($.identifier, $.discard)), '=>', field('body', $._expression)),
      ),
    )),

    match_expression: $ => seq(
      'match',
      field('value', $._expression),
      field('body', $.match_body),
    ),
    match_body: $ => seq('{', listBody($.match_arm, $._arm_terminators), '}'),
    match_arm: $ => seq(
      field('pattern', commaSep1($._expression)),
      optional(seq('if', field('guard', $._expression))),
      '=>',
      field('value', $._expression),
    ),

    with_expression: $ => seq(
      optional(seq(field('label', $.label), ':')),
      'with',
      commaSep1(seq(optional(seq(field('installs', $.installed_effects), ':')), field('handler', $._expression))),
      optional(seq('on', field('on', $._expression))),
      field('body', $.block),
    ),

    // `Out + Err: h` in a `with` head: the effects a handler value installs.
    installed_effects: $ => seq($._installed_effect, repeat(seq('+', $._installed_effect))),
    _installed_effect: $ => seq($.identifier, repeat(seq('.', $.identifier)), optional($.arguments)),

    for_expression: $ => seq(
      optional(seq(field('label', $.label), ':')),
      'for',
      commaSep1(field('pattern', $._for_pattern)),
      'in',
      field('iterable', $._expression),
      field('body', $.block),
    ),

    // The patterns of a `for` cannot be general expressions: `x in xs` would read as a
    // membership test.
    _for_pattern: $ => choice(
      $.identifier,
      $.discard,
      $.tuple_expression,
      $.parenthesized_expression,
      $.variant_expression,
    ),

    return_expression: $ => prec.right(seq('return', optional($._expression))),
    break_expression: $ => prec.right(seq(
      'break',
      optional(field('label', $.label)),
      optional($._expression),
    )),
    continue_expression: $ => prec.right(seq('continue', optional(field('label', $.label)))),
    resume_expression: $ => prec.right(seq('resume', field('continuation', $._expression), optional(seq(',', field('value', $._expression))))),

    import_expression: $ => seq('import', $._string),

    intrinsic_expression: $ => prec.right(PREC.POSTFIX + 1, seq(
      field('name', $.intrinsic_name),
      optional(field('arguments', $.arguments)),
    )),
    intrinsic_name: _ => token(seq('@', /[A-Za-z_][A-Za-z0-9_]*/)),

    // ------------------------------------------------------------------
    // Functions, handlers and effect sets
    // ------------------------------------------------------------------

    function_expression: $ => seq(
      'fn',
      field('parameters', $.parameters),
      optional(seq('->', field('return_type', $._type))),
      optional(field('effects', $.effect_set)),
      optional(field('constraints', $.where_clause)),
      choice(
        field('body', $.block),
        seq('=>', field('body', $._expression)),
      ),
    ),

    function_type: $ => prec.dynamic(-1, prec.right(seq(
      'fn',
      field('parameters', $.parameters),
      optional(seq('->', field('return_type', $._type))),
      optional(field('effects', $.effect_set)),
    ))),

    parameters: $ => seq(
      '(',
      commaSep($._parameter),
      optional(','),
      ')',
    ),
    _parameter: $ => choice($.parameter, '...', $._type_only_parameter),
    parameter: $ => seq(
      optional(field('const', 'const')),
      field('name', $.identifier),
      optional(seq(choice(':', seq(':', field('rest', '..'))), field('type', $._type))),
      optional(seq('=', field('default', $._expression))),
    ),
    _type_only_parameter: $ => choice(
      $.optional_type, $.pointer_type, $.slice_type, $.array_type, $.many_pointer_type,
      $.function_type, $.tuple_type, $.struct_type, $.union_type, $.effect_type,
      $.scoped_type, $.generic_type, $.attributed_type,
    ),

    where_clause: $ => seq('where', commaSep1($.constraint)),
    constraint: $ => seq(
      field('name', $.identifier),
      '(',
      field('type', $._type),
      ')',
    ),

    // `needs A + B`, or `needs not` (the empty set, foreign functions only).
    effect_set: $ => prec.right(seq('needs', choice('not', seq($._type, repeat(seq('+', $._type)))))),

    handler_expression: $ => seq(
      'handler',
      field('effect', $._type_path),
      field('body', $.handler_body),
    ),
    handler_body: $ => seq('{', listBody($.handler_clause, $._terminators), '}'),
    handler_clause: $ => seq(
      field('name', $.identifier),
      field('parameters', $.clause_parameters),
      '=>',
      field('body', $._expression),
    ),
    clause_parameters: $ => seq('(', commaSep($.identifier), optional(','), ')'),

    foreign_block: $ => seq(
      'foreign',
      field('library', $._string),
      '{',
      listBody($.foreign_member, $._terminators),
      '}',
    ),
    foreign_member: $ => seq(
      optional($._attributes),
      field('name', $.identifier),
      choice(
        seq('::', field('type', $.function_type)),
        seq(':', field('type', $._type)),
      ),
    ),

    // ------------------------------------------------------------------
    // Types
    // ------------------------------------------------------------------

    _type: $ => choice($.error_union_type, $._type_atom),

    _type_atom: $ => choice(
      $._type_forms,
      $.tuple_type,
      $.attributed_type,
      $._type_path,
      $.intrinsic_expression,
    ),

    _type_path: $ => choice($.identifier, $.scoped_type, $.generic_type),

    scoped_type: $ => prec.left(1, seq(
      field('scope', $._type_path),
      '.',
      field('name', $.identifier),
    )),
    generic_type: $ => prec.left(1, seq(
      field('type', $._type_path),
      field('arguments', $.arguments),
    )),

    error_union_type: $ => prec.right(1, seq(
      field('error', $._type_atom),
      '!',
      field('ok', $._type),
    )),

    optional_type: $ => seq('?', field('type', $._type_atom)),
    pointer_type: $ => seq('^', optional('const'), field('type', $._type_atom)),
    slice_type: $ => seq('[', ']', optional('const'), field('type', $._type_atom)),
    many_pointer_type: $ => seq('[', '^', ']', optional('const'), field('type', $._type_atom)),
    array_type: $ => seq('[', field('length', $._expression), ']', field('type', $._type_atom)),

    tuple_type: $ => choice(
      seq('(', ')'),
      seq('(', $._type, ')'),
      seq('(', $._type, ',', commaSep($._type), optional(','), ')'),
      seq('(', commaSep1($.named_type), optional(','), ')'),
    ),
    named_type: $ => seq(
      field('name', $.identifier),
      ':',
      field('type', $._type),
    ),

    attributed_type: $ => prec(1, seq(
      $._attributes,
      $._type_forms,
    )),

    struct_type: $ => seq(
      'struct',
      optional(field('parameters', $.parameters)),
      optional(field('constraints', $.where_clause)),
      field('body', $.field_declaration_list),
    ),
    field_declaration_list: $ => seq('{', listBody($._field_member, $._separators), '}'),
    _field_member: $ => choice($.field_declaration, $.when_fields),
    field_declaration: $ => seq(
      optional($._attributes),
      optional($.visibility),
      optional('using'),
      commaSep1(field('name', $.identifier)),
      ':',
      field('type', $._type),
      optional(seq('=', field('default', $._expression))),
    ),
    when_fields: $ => seq(
      'when',
      field('condition', $._expression),
      field('consequence', $.field_declaration_list),
      optional(seq('else', field('alternative', $.field_declaration_list))),
    ),

    union_type: $ => seq(
      'union',
      optional(field('parameters', $.parameters)),
      optional(field('constraints', $.where_clause)),
      field('body', $.variant_list),
    ),
    variant_list: $ => seq('{', listBody($._variant_member, $._separators), '}'),
    _variant_member: $ => choice($.variant, $.variant_spread, $.when_variants),
    // `..E`: the variants of union `E` (§5.11).
    variant_spread: $ => seq('..', field('type', $._type)),
    variant: $ => seq(
      field('name', $.identifier),
      optional(seq(':', field('type', $._type))),
      optional(seq('=', field('value', $._expression))),
    ),
    when_variants: $ => seq(
      'when',
      field('condition', $._expression),
      field('consequence', $.variant_list),
      optional(seq('else', field('alternative', $.variant_list))),
    ),

    effect_type: $ => seq(
      'effect',
      optional(field('parameters', $.parameters)),
      field('body', $.operation_list),
    ),
    operation_list: $ => seq('{', listBody($.operation, $._terminators), '}'),
    operation: $ => seq(
      field('name', $.identifier),
      ':',
      field('kind', choice('fn', 'esc', 'ctl')),
      field('parameters', $.parameters),
      optional(seq('->', field('return_type', $._type))),
      optional(seq('=', field('default', $._expression))),
    ),

    // ------------------------------------------------------------------
    // Lexical
    // ------------------------------------------------------------------

    // `needs`, `handler` and `foreign` are keywords only in their positions (§2.4) and
    // names everywhere else.
    identifier: $ => choice($._word, 'needs', 'handler', 'foreign'),
    _word: _ => /[A-Za-z_][A-Za-z0-9_]*/,

    // `///` starts a doc comment unless a fourth `/` follows. When both match the same
    // text, the earlier rule wins.
    doc_comment: _ => token(/\/\/\/([^\/\n][^\n]*)?/),
    comment: _ => token(/\/\/[^\n]*/),

    _string: $ => choice($.string_literal, $.c_string_literal, $.raw_string_literal),

    string_literal: $ => seq(
      '"',
      repeat(choice($.escape_sequence, $.string_content)),
      token.immediate('"'),
    ),
    c_string_literal: $ => seq(
      token(seq('c', '"')),
      repeat(choice($.escape_sequence, $.string_content)),
      token.immediate('"'),
    ),
    string_content: _ => token.immediate(prec(1, /[^"\\\n]+/)),
    escape_sequence: _ => token.immediate(seq(
      '\\',
      choice(/[nrt0\\"']/, /x[0-9a-fA-F]{2}/, /u\{[0-9a-fA-F]{1,6}\}/),
    )),

    character_literal: _ => token(seq(
      "'",
      choice(
        /[^'\\\n]/,
        seq('\\', choice(/[nrt0\\"']/, /x[0-9a-fA-F]{2}/, /u\{[0-9a-fA-F]{1,6}\}/)),
      ),
      "'",
    )),

    integer_literal: _ => token(seq(
      choice(
        /0x[0-9a-fA-F][0-9a-fA-F_]*/,
        /0o[0-7][0-7_]*/,
        /0b[01][01_]*/,
        /[0-9][0-9_]*/,
      ),
      optional(INT_SUFFIX),
    )),

    float_literal: _ => token(choice(
      seq(/[0-9][0-9_]*\.[0-9][0-9_]*/, optional(/[eE][+-]?[0-9][0-9_]*/), optional(FLOAT_SUFFIX)),
      seq(/[0-9][0-9_]*[eE][+-]?[0-9][0-9_]*/, optional(FLOAT_SUFFIX)),
      seq(/[0-9][0-9_]*/, FLOAT_SUFFIX),
      seq(/0x[0-9a-fA-F][0-9a-fA-F_]*/, optional(seq('.', /[0-9a-fA-F][0-9a-fA-F_]*/)), 'p', optional(/[+-]/), /[0-9][0-9_]*/, optional(FLOAT_SUFFIX)),
    )),

    // `4j`, `2.5j32`: a complex number whose real part is zero.
    imaginary_literal: _ => token(seq(
      /[0-9][0-9_]*/,
      optional(/\.[0-9][0-9_]*/),
      optional(/[eE][+-]?[0-9][0-9_]*/),
      IMAG_SUFFIX,
    )),
  },
});
