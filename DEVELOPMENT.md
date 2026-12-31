# Sugya Development Guide

This document describes how to safely extend Sugya 0.7.2. It is intended for
future contributors and for continuing development after the current
compiler/runtime split has been established.

The current language, object, string, and build behavior is described in
[README.md](README.md).

## 1. Development goals

Sugya is intentionally small. Its implementation favors:

- direct, readable code over generalized frameworks
- a compact compiler with a small set of explicit phases
- native System V x86-64, ARM64, and Windows x64 MASM output
- static validation of types and declarations
- explicit reference counting for strings and objects
- regression tests that execute generated programs

New work should preserve these properties unless the project deliberately
changes its architecture.

When adding a feature, prefer to make it:

1. parseable by the existing lexer
2. validated during the first pass
3. emitted by the second pass
4. covered by positive and negative tests
5. documented in `README.md`

## 2. Feature status

The following matrix distinguishes current behavior from intended future
work. A feature listed as "Planned" is not yet implemented unless its current
behavior is explicitly described elsewhere in this guide.

| Capability | Status | Current behavior or next step |
|---|---|---|
| Classes | ✅ | Declared with `מינא`; fields define the positional constructor. |
| Constructors generated from fields | ✅ | Constructor arguments are positional and type checked. |
| Custom constructors | ✅ | `בנה(...)` inside a class initializes a newly allocated instance. |
| Instance methods | ✅ | Methods receive `דידי` as a borrowed object reference. |
| Shared object references | ✅ | Assigning an object variable aliases the same mutable object. |
| Automatic reference counting | ✅ | Strings and objects use the runtime `Value` reference count. |
| Freeing circles of objects | ✅ | `collect()` finds what reference counting misses. |
| Objects inside objects | ✅ | Fields may hold objects of any class, also one declared later. |
| Empty references | ✅ | `דילמא` before a class allows `ליכא`. |
| Inheritance | ✅ | `תולדת` names one parent; `אב` calls its version of a method. |
| Polymorphism | ✅ | An overridden method is chosen by the class of the object. |
| Private and public members | ✅ | `צניעא` limits a field or method to the class that declares it. |
| Interfaces | ✅ | `תנאי` lists methods; a class implements it with `מקיים`. |
| Arbitrary class names | ✅ | Identifier rules allow non-reserved UTF-8 names. |
| Arbitrary property names | ✅ | Fields may use any valid, non-duplicate identifier. |
| Arbitrary method names | ✅ | Methods may use any valid, non-reserved identifier. |
| Multiple classes | ✅ | More than one class can be declared in one program. |
| Multiple independent instances | ✅ | Separate constructor calls allocate separate objects. |
| Objects as properties | ✅ | Chained access such as `א.בית.עיר` is supported. |
| Arrays | ✅ | Built-in growable `סדרא` of any type. |
| Nested arrays | ✅ | An array may hold arrays or maps, to any depth. |
| Maps | ✅ | Built-in `מילון` from integers or text to any type. |
| Characters | ✅ | `אות` holds a code point; `ש.אות(נ)`, `אות(...)` and `.קוד()`. |
| Async functions | ✅ | `אדהכי` before `מהלך`, `המתן` and `הבטחה`, on one thread. |
| Exceptions | ✅ | `נסי`, `תירוץ`, `לבסוף` and `קשיא`, also for errors of the runtime. |
| Objects as function arguments | ✅ | Parameters may be typed as text or a class. |
| Returning objects from functions | ✅ | A return type precedes the function name. |

The status matrix should be updated whenever a feature is implemented or
when a planned feature's design changes.

## 3. Repository map

### Compiler

`sugya.cpp` contains the complete compiler.

The important pieces are:

- `lexClassic()` — classic tokenization
- `lex()` — word-mode translation and comments
- `compile()` — first pass, signature collection, body splitting, and output
- `statement()` — statement code generation
- `expr()` — expression code generation
- `callFunction()` — call setup and argument placement
- `construct()` — object allocation and constructor field setup
- `primary()` — operands and chains of fields, elements and method calls
- `createArray()`, `arrayLiteral()` and `arrayMethod()` — built-in arrays
- `assignThroughIndex()` — assignment to an element, or to a field beyond one
- `fieldOffset()` — class field lookup
- `cleanup()` — local reference release
- `Target` — the interface between the compiler and a backend
- `X86`, `WindowsX86`, and `Arm64` — the backends

