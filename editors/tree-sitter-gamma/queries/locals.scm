; Scopes
; ------

[
  (source_file)
  (block)
  (function_expression)
  (handler_clause)
  (match_arm)
  (case)
  (for_expression)
  (while_expression)
  (arrow_for_expression)
  (arrow_while_expression)
  (if_expression)
  (arrow_if_expression)
  (else_clause)
  (or_expression)
  (and_expression)
] @local.scope

; Definitions
; -----------

(parameter
  name: (identifier) @local.definition.parameter)

(clause_parameters
  (identifier) @local.definition.parameter)

(const_declaration
  name: (identifier) @local.definition.var)

(short_declaration
  name: (identifier) @local.definition.var)

(typed_declaration
  name: (identifier) @local.definition.var)

(for_expression
  pattern: (identifier) @local.definition.var)

(let_condition
  pattern: (identifier) @local.definition.var)

(or_expression
  capture: (identifier) @local.definition.var)

(and_expression
  capture: (identifier) @local.definition.var)

(else_clause
  capture: (identifier) @local.definition.var)

(match_arm
  pattern: (identifier) @local.definition.var)

(match_arm
  pattern: (call_expression
    arguments: (arguments (identifier) @local.definition.var)))

(case
  pattern: (identifier) @local.definition.var)

(case
  pattern: (call_expression
    arguments: (arguments (identifier) @local.definition.var)))

; References
; ----------

(identifier) @local.reference
