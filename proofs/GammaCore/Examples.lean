import GammaCore.Machine

/-!
# Running the machine

`#guard` runs these programs when the file is built. The first ones are the forms that
§11.6 and §6.6 reject: run without type checking, each is stuck, so the machine does see
the errors that the theorem excludes.
-/

namespace GammaCore.Examples
open Exp

def sigs : Sigs
  | "Get" => ⟨.fn, .unit, .clo .unit .int []⟩
  | "Leave" => ⟨.esc, .clo .unit .int [], .unit⟩
  | "Give" => ⟨.ctl, .clo .unit .int [], .unit⟩
  | "Log" => ⟨.fn, .int, .unit⟩
  | "Stop" => ⟨.esc, .int, .unit⟩
  | "Halt" => ⟨.esc, .int, .unit⟩
  | "Next" => ⟨.ctl, .int, .int⟩
  | _ => ⟨.fn, .unit, .unit⟩

def fns : List FnDef := [⟨"x", .int, .unit, ["Log"], perform "Log" "x"⟩]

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
#guard result (handle "Get" .int "u" "k" closure5
  (letE "u" .unit unit (call (perform "Get" "u")))) = "stuck: a dead local"
#guard result (call (handle "Leave" (.clo .unit .int []) "g" "k" (brk "g")
  (letE "g" (.clo .unit .int []) closure5 (letE "r" .unit (perform "Leave" "g") (var "g"))))) =
  "stuck: a dead local"
#guard result (call (handle "Leave" (.clo .unit .int []) "g" "k" (brk "g")
  (letE "x" .int (int 5) (letE "g" (.clo .unit .int []) (lam "u" .unit [] (var "x"))
    (letE "r" .unit (perform "Leave" "g") (var "g")))))) = "stuck: a dead local"
/-- A `ctl` clause that calls the closure it was given after cancelling its fiber. -/
def afterCancel : Exp :=
  handle "Give" .int "g" "k"
    (letE "c" .unit (cancel "k") (letE "u" .unit unit (letE "r" .int (callC "g" "u") (brk "r"))))
    (letE "x" .int (int 5) (letE "g" (.clo .unit .int []) (lam "u" .unit [] (var "x"))
      (letE "r" .unit (perform "Give" "g") (int 0))))
#guard result afterCancel = "stuck: a dead local"

/-! ## A function pointer that lost its effect -/

#guard result (letE "f" (.fnptr .int .unit []) (fnref 0) (letE "x" .int (int 1) (callP "f" "x"))) =
  "stuck: no handler"

/-! ## Programs that are allowed -/

#guard result (letE "x" .int (int 5) (call (letE "y" .int (int 1) (lam "u" .unit [] (var "x"))))) = "5"

-- Effects of a callback are handled where it was written, those of its type where it is
-- called.
#guard result (letE "t" .int (int 0) (letE "d" .unit
  (handle "Log" .unit "n" "k" (letE "s" .int (add "t" "n") (assign "t" "s"))
    (letE "a" .int (int 20) (letE "b" .unit (perform "Log" "a") (perform "Log" "a"))))
  (var "t"))) = "40"

-- A generator: each `Next` gives the value it is resumed with.
#guard result (handle "Next" .int "n" "k"
    (letE "one" .int (int 1) (letE "m" .int (add "n" "one") (resume "k" "m")))
    (letE "a" .int (int 1) (letE "b" .int (perform "Next" "a") (perform "Next" "b")))) = "3"

#guard result (handle "Next" .int "n" "k"
    (letE "c" .unit (cancel "k") (resume "k" "n"))
    (letE "a" .int (int 1) (perform "Next" "a"))) = "trap: a continuation consumed twice"

#guard result (handle "Next" .int "n" "k" (brk "n") (letE "a" .int (int 1) (perform "Next" "a"))) =
  "trap: `with` completed while fibers are suspended"

-- Cancelling runs the deferred expressions of the fiber, with its locals still there.
#guard result (letE "t" .int (int 1) (letE "r" .int
  (handle "Next" .int "n" "k" (letE "c" .unit (cancel "k") (brk "n"))
    (letE "a" .int (int 41) (defer (letE "s" .int (add "t" "a") (assign "t" "s"))
      (perform "Next" "a"))))
  (var "t"))) = "42"

-- An exit past a `with` cancels the fibers still suspended under it.
#guard result (letE "t" .int (int 1) (letE "r" .int
  (handle "Stop" .int "n" "j" (brk "n")
    (handle "Next" .int "n" "k" (letE "z" .unit (perform "Stop" "n") (int 0))
      (letE "a" .int (int 41) (defer (letE "s" .int (add "t" "a") (assign "t" "s"))
        (perform "Next" "a")))))
  (add "t" "r"))) = "83"

-- A pointer that outlives its local traps when it is used.
#guard result (letE "p" (.ptr .int) (letE "x" .int (int 5) (addr "x")) (load .int "p")) =
  "trap: dangling pointer"

/-! ## Exits and suspensions in deferred statements (§8.8)

The clause of an `fn` operation may perform an effect that exits or suspends, so typing
cannot keep these out of a deferred statement. -/

def log (e : Eff) (body : Exp) : Exp :=
  handle "Log" .int "n" "j" (letE "u" (sigs e).res (perform e "n") unit)
    (letE "a" .int (int 1) (defer (perform "Log" "a") body))

#guard result (handle "Stop" .int "n" "j" (brk "n") (log "Stop" (int 0))) =
  "trap: an exit left a deferred statement"
#guard result (handle "Stop" .int "n" "j" (brk "n") (handle "Halt" .int "n" "j" (brk "n")
  (log "Stop" (letE "r" .unit (perform "Halt" "a") (int 0))))) =
  "trap: an exit left a deferred statement"
-- A suspension goes on where it was, also when an exit runs the statement.
#guard result (handle "Next" .int "n" "k" (resume "k" "n") (log "Next" (int 7))) = "7"
#guard result (handle "Next" .int "n" "k" (resume "k" "n") (handle "Halt" .int "n" "j" (brk "n")
  (log "Next" (letE "r" .unit (perform "Halt" "a") (int 0))))) = "1"
#guard result (handle "Next" .int "n" "k" (letE "c" .unit (cancel "k") (brk "n"))
  (log "Next" (int 7))) = "trap: an exit left a deferred statement"

end GammaCore.Examples