Only the backends contain machine instructions. A new instruction sequence
needs an operation in `Target` and an implementation in every backend.

The compiler currently has one `Compiler` instance and uses maps/vectors to
store declarations and generated state.

### Runtime

`runtime.c` contains operations that are difficult or unsafe to emit directly:

- input, files, arguments and the environment
- division errors
- allocation
- reference counting
- UTF-8 string copying
- string joining
- array growth, access and bounds checks
- the `חושבנא` functions
- printing

The runtime is linked into every generated executable.

### Network

`network.c` implements `רשתא` with libcurl. The launcher links it only into programs that
use it. It accepts only HTTP and HTTPS, so that an address cannot name a file, and an
HTTPS address cannot lead to an HTTP one. Test it with `sh test-network.sh`, which needs
Python for its server.

### Tasks

`async.c` implements async functions and promises. It is linked only when the assembly calls
`sugya_task_`, and `network_async.c` only when it calls `sugya_net_start_`. A program without
them must not contain any symbol of these files, so `runtime.c` knows nothing about tasks.
`window.c` is compiled with `SUGYA_ASYNC` for programs that have both, and then asks
`async.c` how long it may wait.

Each task has a stack of its own, and `sugya_task_switch` changes from one to another. On
Windows, tasks are fibers. A stack is needed because generated code keeps operands on the
stack, and `-O` keeps variables in registers. `switch_to` must save all registers that calls
preserve.

`step()` does one thing at a time, in the order of JavaScript: first jobs, which continue
what waited for a promise, then timers and requests. The main program has no stack to return
to, so when it waits it calls `step()` itself.

The label of an async function is a wrapper from `startTask()`, which moves the arguments to
a new task and starts the body. So a call, also through a dispatcher, is like any other.

### Exceptions

A program is `catching` if it uses `נסי`, `קשיא` with a value or a class that inherits from
`תקלה`, which `usesExceptions()` finds before the first pass. Any other program must compile to
the same assembly as without this feature, and contain none of its symbols. The launchers and
tests compile `runtime.c` and `async.c` with `SUGYA_EXCEPTIONS` when the assembly contains
`sugya_land`.

In a catching program:

- The first slot of every frame, `[rbp-8]`, holds the address of a landing pad. The code stores
  it before each call that can throw, and for a call of the runtime also stores the frame in
  `sugya_frame`.
- To throw, the runtime sets `sugya_error` and calls `sugya_land` with that frame, which jumps
  to its pad. C frames in between are dropped, so nothing may be left for them to do.
- A pad, from `emitPads()`, releases the temporaries on the stack and the variables that exist
  at that point. Then it goes to the `נסי` of the function, or to the pad of the caller.
- `Target::saved` lists the operands on the stack, and `own()` marks those that hold a
  reference. A new operation that pushes or pops operands must keep this list right.
- The pad of the main program calls `sugya_uncaught()`. An async function gives its error to
  its promise, and `check_unhandled()` ends the program if nobody waits for it.
- `לבסוף` is compiled once. Hidden variables hold why it was entered, and the error or result.
- The main program and async bodies save the registers that calls preserve, and variables are
  not kept in registers, since a pad could not know what they held.

A function of the runtime that takes over references and then fails must release them first, with
`LOSE()`. It does nothing in other programs, where failing ends the process. Use `sugya_die()`
for an error that must not be caught, such as a lack of memory. A runtime function that cannot
throw may be added to `safe` in the compiler, which then stores no pad before it.

### Window

`window.c` implements `כוותא`: components, layout, text editing and scripts. It
draws and reads input only through the functions in `window.h`, which each system
implements in one file:

| File | Uses |
|---|---|
| `window_mac.m` | Cocoa, Core Graphics, Core Text |
| `window_linux.c` | GTK 3, Cairo, Pango |
| `window_windows.cpp` | Win32, GDI+, Uniscribe |

A file must import `כוותא` with `אייתי כוותא`, which `compile()` accepts only
before any other statement. `כוותא` is then a type whose value is an empty
object, since the state of the one window is in `window.c`. A call directly on
`כוותא` does not create that object.

&lrm;`אירועים` works in the same way. Importing `כוותא` also adds the shape classes in
`importShapes()`. Their objects have ordinary fields, in the order that
`window.c` expects, and `window.c` keeps a reference to each until it is removed.

