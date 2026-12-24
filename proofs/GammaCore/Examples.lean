import GammaCore.Machine

/-!
# Running the machine

`#guard` runs these programs when the file is built. The first ones are the forms that
§11.6 and §6.6 reject: run without type checking, each is stuck, so the machine does see
the errors that the theorem excludes.
-/

namespace GammaCore.Examples
open Exp

/-- Every effect here has one operation; `perform` names it `"op"`. -/
def sigs (e : Eff) (_ : Op) : OpSig := match e with
  | "Get" => ⟨.fn, .unit, .clo .unit .int []⟩
  | "Leave" => ⟨.esc, .clo .unit .int [], .unit⟩
  | "Give" => ⟨.ctl, .clo .unit .int [], .unit⟩
  | "Log" => ⟨.fn, .int, .unit⟩
  | "Stop" => ⟨.esc, .int, .unit⟩
  | "Halt" => ⟨.esc, .int, .unit⟩
  | "Next" => ⟨.ctl, .int, .int⟩
  | _ => ⟨.fn, .unit, .unit⟩

/-- A `with` of a handler with the same clause for every operation. -/
def with1 (e : Eff) (t : Ty) (p k : Name) (clause body : Exp) : Exp :=
  handle e t p k (fun _ => clause) body

def fns : List FnDef := [⟨"x", .int, .unit, ["Log"], perform "Log" "op" "x"⟩]

/-- How a run ends: an integer, or why it stopped. -/
def result (e : Exp) : String :=
  match run sigs fns 1000 (init e) with
  | .done (.int n) => toString n
  | .done _ => "done"
  | .trap w => "trap: " ++ w
  | .stuck w => "stuck: " ++ w
  | .next _ => "running"

/-- `{ x := 5; fn() => x }` -/
def closure5 : Exp := letE "x" .int (int 5) (lam "u" .unit [] (var "x"))
def call (f : Exp) : Exp :=
  letE "f" (.clo .unit .int []) f (letE "u" .unit unit (callC "f" "u"))

/-! ## Closures that leave their scope -/

#guard result (call closure5) = "stuck: a dead local"
#guard result (with1 "Get" .int "u" "k" closure5
  (letE "u" .unit unit (call (perform "Get" "op" "u")))) = "stuck: a dead local"
#guard result (call (with1 "Leave" (.clo .unit .int []) "g" "k" (brk "g")
  (letE "g" (.clo .unit .int []) closure5 (letE "r" .unit (perform "Leave" "op" "g") (var "g"))))) =
  "stuck: a dead local"
#guard result (call (with1 "Leave" (.clo .unit .int []) "g" "k" (brk "g")
  (letE "x" .int (int 5) (letE "g" (.clo .unit .int []) (lam "u" .unit [] (var "x"))
    (letE "r" .unit (perform "Leave" "op" "g") (var "g")))))) = "stuck: a dead local"
/-- A `ctl` clause that calls the closure it was given after cancelling its fiber. -/
def afterCancel : Exp :=
  with1 "Give" .int "g" "k"
    (letE "c" .unit (cancel "k") (letE "u" .unit unit (letE "r" .int (callC "g" "u") (brk "r"))))
    (letE "x" .int (int 5) (letE "g" (.clo .unit .int []) (lam "u" .unit [] (var "x"))
      (letE "r" .unit (perform "Give" "op" "g") (int 0))))
#guard result afterCancel = "stuck: a dead local"

/-! ## A function pointer that lost its effect -/

#guard result (letE "f" (.fnptr .int .unit []) (fnref 0) (letE "x" .int (int 1) (callP "f" "x"))) =
  "stuck: no handler"

/-! ## Programs that are allowed -/

#guard result (letE "x" .int (int 5) (call (letE "y" .int (int 1) (lam "u" .unit [] (var "x"))))) = "5"

-- Effects of a callback are handled where it was written, those of its type where it is
-- called.
#guard result (letE "t" .int (int 0) (letE "d" .unit
  (with1 "Log" .unit "n" "k" (letE "s" .int (add "t" "n") (assign "t" "s"))
    (letE "a" .int (int 20) (letE "b" .unit (perform "Log" "op" "a") (perform "Log" "op" "a"))))
  (var "t"))) = "40"

-- A generator: each `Next` gives the value it is resumed with.
#guard result (with1 "Next" .int "n" "k"
    (letE "one" .int (int 1) (letE "m" .int (add "n" "one") (resume "k" "m")))
    (letE "a" .int (int 1) (letE "b" .int (perform "Next" "op" "a") (perform "Next" "op" "b")))) = "3"

#guard result (with1 "Next" .int "n" "k"
    (letE "c" .unit (cancel "k") (resume "k" "n"))
    (letE "a" .int (int 1) (perform "Next" "op" "a"))) = "trap: a continuation consumed twice"

