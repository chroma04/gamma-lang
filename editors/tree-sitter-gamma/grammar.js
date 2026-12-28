/**
 * Tree-sitter grammar for Gamma (gamma-spec.md, Appendix A).
 *
 * Types are expressions in Gamma. Type positions use the `_type` rules, which add the
 * infix `E!T` operator; expression positions reach the same prefix type forms through
 * the primary expressions.
 *
 * Newlines are whitespace (spec 2.8). Elements of a sequence end at `;`, items of a list
 * at `,`, and either may be left out after an element that begins with a block-like form
 * (`if`, `match`, `while`, `for`, `with`, `when`, a block; Appendix A.7 rule 8). Such a
 * form takes no operators after it, so binary and postfix operators take a non-block-like
 * left operand. Top-level declarations follow one another without separators.
 *
 * An operand of a binary, prefix or postfix operator, of `and` and `or` on their right,
 * and a binding condition's pattern is a `_logic_operand`: never an unparenthesized `and`
 * or `or`. So `a or b or c` nests to the left, and the `and` in `a and x? = f()` joins a
 * `condition_chain` rather than becoming part of the pattern.
 */

/* eslint-disable arrow-parens */
/* eslint-disable camelcase */
/* eslint-disable-next-line spaced-comment */
/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

const PREC = {
  ARROW: -1,
  LOGIC: 1,
  LET: 2,
  ELSE: 2,
  NOT: 3,
  CMP: 4,
  RANGE: 5,
  BIT: 6,
  SHIFT: 7,
  ADD: 8,
  MUL: 9,
  PREFIX: 10,
  POSTFIX: 11,
};

const ASSIGN_OPS = [
  '=', '+=', '-=', '*=', '/=', '%=', '<<=', '>>=', '&=', '|=', '~=',
  '+%=', '-%=', '*%=', '<<%=', '+|=', '-|=', '*|=', '<<|=',
];

const INT_SUFFIX = /(u|i)[1-9][0-9]*|usize|isize/;
const FLOAT_SUFFIX = /f16|f32|f64/;

/** @param {RuleOrLiteral} rule */
function commaSep1(rule) {
  return seq(rule, repeat(seq(',', rule)));
}

/** @param {RuleOrLiteral} rule */
function commaSep(rule) {
  return optional(commaSep1(rule));
}

/**
 * The items of a list in braces: `item` separated by `,`, with an optional `,` at the
 * end. The `,` may be left out after an item for which `ends` holds (A.7 rule 8); the
 * grammar is permissive and accepts it left out after any item.
 * @param {RuleOrLiteral} item
 */
function commaList(item) {
  return repeat(seq(item, optional(',')));
}