&lrm;`חושבנא` is also imported this way, but its `sugya_math_` functions are in
`runtime.c`, so using it does not link the window files. Add a function there and
to `mathForms` in `importedMethod()`; its `EXTERN` line for Windows is automatic.
`עלמא` (`sugya_world_`) and `כתבא` (`sugya_file_`) work in the same way. All input
goes through `next_byte()`, so do not read `stdin` in another way.

&lrm;`כל כמה ש` compiles like `אי`, since the loop around it provides the frames.

Add a component to `window.c`, and its name and arguments to `importedMethod()` in
the compiler. A name may have several forms with different arguments. A form
marked automatic leaves the position to the layout. The launchers and tests link
these files only when the assembly calls `sugya_window_`.

All drawing goes to a bitmap that is copied to the window once per frame. After
each event the program draws twice, so that a change made late in a frame also
reaches what was drawn earlier. An animation draws each frame once.

Focus, scrolling and dragging outlive a frame. They belong to an `Id`, made from
the place of the component in the layout, or from its position if it has one.

`SUGYA_WINDOW_SCRIPT` replaces the window and the user, for tests. It needs no
display:

```sh
SUGYA_WINDOW_SCRIPT='click 265 227; save /tmp/frame.png' ./sugya run examples/window.sugya
```

Commands are separated by semicolons, and each is one event:

| Command | Meaning |
|---|---|
| `click X Y`, `press X Y`, `release X Y`, `move X Y` | mouse, in pixels of the saved image from its top left corner |
| `scroll N` | wheel, downward if positive |
| `type TEXT` | type text |
| `key NAME` | a key as `אירועים.נלחץ` names it, such as `פקודה+v` |
| `hold NAME`, `let NAME` | keep a key down, and release it |
| `delete` | Backspace |
| `wait MS` | advance `כוותא.זמן()`; with async functions, also wait that long |
| `resize W H` | resize the window |
| `save PATH` | write the last frame as PNG |

Test with `sh test-window.sh`. Fonts differ between systems, so tests must not
depend on the width or height of text.

### Launcher

`sugya` is a shell launcher. Its main commands are:

- `run` — compile, link, and execute
- `asm` — print generated assembly
- `build` — create a native executable
- `check` — compile only, and report errors
- `new` — create a starter program

`sugya.cmd`, the Windows launcher, has only the first three. The VS Code
extension recognizes a launcher by the `build|run|asm` in its usage line, so
keep that text. Test launcher changes with `sh test-cli.sh`.

The launcher caches a compiled `sugya.cpp` executable in `.sugyac-<system>-<host>`.
`SUGYA_ARCH` selects the output architecture and defaults to the host.

### Package manager

`sugya` passes the package commands to `package.sh`. The registry is a Git repository
without a server. Its file `packages/NAME` has a line for each version:

```text
1.0.0 https://github.com/owner/words.git 0123456789abcdef0123456789abcdef01234567
```

Git checks that a download is the commit that the line names. Lines are only added,
never changed. Whoever accepts changes to the registry decides who may use a name.

`resolve()` reads what is needed into a temporary folder, and `install_chosen()` puts it
in place, so a failure before that leaves the project as it was. Names from downloaded
files become folders, so `check_name()` must accept each one first. Nothing in a package
is executed during installation, but `check_package()` runs its test.

Only `כתבא`, `רשתא` and `עלמא` reach outside the program, so `permit()` in the compiler closes them
to files of a package, unless `sugya.package` of the project allows it. It looks at the
file that contains the call, since imports are shared by all files. `importedPath()`
keeps the imports of a package inside its folder, or its files would count as part of the
project. A new module that reaches outside must be added to `permit()`. Text from a
source file must never reach the assembly except as numbers.

`check_package()` tests one version in a project of its own. `publish` uses it, and so does
`sugya verify [COMMIT]`, which runs in a checkout of the registry and checks every line
added since that commit, by default `origin/main`. It is meant for pull requests to the
registry, because not every line has to come from `publish`.

The registry keeps the code of each version as the tag `NAME/VERSION`, at the commit
that its line names, so that it stays when the author removes it. `publish` pushes the
tag together with the line, atomically. `sugya archive`, in a checkout of the registry,
creates the tags of lines that have none, such as those merged from pull requests, and
refuses a tag that names another commit. `download()` fetches the tag from the registry
first, and uses it only if it is the commit from the registry or the lock file; otherwise
it downloads from the author. A shallow clone of the registry, as `load_registry()`
makes, does not download the tags.