#guard result (with1 "Next" .int "n" "k" (brk "n") (letE "a" .int (int 1) (perform "Next" "op" "a"))) =
  "trap: `with` completed while fibers are suspended"

-- Cancelling runs the deferred expressions of the fiber, with its locals still there.
#guard result (letE "t" .int (int 1) (letE "r" .int
  (with1 "Next" .int "n" "k" (letE "c" .unit (cancel "k") (brk "n"))
    (letE "a" .int (int 41) (defer (letE "s" .int (add "t" "a") (assign "t" "s"))
      (perform "Next" "op" "a"))))
  (var "t"))) = "42"

-- An exit past a `with` cancels the fibers still suspended under it.
#guard result (letE "t" .int (int 1) (letE "r" .int
  (with1 "Stop" .int "n" "j" (brk "n")
    (with1 "Next" .int "n" "k" (letE "z" .unit (perform "Stop" "op" "n") (int 0))
      (letE "a" .int (int 41) (defer (letE "s" .int (add "t" "a") (assign "t" "s"))
        (perform "Next" "op" "a")))))
  (add "t" "r"))) = "83"

-- A pointer that outlives its local traps when it is used.
#guard result (letE "p" (.ptr .int) (letE "x" .int (int 5) (addr "x")) (load .int "p")) =
  "trap: dangling pointer"

/-! ## Exits and suspensions in deferred statements (§8.8)

The clause of an `fn` operation may perform an effect that exits or suspends, so typing
cannot keep these out of a deferred statement. -/

def log (e : Eff) (body : Exp) : Exp :=
  with1 "Log" .int "n" "j" (letE "u" (sigs e "op").res (perform e "op" "n") unit)
    (letE "a" .int (int 1) (defer (perform "Log" "op" "a") body))

#guard result (with1 "Stop" .int "n" "j" (brk "n") (log "Stop" (int 0))) =
  "trap: an exit left a deferred statement"
#guard result (with1 "Stop" .int "n" "j" (brk "n") (with1 "Halt" .int "n" "j" (brk "n")
  (log "Stop" (letE "r" .unit (perform "Halt" "op" "a") (int 0))))) =
  "trap: an exit left a deferred statement"
-- A suspension goes on where it was, also when an exit runs the statement.
#guard result (with1 "Next" .int "n" "k" (resume "k" "n") (log "Next" (int 7))) = "7"
#guard result (with1 "Next" .int "n" "k" (resume "k" "n") (with1 "Halt" .int "n" "j" (brk "n")
  (log "Next" (letE "r" .unit (perform "Halt" "op" "a") (int 0))))) = "1"
#guard result (with1 "Next" .int "n" "k" (letE "c" .unit (cancel "k") (brk "n"))
  (log "Next" (int 7))) = "trap: an exit left a deferred statement"

/-! ## Loops and labels -/

/-- `{ i := 0; while i < 3 { i = i + 1; body }; i }`, in a `with`-free scope with `t`. -/
def upTo3 (body : Exp) : Exp :=
  letE "i" .int (int 0) (letE "n" .int (int 3) (letE "one" .int (int 1) (letE "w" .unit
    (loop (lt "i" "n") (letE "j" .int (add "i" "one") (letE "a" .unit (assign "i" "j") body)))
    (var "i"))))

#guard result (upTo3 unit) = "3"
-- A `break`: `leave` for a label around the loop.
#guard result (label "out" .int (upTo3 (letE "two" .int (int 2) (letE "c" .bool (lt "i" "two")
  (ite "c" unit (leave "out" "i")))))) = "2"
-- A clause leaves a label outside its `with`, and the deferred expressions between run.
#guard result (letE "t" .int (int 0) (letE "r" .int (label "l" .int
    (with1 "Stop" .int "n" "j" (leave "l" "n")
      (letE "a" .int (int 5) (defer (letE "s" .int (add "t" "a") (assign "t" "s"))
        (letE "u" .unit (perform "Stop" "op" "a") (int 0))))))
  (add "r" "t"))) = "10"
-- Without the typing rules, a function can take a label out of its scope.
#guard result (call (label "l" (.clo .unit .int []) (lam "u" .unit [] (leave "l" "u")))) =
  "stuck: leave"

/-! ## Several operations -/

#guard result (handle "Pair" .int "x" "k"
    (fun op => if op = "first" then int 1 else int 2)
    (letE "u" .unit unit (letE "a" .int (perform "Pair" "first" "u")
      (letE "b" .int (perform "Pair" "second" "u") (letE "c" .int (add "b" "b") (add "a" "c")))))) =
  "5"

end GammaCore.Examples