module.exports = grammar({
  name: 'gamma',

  word: $ => $._word,

  externals: $ => [
    $.raw_string_literal,
    $._is_not,
    $._not_in,
    $._test_keyword,
    $._bench_keyword,
    $._error_sentinel,
  ],

  extras: $ => [
    /[ \t\r\n\f\v﻿]/,
    $.comment,
    $.doc_comment,
  ],

  supertypes: $ => [
    $._expression,
    $._type_atom,
  ],

  conflicts: $ => [
    [$._primary_expression, $.label],
    [$.label, $.named_element],
    [$.result_unwrap_expression, $.error_union_expression],
    [$._type, $.error_union_type],
    [$.foreign_block, $.identifier],
    [$.handler_expression, $.identifier],
    [$.handler_declaration, $.identifier],
    [$._installed_effect, $._primary_expression],
    [$._installed_effect, $.label],
    [$.block, $.case_block],
    [$._item, $._primary_expression],
    [$._block_like, $._block_like_expression],
    [$.label, $._primary_expression, $.named_element],
    [$._defer_block, $._block_like_expression],
    [$.assignment_statement, $._expression],
    [$.label, $._primary_expression, $.named_argument],
    [$._sequence_item, $.condition_sequence],
    [$._primary_expression, $._logic_right],
    [$._type_path, $.named_type],
    [$._block_like_expression, $._logic_right],
    [$.return_expression],
  ],

  rules: {
    // ------------------------------------------------------------------
    // Files and declarations
    // ------------------------------------------------------------------

    source_file: $ => repeat($._item),

    _item: $ => choice(
      $.when_declaration,
      // `#allow` may precede these too (§20.2).
      seq(
        optional($._attributes),
        choice($.handler_declaration, $.test_declaration, $.bench_declaration),
      ),
      $.intrinsic_expression,
      seq(
        optional($._attributes),
        optional($.visibility),
        $._declaration,
      ),
    ),

    _declaration: $ => choice($.const_declaration, $.typed_declaration, $.short_declaration),

    // `pub` or `pub(package)` (§3.3).
    visibility: $ => prec.right(seq('pub', optional(seq('(', 'package', ')')))),

    _attributes: $ => repeat1($.attribute),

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
    declaration_block: $ => seq('{', repeat($._item), '}'),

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

    // name :: value      name : T : value      name : T = value      pattern := value
    // pattern = value else fallback
    const_declaration: $ => prec.dynamic(1, seq(
      field('name', $._operand),
      '::',
      field('value', $._expression),
    )),
    typed_declaration: $ => seq(
      field('name', $._operand),
      ':',
      field('type', $._type),
      choice('=', '::', ':'),
      field('value', $._expression),
    ),
    short_declaration: $ => prec.right(seq(
      field('name', $._operand),
      ':=',
      field('value', $._expression),
    )),
    // The pattern tests its value, so it is no declaration of a variable. In the body of
    // an `if` after `=>`, an `else` after `x = e` is the `if`'s.
    pattern_binding: $ => prec.dynamic(-1, prec.right(seq(
      field('pattern', $._operand),
      '=',
      field('value', $._expression),
      'else',
      field('fallback', $._expression),
    ))),

    // ------------------------------------------------------------------
    // Sequences
    // ------------------------------------------------------------------

    block: $ => seq('{', optional($._sequence), '}'),

    // Elements separated by `;`, which may end with one, and may leave it out after an
    // element that begins with a block-like form.
    _sequence: $ => choice(
      seq(repeat1($._sequence_item), optional($._sequence_end)),
      $._sequence_end,
    ),
    _sequence_item: $ => choice(
      seq($._element, ';'),
      seq($._block_like, optional(';')),
    ),
    _sequence_end: $ => $._element,

    _element: $ => choice(
      seq($._attributes, $._declaration),
      $._declaration,
      $.pattern_binding,
      $.defer_statement,
      $._expression,
    ),

    _block_like: $ => choice(
      $.block,
      $.if_expression,
      $.match_expression,
      $.while_expression,
      $.for_expression,
      $.with_expression,
      $.when_statement,
      alias($._defer_block, $.defer_statement),
    ),

    assignment_statement: $ => prec.right(seq(
      field('left', $._operand),
      field('operator', choice(...ASSIGN_OPS)),
      field('right', $._expression),
    )),

    defer_statement: $ => prec.right(seq(
      choice('defer', 'errdefer'),
      $._expression,
    )),
    _defer_block: $ => seq(choice('defer', 'errdefer'), $.block),

    when_statement: $ => seq(
      'when',
      field('condition', $._expression),
      field('consequence', $.block),
      optional(field('alternative', $.when_else_statement)),
    ),
    when_else_statement: $ => seq(
      'else',
      choice($.when_statement, $.block),
    ),

    label: $ => $.identifier,

    // ------------------------------------------------------------------
    // Conditions
    // ------------------------------------------------------------------

    _condition: $ => choice($._operand, $._block_like_expression, $.let_condition, $.condition_chain, $.condition_sequence),

    // `a and p = e and b`: conditions joined by `and`, at least one of which binds.
    condition_chain: $ => prec.dynamic(1, choice(
      prec.left(PREC.LOGIC, seq(
        field('left', choice($._operand, $.let_condition, $.condition_chain)),
        'and',
        field('right', $.let_condition),
      )),
      prec.left(PREC.LOGIC, seq(
        field('left', choice($.let_condition, $.condition_chain)),
        'and',
        field('right', $._logic_operand),
      )),
    )),

    // The value stops at an `and`, which joins the parts of a condition (A.7 rule 2). A
    // head holds no unparenthesized `{` (rule 4), so the value is not block-like.
    let_condition: $ => prec.left(PREC.LET, seq(
      field('pattern', $._logic_operand),
      '=',
      field('value', $._operand),
    )),

    // `(s := f(); s? = g(s))`: elements run before the condition (§8.2).
    condition_sequence: $ => seq(
      '(',
      repeat1(seq($._element, ';')),
      field('condition', choice($.let_condition, $.condition_chain)),
      ')',
    ),

    // ------------------------------------------------------------------
    // Expressions
    // ------------------------------------------------------------------

    // Level 11 of the precedence table: an operand, a block-like form or an assignment.
    _expression: $ => choice(
      $._operand,
      $._block_like_expression,
      $.assignment_statement,
    ),

    // A block-like form as an operand: it takes no operators after it (A.7 rule 8).
    _block_like_expression: $ => choice(
      $.block,
      $.if_expression,
      $.match_expression,
      $.while_expression,
      $.for_expression,
      $.with_expression,
    ),

    // An expression that is not a block-like form.
    _operand: $ => choice(
      $.or_expression,
      $.and_expression,
      $._logic_operand,
    ),
    // An operand without `or` or `and` at its top: what a binding condition's pattern
    // can be, so the `and` before it joins the condition instead.
    _logic_operand: $ => choice(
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
      $.arrow_if_expression,
      $.arrow_while_expression,
      $.arrow_for_expression,
      $.arrow_with_expression,
      $._primary_expression,
    ),

    _primary_expression: $ => choice(
      $.identifier,
      $.discard,
      $.integer_literal,
      $.float_literal,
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
      $.enum_type,
      $.union_type,
      $.effect_type,
    ),

    discard: _ => '_',
    null: _ => 'null',
    uninitialized: _ => '---',
    boolean_literal: _ => choice('true', 'false'),

    // `(e)`, or `(a; b)`: a sequence in parentheses.
    parenthesized_expression: $ => seq('(', $._parenthesized_sequence, ')'),
    _parenthesized_sequence: $ => choice(
      $._element,
      seq(repeat1($._sequence_item), optional($._element)),
    ),

    tuple_expression: $ => choice(
      seq('(', ')'),
      seq('(', $._tuple_element, ',', optional(seq(commaSep1($._tuple_element), optional(','))), ')'),
      seq('(', choice($.named_element, $.spread_argument), ')'),
    ),
    _tuple_element: $ => choice($.named_element, $.spread_argument, $._expression),
    named_element: $ => seq(
      field('name', $.identifier),
      ':',
      field('value', $._expression),
    ),

    variant_expression: $ => seq('.', field('name', $.identifier)),

    // `and` and `or`: on bools, and on optionals and results with a capture (`x or e =>
    // d`), a case block (`x or { p => d }`) or a block (§7.8, §10.4).
    or_expression: $ => prec.left(PREC.LOGIC, seq(
      field('left', $._operand),
      'or',
      $._logic_right,
    )),
    and_expression: $ => prec.left(PREC.LOGIC, seq(
      field('left', $._operand),
      'and',
      $._logic_right,
    )),
    _logic_right: $ => choice(
      field('right', choice($._logic_operand, $._block_like_expression)),
      seq(field('capture', choice($.identifier, $.discard)), '=>', field('right', $._arrow_body)),
      field('right', choice($.case_block, $.block)),
    ),

    case_block: $ => seq('{', commaList($.case), '}'),
    case: $ => seq(
      field('pattern', $._operand),
      repeat(seq('=>', field('pattern', $._operand))),
      optional(seq('where', field('guard', $._expression))),
      '=>',
      field('value', $._arm_body),
    ),

    not_expression: $ => prec(PREC.NOT, seq('not', choice($._logic_operand, $._block_like_expression))),

    binary_expression: $ => {
      /** @type {[number, any][]} */
      const table = [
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
        field('left', $._logic_operand),
        field('operator', operator),
        field('right', choice($._logic_operand, $._block_like_expression)),
      ))));
    },

    unary_expression: $ => prec(PREC.PREFIX, seq(
      field('operator', choice('-', '~', '&', '!', 'try')),
      field('operand', choice($._logic_operand, $._block_like_expression)),
    )),

    // Postfix operators.

    optional_unwrap_expression: $ => prec(PREC.POSTFIX, seq($._logic_operand, '?')),
    result_unwrap_expression: $ => prec(PREC.POSTFIX, seq($._logic_operand, '!')),
    dereference_expression: $ => prec(PREC.POSTFIX, seq($._logic_operand, '^')),

    // `E!T` in an expression position (A.7 rule 3).
    error_union_expression: $ => prec.dynamic(-1, prec.right(PREC.POSTFIX, seq(
      field('error', $._logic_operand),
      '!',
      field('ok', $._type),
    ))),

    call_expression: $ => prec(PREC.POSTFIX, seq(
      field('function', $._logic_operand),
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
      $._argument_value,
    ),
    _argument_value: $ => choice($._expression, alias($._argument_sequence, $.parenthesized_expression)),
    // `f(a; b)`: an argument that is a sequence.
    _argument_sequence: $ => seq(repeat1($._sequence_item), $._element),
    named_argument: $ => seq(
      field('name', $.identifier),
      ':',
      field('value', $._expression),
    ),
    spread_argument: $ => seq('..', $._expression),

    index_expression: $ => prec(PREC.POSTFIX, seq(
      field('value', $._logic_operand),
      '[',
      field('index', $._expression),
      ']',
    )),

    slice_expression: $ => prec(PREC.POSTFIX, seq(
      field('value', $._logic_operand),
      '[',
      choice(
        seq(field('start', $._slice_bound), choice('..', '..=')),
        seq(optional(field('start', $._slice_bound)), choice('..', '..='), field('end', choice($._operand, $._block_like_expression))),
        '..',
      ),
      ']',
    )),

    // A bound ends before the slice's own `..`.
    _slice_bound: $ => prec(PREC.RANGE + 1, choice($._logic_operand, $._block_like_expression)),

    field_expression: $ => prec(PREC.POSTFIX, seq(
      field('value', $._logic_operand),
      '.',
      field('field', choice($.identifier, $.integer_literal)),
    )),

    // The body of a function literal, a capture, an `if` branch after `=>`, `return` and
    // `break`: an expression or an assignment, up to `;`, `,`, `else` or a closing bracket.
    _arrow_body: $ => prec(PREC.ARROW, $._expression),

    // Control flow.

    if_expression: $ => prec.right(seq(
      'if',
      field('condition', $._condition),
      field('consequence', $.block),
      optional($.else_clause),
    )),
    // `if c => a else b`: a branch after `=>` (§8.2). It is not block-like.
    arrow_if_expression: $ => prec.right(seq(
      'if',
      field('condition', $._condition),
      '=>',
      field('consequence', $._arrow_body),
      optional($.else_clause),
    )),
    // An `else` belongs to the nearest `if`, and `else if` is an `if` in the `else`:
    // `if a { … } else if b { … } else { … }` nests. A block after `else` is the body
    // itself, not an expression made of it. The precedence settles both when the parser
    // is generated, so it never keeps two parses of an `if` (which doubled its size).
    else_clause: $ => prec(PREC.ELSE, seq(
      'else',
      choice(
        field('body', $.block),
        seq(field('capture', choice($.identifier, $.discard)), '=>', field('body', $._arrow_body)),
        field('body', $._arrow_body),
      ),
    )),

    match_expression: $ => seq(
      'match',
      field('value', $._expression),
      field('body', $.match_body),
    ),
    match_body: $ => seq('{', commaList($.match_arm), '}'),
    // `p1 => p2 => body`: stacked alternatives, then an optional `where` guard (§8.6).
    match_arm: $ => seq(
      field('pattern', $._operand),
      repeat(seq('=>', field('pattern', $._operand))),
      optional(seq('where', field('guard', $._expression))),
      '=>',
      field('value', $._arm_body),
    ),
    // The body of an arm or a case: a sequence up to the `,` or `}`.
    _arm_body: $ => choice(
      $._element,
      alias($._argument_sequence, $.parenthesized_expression),
    ),

    while_expression: $ => seq(
      optional(seq(field('label', $.label), ':')),
      'while',
      field('condition', $._condition),
      field('body', $.block),
    ),
    // `while c => e`, `for x in xs => e`, `with h => e`: a body after `=>` (§8.3), which,
    // as for `if`, is not block-like.
    arrow_while_expression: $ => prec.right(seq(
      optional(seq(field('label', $.label), ':')),
      'while',
      field('condition', $._condition),
      '=>',
      field('body', $._arrow_body),
    )),

    with_expression: $ => seq(
      optional(seq(field('label', $.label), ':')),
      $._with_head,
      field('body', $.block),
    ),
    arrow_with_expression: $ => prec.right(seq(
      optional(seq(field('label', $.label), ':')),
      $._with_head,
      '=>',
      field('body', $._arrow_body),
    )),
    _with_head: $ => seq(
      'with',
      commaSep1(seq(optional(seq(field('installs', $.installed_effects), ':')), field('handler', $._expression))),
      optional(seq('on', field('on', $._expression))),
    ),

    // `Out + Err: h` in a `with` head: the effects a handler value installs.
    installed_effects: $ => seq($._installed_effect, repeat(seq('+', $._installed_effect))),
    _installed_effect: $ => seq($.identifier, repeat(seq('.', $.identifier)), optional($.arguments)),

    for_expression: $ => seq(
      optional(seq(field('label', $.label), ':')),
      $._for_head,
      field('body', $.block),
    ),
    arrow_for_expression: $ => prec.right(seq(
      optional(seq(field('label', $.label), ':')),
      $._for_head,
      '=>',
      field('body', $._arrow_body),
    )),
    _for_head: $ => seq(
      'for',
      commaSep1(field('pattern', $._for_pattern)),
      'in',
      field('iterable', $._expression),
    ),

    // The patterns of a `for` cannot be general expressions: `x in xs` would read as a
    // membership test.
    _for_pattern: $ => choice(
      $.identifier,
      $.discard,
      $.tuple_expression,
      $.parenthesized_expression,
      $.variant_expression,
      // `p!`, which cannot fail on a `never!T`.
      alias($._for_success_pattern, $.result_unwrap_expression),
    ),
    _for_success_pattern: $ => seq($._for_pattern, '!'),

    // In the head of an `if`, `while`, `match`, `for` or `with`, a `{` begins the body (§8.2), so both
    // readings of `return {` are followed; elsewhere what follows is the value.
    return_expression: $ => choice(
      prec.dynamic(1, seq('return', $._arrow_body)),
      'return',
    ),
    break_expression: $ => prec.right(seq(
      'break',
      optional(field('label', $.label)),
      optional($._arrow_body),
    )),
    continue_expression: $ => prec.right(seq('continue', optional(field('label', $.label)))),
    resume_expression: $ => seq(
      'resume',
      '(',
      field('continuation', $._expression),
      optional(seq(',', field('value', $._expression))),
      optional(','),
      ')',
    ),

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
        seq('=>', field('body', $._arrow_body)),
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
      $.function_type, $.tuple_type, $.struct_type, $.enum_type, $.union_type, $.effect_type,
      $.scoped_type, $.generic_type, $.attributed_type,
    ),

    where_clause: $ => prec.right(seq('where', commaSep1($.constraint))),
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
    handler_body: $ => seq('{', commaList($.handler_clause), '}'),
    handler_clause: $ => seq(
      field('name', $.identifier),
      field('parameters', $.clause_parameters),
      '=>',
      field('body', $._arm_body),
    ),
    clause_parameters: $ => seq('(', commaSep($.identifier), optional(','), ')'),

    foreign_block: $ => seq(
      'foreign',
      field('library', $._string),
      '{',
      repeat($.foreign_member),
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

    // After `E!T(x)` in an expression, a `!` may unwrap the result (A.7 rule 12) or begin
    // the next success type.
    error_union_type: $ => prec.right(seq(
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
    field_declaration_list: $ => seq('{', commaList($._field_member), '}'),
    _field_member: $ => choice($.field_declaration, $.when_fields),
    // `a, b: T`: a group of fields of one type.
    field_declaration: $ => seq(
      optional($._attributes),
      optional($.visibility),
      optional('using'),
      field('name', $.identifier),
      repeat(seq(',', field('name', $.identifier))),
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

    // The untagged union (§5.11.1).
    union_type: $ => seq(
      'union',
      optional(field('parameters', $.parameters)),
      field('body', $.field_declaration_list),
    ),

    // `enum [params] [tag type] [where] { variants }` (§5.11).
    enum_type: $ => seq(
      'enum',
      optional(field('parameters', $.parameters)),
      optional(field('tag', $._type_path)),
      optional(field('constraints', $.where_clause)),
      field('body', $.variant_list),
    ),
    variant_list: $ => seq('{', commaList($._variant_member), '}'),
    _variant_member: $ => choice($.variant, $.variant_spread, $.when_variants),
    // `..E`: the variants of enum `E` (§5.11).
    variant_spread: $ => seq('..', field('type', $._type)),
    variant: $ => seq(
      field('name', $.identifier),
      optional(field('payload', $.variant_payload)),
      optional(seq('=', field('value', $._expression))),
    ),
    // `(T)`, `(T1, T2)`, or `(a, b: T, c: U)`: one type, a tuple of them, or the fields
    // of an anonymous struct.
    variant_payload: $ => seq(
      '(',
      choice(
        seq(commaSep1($._type), optional(',')),
        seq(commaSep1($.named_type), optional(',')),
      ),
      ')',
    ),
    named_type: $ => seq(
      field('name', $.identifier),
      repeat(seq(',', field('name', $.identifier))),
      ':',
      field('type', $._type),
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
    operation_list: $ => seq('{', commaList($.operation), '}'),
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
  },
});