`importedPath()` in the compiler finds `"@NAME"` in the closest `sugya_packages` folder
above the file. A package uses the packages of the project that installed it.

`SUGYA_REGISTRY` selects another registry. `test-cli.sh` uses one in a local folder.

### Tests

`test.sh` compiles the compiler, generates temporary programs, links them,
executes them, and checks stdout and error behavior.

The test suite is both a language test and a compiler test. A change should
normally be validated with both default and optimized compilation.

### Examples and generated assembly

The `.sugya` files are executable examples and test fixtures.

Files named `*-mac.s` are generated Intel macOS assembly snapshots.
Files named `*-mac-O.s` are optimized snapshots.

Do not treat generated `.s` files as source of truth. The compiler and
runtime are source of truth.

## 4. Build and test workflow

Compile the compiler directly:

```sh
c++ -std=c++17 sugya.cpp -o sugya-test
```

Generate assembly:

```sh
./sugya asm example.sugya
./sugya asm example.sugya -O
```

Run a program:

```sh
./sugya run example.sugya
./sugya run example.sugya -O
```

Run the full regression suite:

```sh
sh test.sh
OPT=-O sh test.sh
```

On a Mac the suite also links every example for the other architecture. Set
`ARCH=x86_64` on Apple silicon to run the x86-64 suite through Rosetta. The
suite also runs on ARM64 Linux, for example in a container, and on Windows from
Git Bash with `cl` and `ml64` on the `PATH`.

GitHub Actions can run the suite on every platform, but only when started by
hand. Use **Run workflow** on the Actions page, or:

```sh
gh workflow run test.yml --ref <branch> -f platform=windows
```

The platform is `all`, `linux`, `macos` or `windows`. GitHub offers this once
the workflow is on the default branch.

The optimized suite is important because `peephole()` rewrites assembly
text. A feature may compile correctly in default mode but fail after
optimization.

When debugging a generated program:

```sh
./sugya asm file.sugya > /tmp/file.s
cc /tmp/file.s runtime.c -o /tmp/file -lm
/tmp/file
```

Use `SUGYA_TRACE=1` to inspect reference-count operations:

```sh
SUGYA_TRACE=1 ./sugya run alias.sugya
```

## 5. Compiler architecture

### Phase 1: source collection

`read()` splits a file into rows of tokens, after the rows of the files that it
imports. `line` counts through all files, and `place()` turns it back into a file
and a line for an error message.

`compile()` goes through the rows and performs the first pass.

It:

- removes a UTF-8 BOM when present
- detects the `לשנא דארמית` header
- tokenizes each line
- recognizes brace-based block syntax
- collects class definitions
- collects function signatures
- separates function bodies from main-program statements
- validates structural nesting

The first pass intentionally does not emit code. It must know all function
signatures before the second pass begins.

### Phase 2: code generation

The second pass calls `emit()` for:

- the main program
- every declared function

Each emitted function has independent compiler state:

- `slots` (byte offsets below the frame pointer)
- `types`
- `returned`
- `code`

The current function name is stored in `current`.

The generated assembly is built in a temporary `code` stream and appended to
the final output after the function's stack frame is known.

### Expression model

Every expression leaves its result in `RAX` or `X0`.

The expression compiler uses:

- `target.push()` to save an operand
- `target.pop()` and related operations to restore one
- `number()` to reject text where a number is required
- `convert()` to change a number to the type that its destination requires
- `target.runtime()` to call C runtime helpers with correct stack alignment

Every number takes one 64-bit register or slot, whatever its type. Narrow integers
are sign-extended, a `צף` has its bits in the low half, `עשרוני` counts millionths,
and `קבוע` counts units of 2^-32. `numericBinary()` emits instructions for the type
of the operands. Only `*` and `/` of `עשרוני` and `קבוע`, `%` of `צף` and `כפול`,
and some conversions call the runtime. The `Kind` numbers must match `runtime.c`.
A value stored without `convert()` would be read with the wrong bits.

The x86-64 backend tracks pending stack values in `depth`. Nested calls and expressions may
temporarily leave values on the stack. The backend adjusts the stack before
calls to preserve 16-byte alignment. On ARM64 each saved value takes 16 bytes,
so the stack is always aligned.

### Statement model

`statement()` recognizes the current token sequence and emits instructions.

It is responsible for:

- declarations and assignments
- printing
- conditions and loops
- break and continue
- returns
- object field assignments
- method calls

When extending the language, preserve the rule that one source statement is
one line. A statement must consume every token or report an error.

## 6. Type and declaration rules

The compiler uses a small static type system.

### Integer and text

The `types` map records the type of each variable: `מנינא`, `מילתא`, a class
name, or `סדרא` followed by one of these. `managed()` is true for all but
`מנינא`: text, objects and arrays are counted references.

Variables cannot change type after declaration.

Text methods are listed in the table in `textMethod()`: the runtime function,
argument types and return type of each. To add one, add a row, a `sugya_text_`
function that consumes its text and array arguments, and an `EXTERN` line in
`WindowsX86::header()`. Comparisons call `sugya_text_compare`.

Text expressions own one reference. A join or print consumes its inputs.

### Characters

&lrm;`אות` is a code point in one 64-bit register or slot. `isCharacter()` is true for it
unless a class or an interface has that name, and `managed()` is false for it, so it
needs no reference counting. It is not `numeric()`, so arithmetic and conditions reject
it. A comparison with another `אות` uses the integer instructions. When the other side
is a text literal of one character, `characterLiteral()` emits its code point instead
of the text. `joinable()` turns an `אות` into text with `sugya_text_character`, for `צרף`
and printing.

Only `sugya_character` and `sugya_text_code` make an `אות` from a number or text, and they
reject what is not a code point of a character. `ש.אות(נ)` decodes the UTF-8 at a position.
The compiler must preserve ownership rules when changing expression behavior.

### Objects

The type of an object variable is its class name.

An object assignment can only:

- construct a new object of the declared class
- alias an existing object of the same class
- take the result of a call returning that class

The compiler rejects object-to-integer or integer-to-object conversions.

The `classes` map stores field names and field types. Field addresses are
computed at compile time from the field order.

Fields may refer to any class, so their types are checked after the first pass.
`checkCreation()` rejects a class of which no first object could be created.

### Empty references

&lrm;`דילמא` followed by a class or an interface is a type of its own, whose values are
objects or null. `ליכא` has the type `nothing`, which fits every such type.

A null reference must never reach code that expects an object. `accept()` allows a
`דילמא` where its class is required, and emits `sugya_present`, which stops the
program if it is null. `primary()` does the same before a field or a method. Use
`accept()` and not `fits()` for the value of an expression.

A plain assignment to a field walks its path in generated code, without checks. If
anything on the path is a `דילמא`, `statement()` uses `assignThroughIndex()`.

`sugya_retain` rejects null, which reveals a field that `בנה` has not set yet. For a
`דילמא`, use `sugya_retain_maybe`.

### Arrays

Arrays are implemented by runtime calls, so backends have no array instructions.
A new runtime function also needs an `EXTERN` line in `WindowsX86::header()`.

The runtime consumes the array reference it receives, so `primary()` retains a
borrowed array first. This keeps the array alive while an index or value is
evaluated. An element assignment evaluates the array, the index and then the
value. A plain field assignment instead walks its path after the value.

### Maps

The type of a map is `מילון`, the type of its keys and that of its values, joined by
spaces. In the runtime it is an object of three arrays, so releasing it needs no
code of its own. `sugya_map_` functions consume the map and any key or value.

`innermost()` finds the class inside nested arrays and maps.

### Functions

Functions store:

- a generated label
- an ordered list of typed arguments
- a return type

Owner classes are stored in `owners`. Untyped arguments and returns are
integers. Signature types are checked after the first pass. Methods receive
`דידי` as a borrowed object reference in the first argument register.

The maximum argument count is six, including `דידי`, because the System V
calling convention provides six argument registers. ARM64 has eight, but the
limit is the same so that programs stay portable.

A function returning a managed type must return on every path. `returned` and
the `Block` fields track this. A return inside a loop does not count.

### Declaration order

The first pass discovers function signatures before emitting code, so later
definitions can be called by earlier definitions.

A variable declared inside a block belongs to it. `Block::names` lists the
variables of a block, and `leaveScope()` releases and forgets them at its end.
`slots` and `types` hold only the variables that exist at the current point, so
`הדר` releases exactly those, and `פוק` and `זיל` release those of the blocks they
leave. Every variable has a stack slot of its own, counted by `variables`.

&lrm;`כל נ` is compiled by `countedLoop()`. The limit, the array and the position are
hidden variables in `Block::held`, which are released once, after the loop.

## 7. Memory and ownership rules

This is the most important area to preserve when changing the compiler.

### Value layout

Every allocated string and object starts with:

```text
offset 0: reference count
offset 8: managed-field mask
offset 16: first field or UTF-8 data
```

The runtime's `Value` layout must remain compatible with generated assembly.

### Object field mask

The constructor sets a bit mask where each bit indicates that a field contains
a reference-counted text value or object.

The runtime uses this mask to release those fields when the object reaches zero
references.

The two highest mask bits are reserved for arrays. One marks an array and the
other marks counted elements. The fields of an array are its length, its capacity
and a pointer to a separate buffer, which can move when the array grows. Generated
code never reads them.

Bit 30 marks an object that can be part of a circle, and bit 31 is used only during
a collection. Bits 32 to 61 hold the class number of an object, which selects its
methods.

If a new reference-bearing field type is added, update:

- the class field model
- constructor mask generation
- runtime field release behavior
- assignment and cleanup code
- tests for object destruction

### Assignment rules

For managed text or object assignment:

1. retain the new value
2. store the new value
3. release the old value

The compiler emits this sequence for managed variables and fields. An assigned
expression already owns its reference, which covers the first step.

The ordering is deliberate. Retain-before-release protects the case where the
new and old values are the same object.

### Calls

- The callee owns its managed arguments and releases them in `cleanup()`.
- The caller owns a managed result.
- &lrm;`דידי` is borrowed. `cleanup()` skips it.
- A receiver held in a variable is borrowed directly. Any other receiver is
  retained for the call, because the call may replace the field holding it.

### Circles

Objects that refer to each other keep their counts above zero. `collect()` in
`runtime.c` finds them by trial deletion:

1. It subtracts every reference that one object holds to another. What remains in a
   count comes from variables and running code.
2. Whatever still has a count is in use, and so is everything that it leads to.
   These get their references back.
3. The rest is freed.

Three rules keep this correct:

- Every reference must be counted, or borrowed from one that is. A reference that is
  held without either would let `collect()` free an object in use.
- Only `sugya_object()` collects, before it allocates. Generated code calls it
  directly, so no runtime function is then in the middle of a change.
- `reaches()` decides which classes are `cyclic`. Only their objects get bit 30, and
  two links in front of the value that join them in a ring. Every circle includes
  such an object, since arrays and maps cannot contain themselves without one.

It runs when `held`, the size of all values, has doubled since the last time, and
not below 1 MB. This keeps the total time in proportion to the memory requested.

A chain of objects can be long, so neither `sugya_release()` nor `collect()` may use
recursion.

Set `SUGYA_COLLECT=1` to collect before every new object that can be part of a
circle. This makes a missing count show up at once. The tests in `circles()` run
each program both ways.

### Cleanup

`cleanup()` releases local managed values at function exit.

The return path must evaluate the return expression before cleanup. The
compiler currently emits cleanup after evaluating `הדר`.

Changing control-flow generation requires checking all paths:

- normal fall-through
- explicit return
- loop break
- loop continue
- branch completion

### Trace mode

Set `SUGYA_TRACE=1` to verify:

- allocations
- retains
- releases
- final frees

With tracing on, a last collection runs when the program ends, so a value that is
still not freed is a leak.

The trace output is useful for finding:

- leaked values
- premature frees
- missing retains
- aliasing mistakes

### Promises

A promise is an object of three fields: whether it is settled, its result, and what waits for
it. The mask marks the result if it is counted, so `release` and `collect()` need no special
case. Whoever settles a promise holds a reference to it until then.

- Every reference on the stack of a waiting task is counted, so `collect()` sees it as in use.
- &lrm;`דידי` is borrowed, but the caller may be gone when a task continues. The task therefore
  holds a reference to it, from `sugya_task_receiver()`.
- Only one task runs at a time, and it changes only in `המתן`, in `כוותא.פעיל()` and when an
  async function starts or ends. No runtime function is then in the middle of a change.

## 8. Calling convention

### x86-64

Generated functions use the System V x86-64 ABI.

Arguments are placed in:

```text
RDI
RSI
RDX
RCX
R8
R9
```

Methods place the borrowed `דידי` receiver in `RDI`.

The compiler currently saves incoming arguments into stack slots when the
function starts:

```text
mov [rbp - 8], rdi
mov [rbp - 16], rsi
...
```

The stack frame is aligned to 16 bytes. `X86::call()` adds padding when `depth`
is odd.

### ARM64

Arguments are placed in `X0` to `X5`. `X0` is also the result, so
`resultArgument()` emits nothing. `X29` is the frame pointer. `X1`, `X2`, `X9`
and `X10` are scratch registers. `X18` is reserved by Apple and must not be used.

Apple passes variadic arguments on the stack, unlike other ARM64 systems.
Generated code must therefore not call `printf`. It calls
`sugya_print_number()` instead. Division checks are explicit, because `SDIV`
does not trap.

### Windows x64

`WindowsX86` emits MASM syntax for `ml64.exe`. It uses the Microsoft x64 ABI:

- integer arguments arrive in `RCX`, `RDX`, `R8`, and `R9`
- the caller reserves 32 bytes of shadow space
- arguments after the fourth are placed on the stack
- the stack is 16-byte aligned before a call

`WindowsX86::prepareCall()` reserves the shadow and stack-argument area.
`WindowsX86::call()` restores the caller stack after the call.
`WindowsX86::storeParameter()` reads register arguments or stack arguments
into the callee's local slots.

`WindowsX86::function()` touches each page of a frame of 4096 bytes or more,
because Windows commits stack pages in order. MASM limits a source line to 512
characters, so `literal()` splits long text. The peephole optimizer is shared
with `X86`.

### Optimizer

With `-O`, `peephole()` rewrites the lines of the whole program:

- `allocateRegisters()` moves the most used variables of each function to
  registers that calls preserve. A use in a loop counts for more. The slot of the
  variable keeps the previous value of the register. Windows does not do this.
- `threadConditions()` makes `ובהדי` and `או` in a condition jump directly to
  where the branch leads, instead of making a value and testing it.
- the rest folds constants and moves, and drops the checks of a division by a
  constant other than 0 and -1.

These depend on the exact text that the backends emit. After a change there, run
the suite with `OPT=-O` too. It also checks the assembly of one loop.

A text that is joined to keeps its length in the upper half of its mask. In
`א = א צרף ב` the variable gives its reference to `sugya_join()`, which then adds
to the text in place.

The Windows backend supports x86-64 Windows only; ARM64 Windows requires a separate backend.

Do not change call alignment without testing:

- nested calls
- recursive calls
- calls with an odd number of pending stack values
- runtime calls from expressions
- optimized assembly

## 9. Adding a language feature

Use the following checklist.

### A. Define syntax

Choose whether the feature belongs in:

- classic syntax
- word syntax
- both

Add any new word aliases to the `aliases` map in `lex()`.

Update `identifier()` if the new word must be reserved.

### B. Define semantics

Specify:

- accepted operands
- result type
- evaluation order
- short-circuit behavior
- ownership behavior
- error behavior

Do not infer semantics from existing operators without documenting the
distinction.

### C. Add parsing or recognition

Add the token handling to:

- `lexClassic()` or `lex()`
- the first pass in `compile()`, if declarations or structural nesting change
- `statement()` or `expr()`, if code generation changes

If the feature introduces a block, update block collection and closing rules.

### D. Emit assembly

Add the generated instructions to `statement()` or `expr()`.

Emit code through `target`, never directly. Keep expression results in the
result register.

Use `target.push()` and `target.pop()` for operands that must survive a nested
expression or call.

Use `target.runtime()` for C runtime calls.

### E. Add errors

Use `runtime_error()` with a clear Hebrew error message. The top-level
`main()` reports:

```text
קשיא בשורה <line> — <message>
```

Errors should be detected at compile time when possible.

For runtime failures, use a runtime helper and make the failure explicit.

### F. Add tests

Add positive tests to `test.sh`.

Add negative tests for:

- malformed syntax
- invalid types
- missing declarations
- invalid field or method names
- incorrect argument counts
- runtime errors

Run both:

```sh
sh test.sh
OPT=-O sh test.sh
```

### G. Update documentation

Update `README.md` for current language behavior.

Update this guide when architecture or contributor workflow changes.

## 10. Adding a runtime operation

Runtime operations should be added to `runtime.c` only when they are:

- shared by generated programs
- difficult to express in generated assembly
- concerned with memory, input, errors, or UTF-8 data

The generated compiler must call the runtime using the expected ABI.

When adding a runtime function:

1. declare its C signature clearly
2. check integer overflow and allocation failure
3. preserve the `Value` layout
4. update generated calls in `sugya.cpp`
5. add tests for success and failure
6. document the behavior in `README.md`

The runtime is single-threaded, and tasks take turns. Do not introduce concurrency
assumptions without revisiting reference-counting and allocation behavior.

## 11. Adding a class or object feature

Object features are especially sensitive because they affect:

- compile-time field types
- constructor layout
- reference counting
- assignment
- cleanup
- method calls

Before adding a feature, inspect:

- `classes`
- `types`
- `owners`
- `construct()`
- `primary()`
- `fieldOffset()`
- `statement()` object assignment handling
- `runtime.c` object release behavior

A subclass starts with the fields of its parent, so their offsets never change and
`fits()` can accept it wherever the parent is required. `declared` holds the parent
and the number of each class. `createObject()` puts the number in the upper half of
the runtime mask, whose low 30 bits mark the counted fields.

`methodLabel()` calls a method directly unless a subclass of the known class
replaces it. Otherwise it calls a dispatcher, which `Target::dispatch()` emits after
all functions. It compares the class number and jumps, leaving the arguments alone.

The methods of an interface are entries in `functions` marked `abstract`, which have
no body. A call through an interface always uses a dispatcher.

&lrm;`שוי` between two objects calls `sugya_same`, which compares the references and not
the fields.

## 12. Known limitations

Update this list when a change removes a limitation or adds one.

### Limitations of the language

- A class has one parent, but can implement several interfaces.
- Numbers are integers only.
- Each statement, and each array literal, must fit on one line.
- Functions and classes cannot be declared inside a block.
- A function has at most six parameters. A method has at most five, since `דידי` counts as one.
- A class has at most 30 fields.
- Arrays and maps cannot be printed, joined to text or compared.

### Limitations of windows

- A program has one window.
- On macOS and Windows, the window is not redrawn while the user drags its edge.
- Composed input, such as dead keys on macOS, is not supported.

### Limitations of the tools

- ARM64 Windows is not supported.
- `sugya.cmd` on Windows supports only `run`, `build`, `asm` and `-O`. It has no package manager.
- `רשתא` is not available on Windows.

### Limitations of the compiler

- There is no separate intermediate representation.
- Optimization is limited to small rewrites of the assembly. Registers hold only some variables of a function.
- Reference counting is not safe for use from several threads, so async functions share one.
- A task has a stack of 1 MB, less than the main program.
- With `-O`, a program that uses exceptions keeps its variables in memory.
- After an error of `כוותא` that is caught, or an assignment to a field of `ליכא`, a value may
  stay allocated until the program ends.
- Files, `עלמא.שורה()` and requests without `המתן` hold up all tasks.
- The `Value` layout and the calling conventions are fixed.

These limitations can be removed, but each removal should be treated as a
design change rather than a local patch.

## 13. Suggested future architecture

The current compiler is a compact two-pass translator. A larger compiler
would benefit from separating:

- lexical analysis
- syntax parsing
- semantic analysis
- intermediate representation
- assembly generation
- optimization

The current code can be migrated incrementally.

A reasonable sequence is:

1. introduce explicit token and AST structures
2. separate semantic type information from code generation
3. create an intermediate representation for expressions and statements
4. add a proper optimizer

Do not create all of these layers at once. Preserve test behavior at each
step.

## 14. Review checklist

Before submitting a change, verify:

- [ ] Default compilation passes `sh test.sh`
- [ ] Optimized compilation passes `OPT=-O sh test.sh`
- [ ] Window changes pass `sh test-window.sh` on each system
- [ ] New behavior has positive tests
- [ ] Invalid behavior has negative tests
- [ ] No reference-count leak or premature free is introduced
- [ ] Text ownership remains explicit
- [ ] Object aliases remain shared
- [ ] New object construction remains separate
- [ ] Nested calls preserve operand order
- [ ] Stack alignment is preserved
- [ ] Runtime calls use the correct ABI
- [ ] Every applicable backend implements the change
- [ ] Error messages include a source line
- [ ] `README.md` reflects current behavior
- [ ] Generated `.s` snapshots are updated only when intentionally requested

## 15. Safe refactoring principles

When modifying `sugya.cpp`:

- preserve expression result placement in the result register
- preserve stack-depth accounting
- preserve type information in `types`
- preserve first-pass signature discovery
- preserve function-local compiler state
- preserve the exact `Value` layout
- preserve source-line reporting
- preserve classic syntax compatibility
- preserve word-mode compatibility

Prefer small, testable changes. A compiler rewrite is much less safe than
incremental changes backed by the full test suite.
