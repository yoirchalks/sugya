# Sugya

Sugya is a small Talmudic-Aramaic-inspired programming language that compiles
to native x86-64 or ARM64 code. Its source is UTF-8, and its vocabulary uses
Hebrew and Aramaic words.

This repository contains:

- the Sugya compiler (`sugya.cpp`)
- the C runtime (`runtime.c`)
- the `sugya` command-line launcher
- examples and tutorials
- a VS Code extension
- a regression test suite

If you are learning Sugya, begin with the
[tutorials](tutorials/README.md). If you want to use the language now, follow
the setup and command examples below.

## 1. Requirements

You need:

- macOS, Linux, or Windows
- an x86-64 or ARM64 host
- a C++17 compiler
- the system C compiler (`cc`)
- a shell

On macOS, install Apple Command Line Tools if `c++` or `cc` is not available:

```sh
xcode-select --install
```

The Unix launcher compiles `sugya.cpp` on first use and stores the compiler in
a local `.sugyac-*` cache.

### Native Windows requirements

Windows support uses the native x64 Microsoft toolchain. It does not use WSL,
Cygwin, or a Unix shell.

Install Visual Studio Build Tools with the **Desktop development with C++**
workload. Open an **x64 Native Tools Command Prompt for Visual Studio**, where
`cl.exe` and `ml64.exe` are available.

The Windows launcher:

- compiles `sugya.cpp` with `cl`
- emits MASM x64 assembly
- assembles it with `ml64`
- compiles `runtime.c` with `cl`
- links the native executable with the MSVC linker

It compiles the compiler and runtime in a temporary directory for each
invocation.

Windows support currently targets x86-64. ARM64 Windows is not yet supported.

## 2. Set up the project

Open Terminal in this repository and make the launcher executable:

```sh
chmod +x sugya
```

Check that it can run:

```sh
./sugya run examples/hello.sugya
```

The expected output is:

```text
שלום עולם!
120
```

The launcher finds `sugya.cpp` and `runtime.c` beside itself, so keep those
three files together.

## 3. Run a Sugya program

The basic command is:

```sh
./sugya run path/to/file.sugya
```

For example:

```sh
./sugya run examples/concat.sugya
```

`run`:

1. compiles the source to assembly
2. links the assembly with `runtime.c`
3. executes the resulting native program

The generated executable is temporary. It is removed when the command ends.

### Run on Windows

From an x64 Native Tools Command Prompt:

```cmd
sugya.cmd run examples\hello.sugya
```

The Windows launcher uses the native MSVC toolchain and produces a native
Windows executable. It does not invoke WSL or a Unix compatibility layer.

Use `sugya.cmd` for all Windows commands:

```cmd
sugya.cmd asm examples\hello.sugya
sugya.cmd build examples\hello.sugya
sugya.cmd run examples\hello.sugya -O
```

`build` creates `examples\hello.exe`. `run` returns the exit status of the
program.

## 4. Create your first program

Create `hello.sugya`:

```text
לשנא דארמית
יהא שם ליהוי "עולם"
תא שמע("שלום " צרף שם)
```

Run it:

```sh
./sugya run hello.sugya
```

Output:

```text
שלום עולם
```

The first line, `לשנא דארמית`, selects word syntax. It must appear exactly at
the beginning of the file. Without that header, the compiler accepts the older
classic syntax.

## 5. Understand the basic language

Sugya uses one statement per line. Indentation is optional.

### Variables

Declare a variable with `יהא` and assign it with `ליהוי`:

```text
יהא גיל ליהוי 35
גיל ליהוי גיל אוסיף 1
```

&lrm;`גיל אוסיף 1` and `גיל בציר 1` on their own are short for this kind of change.

Variables keep their inferred type. A variable cannot later change between
integer and text. The type can also be written before the name, as in
`יהא מנינא גיל ליהוי 35`.

### Constants

Declare a value that never changes with `קבוע`:

```text
קבוע רוחב ליהוי 400
קבוע אמצע ליהוי רוחב פליג 2
```

Giving it another value is a compile error. A constant of the main program is
also known inside functions, unlike a variable, if its value is made only of
numbers, text, operators and other such constants. `קבוע` fixes the name, not
what it refers to: the fields of a constant object and the elements of a constant
array can still change.

### Integers

The word syntax uses:

| Meaning | Word |
|---|---|
| add | אוסיף |
| subtract or negate | בציר |
| multiply | זימני |
| divide | פליג |
| remainder | שיורא |
| equal | שוי |
| not equal | שאני |
| greater than | טפי |
| less than | זוטר |
| and | ובהדי |
| or | או |
| not | לא |

Number words from zero to ten are:

```text
אפס חד תרין תלת ארבע חמש שית שבע תמני תשע עשר
```

Decimal digits are also accepted.

### Types of numbers

A number without a declared type is a `מנינא`, or a `כפול` if it has a decimal
point. Write another type before the name of a variable, constant, parameter or
field, before the name of a function that returns it, or after `סדרא`:

```text
יהא עשרוני מחיר ליהוי 19.90
קבוע צף יחס ליהוי 0.5
```

| Type | Values |
|---|---|
| `מנינא` | 64-bit integer, which wraps around on overflow |
| `קצר` | 16-bit integer |
| `שלם` | 32-bit integer |
| `ארוך` | 64-bit integer |
| `טבעי` | 64-bit integer from 0 to 18446744073709551615 |
| `צף` | 32-bit floating point |
| `כפול` | 64-bit floating point |
| `עשרוני` | exact decimal with 6 digits after the point, up to about 9.2 trillion |
| `קבוע` | binary fixed point, with 32 bits on each side of the point |

Overflow stops the program in every type except `מנינא`, `צף` and `כפול`. These
words are not reserved, so `יהא כפול ליהוי 3` still creates a variable named `כפול`.

Types can be mixed. A number written in the program takes the type of the other
operand if it fits. Otherwise the result has the wider type, in this order: `כפול`,
`צף`, `עשרוני`, `קבוע`, `טבעי`, `ארוך`, `מנינא`, `שלם`, `קצר`. A negative number
cannot meet a `טבעי`, even in a comparison. Assigning to a whole number drops the
fraction. A position in an array or text must be a whole number.

See [examples/22-number-types.sugya](examples/22-number-types.sugya) and
[tutorial 22](tutorials/22-number-types.md).

### Text

Text uses double quotes:

```text
יהא שמא ליהוי "אביי"
```

Use `צרף` to join text and integers:

```text
יהא גיל ליהוי 35
תא שמע("גילי הוא " צרף גיל)
```

The result is a new UTF-8 string.

Text is a built-in class with methods. Text never changes in place: a method
returns a new value.

| Expression | Result |
|---|---|
| `ש[נ]` | the character at position `נ`, as text |
| `ש.מנין()` | length in characters |
| `ש.קטע(מ, עד)` | part from position `מ` up to, not including, `עד` |
| `ש.מקום(חלק)` | first position of `חלק`, or -1 |
| `ש.מכיל(חלק)` | whether `ש` contains `חלק` |
| `ש.פותח(חלק)`, `ש.מסיים(חלק)` | whether `ש` starts or ends with `חלק` |
| `ש.החלף(ישן, חדש)` | every `ישן` replaced by `חדש` |
| `ש.קצוץ()` | no spaces, tabs or newlines at either end |
| `ש.הפוך()` | characters in reverse order |
| `ש.כפול(נ)` | `ש` repeated `נ` times |
| `ש.מספר()` | the integer written in `ש` |
| `ש.שבר()` | the number written in `ש`, as a `כפול`, such as `"-12.5e3"` |
| `ש.אות(נ)` | the character at position `נ`, as an `אות` |
| `ש.חלק(מפריד)` | split into a `סדרא מילתא`; `""` splits into characters |
| `ש.חבר(סדרא)` | join a `סדרא מילתא`, with `ש` between the elements |

```text
יהא שמות ליהוי " אביי, רבא ".קצוץ().חלק(", ")
תא שמע(" | ".חבר(שמות))
```

Compare text with `שוי`, `שאני`, `טפי`, `זוטר` and their `או שוי` forms. Order
follows Unicode code points, so `"א" זוטר "ב"`.

Positions start at 0 and count Unicode code points, so a vowel point or combining
mark counts separately. A position outside the text, a negative repeat count, an
empty `ישן`, or `מספר` on text that is not an integer stops the program with an
error.

&lrm;`שבר` reads a number as JSON writes it: digits, perhaps a point with digits after
it, and perhaps an exponent after `e` or `E`. A sign and spaces around it are allowed.
Text that is not such a number, or a number too large for a `כפול`, stops the program
with an error. It does not depend on the language settings of the computer.

See [examples/text.sugya](examples/text.sugya) and
[examples/gematria.sugya](examples/gematria.sugya).

### Characters

&lrm;`אות` is the type of one character. Its value is the Unicode code point of the
character, so it is not counted like text.

| Expression | Result |
|---|---|
| `ש.אות(נ)` | the character at position `נ` of a text |
| `אות("א")` | the character of a text of one character |
| `אות(1488)` | the character of a code point |
| `ת.קוד()` | the code point of a character, as a `מנינא` |

```text
יהא אות ת ליהוי "{\"שם\": 1}".אות(0)
אי ת שוי "{" ובהדי ת.קוד() שוי 123 { תא שמע("פתיחה " צרף ת) }
```

Characters compare by code point with `שוי`, `שאני`, `טפי`, `זוטר` and their `או
שוי` forms. The other side is a character, or a text of one character written in the
program, after the character. `צרף` and `תא שמע` write the character as text.
Characters have no arithmetic: use `קוד()` and `אות()` to calculate with code points.

A code point that is 0, above 1114111, or in the range 55296 to 57343 that UTF-16
keeps for surrogate pairs stops the program with an error, and so does a text of more
or fewer than one character. Like the types of numbers, `אות` is not reserved, so a
variable may still be named `אות`, and then hides it.

### Printing

Print an integer or text expression:

```text
תא שמע(12)
תא שמע("שלמא עלמא")
```

Print the rest of a line literally with:

```text
תא שמע מילתא This text is printed as written
```

### Comments

&lrm;`פירושא` starts a comment, which continues to the end of the line:

```text
פירושא this line is ignored
```

### Input

Read a signed integer with `בעי()`:

```text
יהא מספר ליהוי בעי()
תא שמע(מספר)
```

&lrm;`אייתי עלמא`, at the top of the file, imports lines of text and the rest of the
world around the program:

| Function | Result |
|---|---|
| `עלמא.שורה()` | the next line of input, as text |
| `עלמא.נשאר()` | 1 if there is more input; waits for it if needed |
| `עלמא.ארגומנטים()` | the arguments given to the program, as `סדרא מילתא` |
| `עלמא.סביבה(שם)` | an environment variable, or empty text |
| `עלמא.זמן()` | milliseconds since the start of 1970 |
| `עלמא.שגיאה(מילתא)` | prints to standard error |
| `עלמא.סיים(קוד)` | ends the program with this exit status, 0 to 255 |

```text
לשנא דארמית
אייתי עלמא
כל כמה ד עלמא.נשאר() {
    תא שמע(עלמא.שורה().הפוך())
}
```

&lrm;`שורה` without more input stops the program with an error, so ask `נשאר` first.

### Files

&lrm;`אייתי כתבא` imports functions for files of UTF-8 text. A relative path starts at
the folder in which the program runs.

| Function | Result |
|---|---|
| `כתבא.קרא(נתיב)` | the whole file as text |
| `כתבא.כתוב(נתיב, מילתא)` | writes the file, replacing what it held |
| `כתבא.הוסף(נתיב, מילתא)` | adds to the end of the file |
| `כתבא.קיים(נתיב)` | whether there is a file or folder with this path |
| `כתבא.מחק(נתיב)` | deletes a file, but not a folder |

If the system refuses, the program stops with an error that includes the reason, unless it
[catches the error](#exceptions).
Text is read and written exactly as it is, so add `"\n"` where a line should end.

See [examples/files.sugya](examples/files.sugya).

### Network

&lrm;`אייתי רשתא` imports functions for text over HTTP and HTTPS:

| Function | Result |
|---|---|
| `רשתא.קרא(כתובת)` | the text at an address |
| `רשתא.שלח(כתובת, מילתא)` | sends text to an address with POST, and gives the answer |
| `רשתא.קיים(כתובת)` | whether there is something at the address |

If there is no answer, or it is an error such as 404, `קרא` and `שלח` stop the program,
so ask `קיים` first, or [catch the error](#exceptions). An answer can have up to 64 MB of text. Start addresses with
`https://`: anyone on the way can read and change what goes over `http://`.

[examples/registry.sugya](examples/registry.sugya) lists the versions of a package in the
Sugya registry:

```sh
./sugya run examples/registry.sugya -- words
```

These functions hold up the whole program until the answer arrives. After `המתן`, other
work goes on: see [Async functions](#async-functions).

This works on macOS, and on Linux with `libcurl4-openssl-dev` and `pkg-config`, but not yet
on Windows.

### Mathematics

&lrm;`אייתי חושבנא`, at the top of the file, imports mathematical functions:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.פאי(10))
תא שמע(חושבנא.אקראי(1, 6))
```

These functions work with integers, so each constant is a function that multiplies its
argument. Pass a larger number for more digits: `חושבנא.אוילר(1000)` is 2718.

| Constant | Meaning |
|---|---|
| `חושבנא.פאי(נ)` | `נ` times π, which is 3: the circumference of a circle `נ` wide |
| `חושבנא.אלכסון(נ)` | `נ` times √2, which is 1⅖: the diagonal of a square with side `נ` |
| `חושבנא.אוילר(נ)` | `נ` times e, 2.71828…, to about 15 digits |

The first two follow the Gemara in Sukkah 8a: כל שיש בהיקפו שלשה טפחים יש בו רוחב
טפח, and כל אמתא בריבועא אמתא ותרי חומשי באלכסונא. Tosafot there note that the
second is not exact.

| Function | Result |
|---|---|
| `חושבנא.אקראי(מזער, מרב)` | random integer, both ends included |
| `חושבנא.זרע(נ)` | start the same random sequence again for the same `נ` |
| `חושבנא.מוחלט(נ)` | absolute value |
| `חושבנא.מזער(א, ב)`, `חושבנא.מרב(א, ב)` | smaller or larger of two |
| `חושבנא.חזקה(בסיס, מעריך)` | power |
| `חושבנא.שורש(נ)` | square root, rounded down |
| `חושבנא.לוג(נ, בסיס)` | logarithm, rounded down |
| `חושבנא.מחלק(א, ב)`, `חושבנא.כפולה(א, ב)` | greatest common divisor, least common multiple |
| `חושבנא.עצרת(נ)` | factorial |
| `חושבנא.ראשוני(נ)` | 1 if `נ` is prime, otherwise 0 |
| `חושבנא.סינוס(מעלות, רדיוס)`, `חושבנא.קוסינוס(מעלות, רדיוס)` | sine or cosine of an angle in degrees, times `רדיוס` |

Other results are rounded to the nearest integer. A result that is too large, or
an argument without a result, such as `שורש` of a negative number, stops the
program with an error. The random numbers are not suitable for passwords or other
secrets. Sine and cosine use the exact π.

See [examples/math.sugya](examples/math.sugya) and [tutorial 18](tutorials/18-math.md).

### Complex numbers

&lrm;`חושבנא.מרוכב(3, 4)` is the complex number 3+4i. Its parts are `כפול`, and its type
is `מרוכב`, for parameters, results, fields and arrays:

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.שורש(חושבנא.מרוכב(בציר 4, 0))
תא שמע(ז)
```

This prints `0+2i`. All calculations go through `חושבנא`: operators
do not accept complex numbers, and the type `מרוכב` exists only in a program that
imports it. `תא שמע` and `צרף` can write them.

| Function | Result |
|---|---|
| `חושבנא.מרוכב(אמיתי, דמיוני)` | a complex number from its two parts |
| `חושבנא.מקוטב(גודל, זווית)` | a complex number from its size and angle |
| `חושבנא.אמיתי(ז)`, `חושבנא.דמיוני(ז)` | real or imaginary part |
| `חושבנא.גודל(ז)`, `חושבנא.זווית(ז)` | size, and angle from -180 to 180 |
| `חושבנא.חיבור(א, ב)`, `חושבנא.חיסור(א, ב)` | sum or difference |
| `חושבנא.כפל(א, ב)`, `חושבנא.חילוק(א, ב)` | product or quotient |
| `חושבנא.צמוד(ז)` | conjugate |
| `חושבנא.חזקה(ז, מעריך)` | power with an integer exponent |
| `חושבנא.שורש(ז)` | square root, with a real part that is not negative |
| `חושבנא.שוים(א, ב)` | 1 if both parts are equal, otherwise 0 |

Angles are in degrees. Dividing by zero stops the program. A program that imports
`חושבנא` cannot name a class `מרוכב`.

See [examples/23-complex.sugya](examples/23-complex.sugya) and
[tutorial 23](tutorials/23-complex.md).

### Waves in a signal

Two functions of `חושבנא` calculate the fast Fourier transform (FFT), which finds the
waves that a list of samples is made of:

| Function | Result |
|---|---|
| `חושבנא.תדרים(דגימות)` | the waves in a `סדרא` of `מנינא`, `כפול` or `מרוכב` |
| `חושבנא.דגימות(תדרים)` | the samples again, from a `סדרא מרוכב` of waves |

```text
לשנא דארמית
אייתי חושבנא
יהא ת ליהוי חושבנא.תדרים([1, 2, 3, 4])
תא שמע(ת[1])
תא שמע(חושבנא.דגימות(ת)[1])
```

This prints `-2+2i` and `2+0i`. Both return a new `סדרא מרוכב` of the same length, and
leave the one they receive unchanged. Place `נ` is the wave that turns `נ` full circles
over all the samples. `תדרים` does not divide its results, and `דגימות` divides by the
number of samples.

Every length works, and a power of two is the fastest. The results are `כפול`, so a value
that should be 0 may be a tiny fraction.

See [examples/24-fft.sugya](examples/24-fft.sugya) and
[tutorial 24](tutorials/24-fft.md).

### Windows and components

&lrm;`כוותא` is a built-in object that opens a window. Import it at the top of the
file, before any other statement, with `אייתי כוותא`. The loop body describes the
whole window, from top to bottom, and runs again after every key press or mouse
event:

```text
לשנא דארמית
אייתי כוותא
יהא מנין ליהוי 0
כוותא.התחל("מנין", 300, 120)
כל כמה ד כוותא.פעיל() {
    כוותא.כתוב("מנין: " צרף מנין, 24)
    אי כוותא.כפתור("אוסיף") {
        מנין ליהוי מנין אוסיף 1
    }
}
```

After the import, `כוותא` is known in the whole file, also inside functions. It is
a value of the type `כוותא`, so a variable, parameter, field or result can hold it:

```text
מהלך כותרת(כוותא ח, מילתא תוכן) {
    ח.כתוב(תוכן, 26)
}
```

There is one window, so all of these refer to the same one. In a file without the
import, the name is free for your own use.

It works on macOS, Linux and Windows. Linux needs GTK 3 to build a program with a
window: `sudo apt install libgtk-3-dev pkg-config` on Debian or Ubuntu.
[Tutorials 12 to 16](tutorials/12-windows.md) teach all of this step by step.

| Window | Meaning |
|---|---|
| `כוותא.התחל(כותרת, רוחב, גובה)` | open the window; once per program |
| `כוותא.פעיל()` | show the frame and wait for input; 0 once closed |
| `כוותא.סגור()` | close the window at the end of this frame |
| `כוותא.גמיש(רוחב, גובה)` | let the user resize it, down to this size |
| `כוותא.מידות()` | array of its width and height |
| `כוותא.הנפש(קצב)` | draw this many frames a second, up to 120; 0 waits for input again |
| `כוותא.זמן()` | milliseconds since it was opened |

Components get their current value and return the new one, so store the result:

| Component | Meaning |
|---|---|
| `כוותא.כתוב(מילתא)`, `כוותא.כתוב(מילתא, גודל)` | paragraph; long text continues on the next line |
| `כוותא.כפתור(שם)` | button; 1 when clicked |
| `כוותא.שדה(מילתא)` | text field |
| `כוותא.עורך(מילתא, שורות)` | text of several lines |
| `כוותא.סימון(שם, מצב)` | check box, 0 or 1 |
| `כוותא.מחוון(ערך, מזער, מרב)` | slider |
| `כוותא.בחירה(אפשרויות, מקום)` | list that opens; the position of the choice in an array of text |
| `כוותא.תמונה(קובץ)` | image, such as PNG or JPEG, from the current folder |

Components are placed below each other. These calls change that, and each
`שורה`, `עמודה` and `גלילה` ends with `כוותא.סוף()`:

| Layout | Meaning |
|---|---|
| `כוותא.שורה()` | side by side, each as wide as it needs |
| `כוותא.שורה(3)` | equal parts; a full row continues on a new line |
| `כוותא.שורה([2, 1])` | parts with these proportions |
| `כוותא.עמודה()` | below each other, inside a row |
| `כוותא.גלילה(גובה)` | area of this height that scrolls |
| `כוותא.רווח(גודל)` | empty space |
| `כוותא.כיוון(ימין)` | 1 starts at the right, as at first; 0 starts at the left |
| `כוותא.מקום(ימה, קדימה, רוחב, גובה)` | position of the next component, outside the layout |
| `כוותא.שטח(גובה)` | keep an area to draw in; array of its `ימה`, `קדימה`, width and height |

All positions are measured from the middle of the window, also after it is resized.
`ימה` is positive to the left and negative to the right, and `קדימה` is positive
upward and negative downward. They give the center of what is placed. Each frame
starts white, with black as the color:

| Drawing | Meaning |
|---|---|
| `כוותא.צבע(אדום, ירוק, כחול)` | color for what follows, 0 to 255 each |
| `כוותא.מלבן(ימה, קדימה, רוחב, גובה)` | filled rectangle |
| `כוותא.מעוגל(ימה, קדימה, רוחב, גובה, רדיוס)` | rectangle with round corners |
| `כוותא.עיגול(ימה, קדימה, רדיוס)` | circle |
| `כוותא.קו(ימה, קדימה, ימה2, קדימה2, עובי)` | line between two points |
| `כוותא.כתוב(מילתא, ימה, קדימה, גודל)` | one line of text |
| `כוותא.רוחב(מילתא, גודל)` | width of text, for aligning it |

&lrm;`כפתור`, `שדה` and `תמונה` also accept a position and size as four more values.

&lrm;`כוותא.נלחץ(ימה, קדימה, רוחב, גובה)` tells whether an area was just clicked.

### Shapes

The import of `כוותא` also brings four classes. A shape is drawn in every frame,
above the components, from when it is created until `הסר()`:

```text
יהא כדור ליהוי עיגול(0, 0, 20)
כדור.קדימה אוסיף 10
```

| Shape | Its own fields |
|---|---|
| `עיגול(ימה, קדימה, רדיוס)` | `רדיוס` |
| `מלבן(ימה, קדימה, רוחב, גובה)` | `רוחב`, `גובה` |
| `כיתוב(מילתא, ימה, קדימה, גודל)` | `תוכן`, `גודל` |
| `תמונה(קובץ, ימה, קדימה, רוחב, גובה)` | `קובץ`, `רוחב`, `גובה` |

Positions are the same as in drawing, and the fields `ימה` and `קדימה` move the
shape. `מוצג` is 0 to hide it. The methods are
`צבע(אדום, ירוק, כחול)`, `נלחץ()` and `הסר()`. A class or function of your own
with one of these names replaces the shape.

### Events

&lrm;`אייתי אירועים` imports the keyboard and mouse. `כל כמה ש` runs its block once in
each frame, as long as its condition holds:

```text
כל כמה ד כוותא.פעיל() {
    כל כמה ש אירועים.לחוץ("מעלה") {
        כדור.קדימה אוסיף 4
    }
}
```

| Event | Meaning |
|---|---|
| `אירועים.לחוץ(שם)` | the key is held; frames follow 60 times a second |
| `אירועים.נלחץ(שם)`, `אירועים.שוחרר(שם)` | the key was just pressed or released |
| `אירועים.הוקלד()` | text that was just typed, outside a text field |
| `אירועים.ימה()`, `אירועים.קדימה()` | mouse position |
| `אירועים.זז()` | the mouse just moved |
| `אירועים.קליק()`, `אירועים.עכבר()` | the mouse was just clicked, or its button is held |
| `אירועים.גלגל()` | distance the wheel turned, positive downward |

Keys are `ימין`, `שמאל`, `מעלה`, `מטה`, `רווח`, `כניסה`, `ביטול`, `מחיקה`,
`טאב`, `התחלה`, `סיום`, and Latin letters and digits. `"פקודה+s"` is Command on
macOS and Control elsewhere, and `"הזזה+ימין"` is with Shift. While a text field
has the focus, it receives all keys except Enter, Escape and shortcuts.

A component of your own is a function that draws, and returns what happened. Pass
its state in and store the result, as with the switch in
[examples/window.sugya](examples/window.sugya). See also
[components.sugya](examples/components.sugya) and the game
[ball.sugya](examples/ball.sugya).

After input the loop body runs twice, so change the state only in response to
input, or use `הנפש`, where each frame runs once.

## 6. Conditions and loops

### If and else

```text
אי מספר טפי 0 {
    תא שמע("חיובי")
} ואי לאו {
    תא שמע("לא חיובי")
}
```

The opening brace may be on the header or the next line.

### While loop

```text
יהא נ ליהוי 0
כל כמה ד נ זוטר 5 {
    תא שמע(נ)
    נ ליהוי נ אוסיף 1
}
```

### Counting and going through a collection

&lrm;`כל … מן … עד` counts up from the first number to the second, which is not
included. `כל … בגו` goes through the elements of an array, or the characters of a
text:

```text
כל נ מן 0 עד 5 {
    תא שמע(נ)
}
כל שם בגו ["אביי", "רבא"] {
    תא שמע(שם)
}
```

The limit and the collection are evaluated once, before the first round. Elements
added to the array during the loop are included. The variable of the loop cannot be
assigned, and does not exist after it.

Inside any loop:

- &lrm;`זיל` starts the next iteration
- &lrm;`פוק` exits the loop

See [examples/loops.sugya](examples/loops.sugya) and
[examples/for.sugya](examples/for.sugya).

### Variables in a block

A variable declared inside `{` and `}` exists until the end of that block, and in a
loop it is new in each round. Two separate blocks may use the same name, but a name
that already exists around the block cannot be declared again.

## 7. Functions

Declare a function with `מהלך`:

```text
מהלך חשב(א, ב) {
    הדר א זימני ב
}

תא שמע(חשב(5, 3))
```

Functions:

- accept up to six arguments
- return an integer by default
- may call themselves
- may call functions declared later
- have their own local variables

Use `הדר` to return a value. Falling through an integer function returns zero.

For typed parameters and returns, write the type before the name:

```text
מהלך אדם שכן(אדם א, מילתא שם) {
    הדר אדם(שם, א.בית)
}
```

Supported types are:

- &lrm;`מנינא` — integer
- &lrm;`מילתא` — text
- a class name — object reference
- &lrm;`סדרא` followed by one of these — array reference

An untyped parameter or function is integer.

See [examples/functions.sugya](examples/functions.sugya) and
[examples/nested.sugya](examples/nested.sugya).

### Async functions

A function marked `אדהכי` can wait while the rest of the program goes on, as an `async`
function in JavaScript:

```text
אייתי רשתא
אדהכי מהלך מילתא הבא(מילתא כתובת) {
    המתן הבטחה.השהה(100)
    הדר המתן רשתא.קרא(כתובת)
}

יהא א ליהוי הבא("https://example.com")
יהא ב ליהוי הבא("https://example.org")
כל דף בגו המתן הבטחה.כולם([א, ב]) {
    תא שמע(דף)
}
```

| Sugya | JavaScript | Meaning |
|---|---|---|
| `אדהכי מהלך מילתא א()` | `async function` | a call returns a promise, of type `הבטחה מילתא` |
| `המתן א` | `await` | wait for a promise, and give its result |
| `הבטחה.השהה(נ)` | `setTimeout` | a promise that ends after `נ` milliseconds |
| `הבטחה.כולם(סדרא)` | `Promise.all` | the results of all promises, in the order of the array |
| `הבטחה.ראשון(סדרא)` | `Promise.race` | the result of the first that has one |

- A call runs at once, up to its first `המתן`. `המתן` always lets others go on, even if the
  promise already has its result.
- Only the main program and functions marked `אדהכי` may use `המתן`. Methods can be marked
  too, also in a `תנאי`, but not `בנה`.
- &lrm;`המתן` belongs to the value directly after it: write `(המתן א).מנין()`.
- &lrm;`המתן` before `רשתא.קרא`, `רשתא.שלח` or `רשתא.קיים` lets others go on until the answer
  arrives. This needs libcurl 7.66 or newer.
- A program ends when everything that it started has ended, unless it uses `עלמא.סיים`.
- A failure in an async function reaches whoever waits for it: see [Exceptions](#exceptions).
  If nobody does, it ends the program.
- Waiting for something that can never happen, such as a function that waits for itself, ends
  the program with an error.

Everything runs on one thread, one function at a time, so nothing changes between two
waits. A calculation, a file or `עלמא.שורה()` holds up everything else. While a window
waits in `כוותא.פעיל()`, async functions go on, at the beginning of a frame.

&lrm;`אדהכי`, `המתן` and `הבטחה` are not reserved. If a program gives one of these names to
something of its own, that comes first.

See [examples/25-async.sugya](examples/25-async.sugya) and
[tutorial 25](tutorials/25-async.md).

### Exceptions

&lrm;`נסי` tries something that may fail, and `תירוץ` answers the difficulty:

```text
מינא חסר_מוצר(מילתא מוצר) תולדת תקלה {
}

מהלך מחיר(מילון מילתא מנינא מחירים, מילתא מוצר) {
    אי לא מחירים.מכיל(מוצר) {
        קשיא חסר_מוצר("אין מוצר כזה", מוצר)
    }
    הדר מחירים[מוצר]
}

יהא מחירים ליהוי מילון מילתא מנינא()
נסי {
    תא שמע(מחיר(מחירים, "לחם"))
} תירוץ חסר_מוצר ח {
    תא שמע(ח.הודעה צרף ": " צרף ח.מוצר)
} תירוץ ת {
    תא שמע(ת.הודעה)
} לבסוף {
    תא שמע("סוף")
}
```

| Sugya | JavaScript | Meaning |
|---|---|---|
| `קשיא "הודעה"` | `throw new Error("…")` | stop here, and go to the nearest `תירוץ` |
| `קשיא ת` | `throw e` | the same with an object of `תקלה`, also one that was caught |
| `נסי { … }` | `try` | the statements that may fail |
| `תירוץ ת { … }` | `catch (e)` | what to do then; `ת` may be left out |
| `תירוץ מינא_של_תקלה ת { … }` | `instanceof` in a `catch` | only for this class and those that inherit from it |
| `לבסוף { … }` | `finally` | always, also after `הדר`, `פוק` or `זיל` |

- What is caught is always an object of the built-in class `תקלה`, with the field `הודעה`. A
  class that inherits from it can add fields, which come after `הודעה` in its constructor.
- The first `תירוץ` that fits is used. One without a class fits everything, so it comes last.
  If none fits, the failure goes on to the next `נסי` around it, also in the calling function.
- Errors of the language can be caught too, such as a division by zero, a position outside an
  array, a file that is missing or a request without an answer.
- An error that nobody catches ends the program with its message and exit status 1.
- &lrm;`הדר`, `פוק`, `זיל` or `קשיא` in `לבסוף` replaces what was going on, as in JavaScript.
- &lrm;`המתן` on an async function that failed fails in the same way, and so does
  `הבטחה.כולם` when one of its promises fails.
- &lrm;`עלמא.סיים` ends the program without `לבסוף`. Running out of memory, and waiting for
  something that can never happen, cannot be caught.

A program that uses none of these words does not pay for them: its code stays the same. In a
program that does, `-O` keeps variables in memory and not in registers.

&lrm;`נסי`, `תירוץ`, `לבסוף`, `קשיא` and `תקלה` are not reserved. If a program gives one of
these names to something of its own, that comes first.

See [examples/26-exceptions.sugya](examples/26-exceptions.sugya) and
[tutorial 26](tutorials/26-exceptions.md).

## 8. Classes and objects

Declare a class with `מינא`. Its typed fields define a positional constructor:

```text
מינא אדם(מילתא שמא, מנינא גיל) {
    מהלך יוםהולדת() {
        דידי.גיל ליהוי דידי.גיל אוסיף 1
        הדר דידי.גיל
    }

    מהלך הצג() {
        תא שמע(דידי.שמא צרף " בן " צרף דידי.גיל)
    }
}
```

Construct an instance:

```text
יהא א ליהוי אדם("אביי", 30)
א.הצג()
א.יוםהולדת()
```

Use `בנה` inside a class for custom initialization. The constructor arguments
need not match the field list:

```text
מינא נקודה(מנינא x, מנינא y) {
    בנה(מנינא א, מנינא ב) {
        דידי.x ליהוי א זימני 2
        דידי.y ליהוי ב זימני 3
    }
}

יהא פ ליהוי נקודה(4, 5)
```

When `בנה` is absent, the positional constructor generated from the fields is
used as before.

Until `בנה` sets them, number fields are zero, text and array fields are empty, and
[`דילמא`](#empty-references-and-circles) fields are `ליכא`. It must set every other
field that holds an object, or the program stops with an error.

&lrm;`דידי` refers to the current instance.

Object assignment creates a shared reference:

```text
יהא א ליהוי אדם("אביי", 30)
יהא ב ליהוי א
```

&lrm;`א` and `ב` refer to the same object. Changing one changes the other.

The runtime automatically reference-counts strings, objects and arrays. A shared
object is freed only after the last reference is released. Objects that refer to
each other in a circle are found and freed as well.

See [examples/people.sugya](examples/people.sugya) and
[examples/alias.sugya](examples/alias.sugya).

### Inheritance

&lrm;`תולדת` after the fields names a parent class, declared earlier:

```text
מינא חיה(מילתא שם) {
    מהלך מילתא קול() {
        הדר "..."
    }

    מהלך הצג() {
        תא שמע(דידי.שם צרף ": " צרף דידי.קול())
    }
}

מינא כלב(מנינא גיל) תולדת חיה {
    מהלך מילתא קול() {
        הדר "הב"
    }
}

יהא א ליהוי כלב("רקסי", 3)
א.הצג()
```

This prints `רקסי: הב`. A subclass has the fields and methods of its parent, and
may add more. The parent's fields come first in the generated constructor.

A subclass may replace a method, with the same parameter types and return type. The
class of the object decides which one is called, even inside a method of the
parent, as in `הצג` above. Inside a subclass, `אב.קול()` calls the parent's version.

An object of a subclass can be used wherever its parent is required: in variables,
fields, arguments, return values and array elements. An array literal of different
subclasses is an array of the nearest class they share. A `סדרא כלב` cannot be used
as a `סדרא חיה`.

A subclass that adds no fields inherits `בנה`. One that adds fields to a parent
with `בנה` needs its own, which normally starts by calling the parent's:

```text
מינא חתול(מנינא נשמות) תולדת חיה {
    בנה(מילתא שם) {
        אב.בנה(שם)
        דידי.נשמות ליהוי 9
    }
}
```

&lrm;`אב.בנה` works even if the parent has only the generated constructor. The
shapes of `כוותא` cannot be extended.

&lrm;`תולדת` and `אב` are reserved words.

See [examples/inheritance.sugya](examples/inheritance.sugya).

### Private members

&lrm;`צניעא` before a field or a method makes it private:

```text
מינא חשבון(מילתא בעלים, צניעא מנינא יתרה) {
    צניעא מהלך מותר(סכום) {
        הדר סכום זוטר או שוי דידי.יתרה
    }

    מהלך משוך(סכום) {
        אי דידי.מותר(סכום) {
            דידי.יתרה בציר סכום
        }
        הדר דידי.יתרה
    }
}

יהא א ליהוי חשבון("רבא", 100)
תא שמע(א.משוך(30))
```

Only methods of the class that declares a private member can use it, on any object
of that class. Reading `א.יתרה` elsewhere is a compile error, and so is using it in
a subclass. Members without `צניעא` are public.

The generated constructor still takes a value for every field, including private
ones. A subclass cannot replace a private method or reuse the name of a private
field. `צניעא` is a reserved word.

### Interfaces

&lrm;`תנאי` ("condition") lists methods without bodies. A class that has them all can
declare with `מקיים` ("fulfills") that it implements the interface:

```text
תנאי משמיע {
    מהלך מילתא קול()
}

מינא פעמון() מקיים משמיע {
    מהלך מילתא קול() {
        הדר "דינג"
    }
}

מהלך השמע(משמיע מ) {
    תא שמע(מ.קול())
}

השמע(פעמון())
```

An interface is a type, for parameters, return values, fields and arrays such as
`סדרא משמיע()`. It accepts an object of any class that implements it, or of a
subclass, and the class of the object decides which method is called. Only the
methods of the interface can be used through it. It cannot create objects.

The methods must have the same parameter types and return type, and may be
inherited. They cannot be private. A class can implement several interfaces,
separated by commas, written after its parent if it has one:

```text
מינא כלב(מנינא גיל) תולדת חיה מקיים משמיע ותו נמדד {
```

Declare an interface before the classes that implement it. A literal such as
`[פעמון()]` is an array of the class, so begin with `סדרא משמיע()` to mix classes
that share only an interface. `תנאי` and `מקיים` are reserved words.

See [examples/interfaces.sugya](examples/interfaces.sugya).
[Tutorials 19 to 21](tutorials/19-constructors.md) teach constructors, private
members, inheritance and interfaces step by step.

### Arrays

&lrm;`סדרא` is a built-in class for arrays that can grow. Every element has the same
type: integer, text, a class, or another array or map.

```text
יהא שמות ליהוי ["אביי", "רבא"]
יהא נקודות ליהוי סדרא מנינא(10)
יהא אנשים ליהוי סדרא אדם()

שמות.הוסף("הלל")
שמות[0] ליהוי "רב"
תא שמע(שמות[0] צרף " " צרף שמות.מנין())
```

- `[...]` creates an array from its elements. It cannot be empty.
- &lrm;`סדרא מנינא()` creates an empty array. A length in the parentheses creates
  zeros, or empty text for `סדרא מילתא`. Other arrays always start empty.
- &lrm;`א[נ]` reads or assigns an element. The first is number 0.
- &lrm;`א.מנין()` returns the length.
- &lrm;`א.הוסף(ערך)` adds an element at the end and returns the new length.
- &lrm;`א.שלוף()` removes the last element and returns it.

An array is a shared reference, like an object. An index outside the array, a
negative length, or `שלוף` on an empty array stops the program with an error.

Arrays can be variables, fields, parameters and return values. They cannot be
printed, joined or compared. A literal must fit on one line. `סדרא` is a reserved
word.

An array of arrays is a table. `לוח[1][0]` is the first element of its second row:

```text
יהא לוח ליהוי [[1, 2], [3, 4]]
יהא ריק ליהוי סדרא סדרא מנינא()
לוח[1][0] ליהוי 5
```

See [examples/arrays.sugya](examples/arrays.sugya).

### Maps

&lrm;`מילון` ("dictionary") is a built-in class that finds a value by its key. The type
of the keys comes first, `מילתא` or `מנינא`, and then the type of the values, which
can be any type:

```text
יהא גילים ליהוי מילון מילתא מנינא()
גילים["אביי"] ליהוי 30
תא שמע(גילים["אביי"])
כל שם בגו גילים {
    תא שמע(שם)
}
```

- &lrm;`מ[מפתח]` reads a value, and stops the program with an error if there is none.
- &lrm;`מ[מפתח] ליהוי ערך` adds a key or replaces its value.
- &lrm;`מ.מצא(מפתח, אחר)` returns the value, or `אחר` if there is none. If the values
  are objects, `אחר` may be `ליכא`.
- &lrm;`מ.מכיל(מפתח)` tells whether the key is there.
- &lrm;`מ.מחק(מפתח)` removes the key, and returns whether it was there.
- &lrm;`מ.מנין()` returns the number of keys.
- &lrm;`מ.מפתחות()` returns a new array of the keys.

The keys keep the order in which they were first added. `כל … בגו` goes through the
keys that exist when the loop starts. A map is a shared reference, like an array.
`מחק` takes longer in a larger map. `מילון` is a reserved word.

See [examples/maps.sugya](examples/maps.sugya).

### Empty references and circles

A variable or field with the type of a class always holds an object. With `דילמא`
("perhaps") before the class it may also hold `ליכא` ("there is not"), which is no
object:

```text
מינא אדם(מילתא שם, דילמא אדם חבר) {
}

יהא א ליהוי אדם("אביי", ליכא)
יהא ב ליהוי אדם("רבא", א)
א.חבר ליהוי ב

אי א.חבר שאני ליכא {
    תא שמע(א.חבר.שם)
}
```

&lrm;`דילמא` works before a class or an interface, in fields, parameters, results, arrays
and maps. A `דילמא אדם` can be used wherever an `אדם` is required, but if it is
`ליכא` at that moment, the program stops with an error. Compare it with `ליכא` first.

&lrm;`ליכא` alone does not say which class is meant, so write the type of such a variable
before its name:

```text
יהא דילמא אדם נבחר ליהוי ליכא
נבחר ליהוי א
```

A field may name its own class, or one declared later. An object must be possible to
create, so a class cannot require another object of itself: use `דילמא`, an array or
a map, or let `בנה` set the field to `דידי`.

&lrm;`שוי` and `שאני` between two objects tell whether they are the same object, and not
whether their fields are equal.

Objects that refer to each other are freed once nothing else refers to them. The
program looks for them when it creates objects and the memory in use has doubled
since the last time, so this may happen later than for other objects. Classes that
cannot form a circle are never searched.

&lrm;`דילמא` and `ליכא` are reserved words.

See [examples/circles.sugya](examples/circles.sugya).

### Current object limitations

The current implementation supports:

- classes
- generated positional constructors
- custom constructors
- instance methods
- inheritance and overridden methods
- public and private fields and methods
- interfaces
- shared object references
- automatic reference counting
- object fields and object arguments/returns with typed signatures
- arrays and maps of any type
- empty references, and objects that refer to each other

The current implementation does not yet support:

- more than one parent class

### Programs of several files

&lrm;`אייתי` with text imports another file. The path starts at the folder of the file
that contains it:

```text
לשנא דארמית
אייתי "library/words.sugya"

תא שמע(רשימה(["אביי", "רבא"]))
```

All functions, classes, interfaces and constants of that file can then be used as if
they were written here, so two files cannot declare the same name. An imported file
may contain only such declarations, and may import other files. A file is read once,
even if it is imported several times. Imports go at the top, before anything else.

Each file chooses its own syntax, so `לשנא דארמית` belongs at the top of each. An
error in an imported file names it: `קשיא בקובץ library/words.sugya בשורה 6 — ...`

See [examples/import.sugya](examples/import.sugya).

### Packages

A package is Sugya code that others can use. Packages need Git, and the commands
work on macOS and Linux. In the folder of your project:

```sh
sugya search
sugya add words
```

Then import it by name, from any file of the project:

```text
אייתי "@words"
```

This reads `main.sugya` of the package. `אייתי "@words/more/lists.sugya"` reads
another file of it. As with every import, two files cannot declare the same name, so
two packages that declare the same name cannot be used together.

| Command | Purpose |
|---|---|
| `init [name]` | create `sugya.package`; `add` also does this if there is none |
| `add name`, `add name@1.2.0` | add the newest version, or the given one |
| `add ../words` | use a folder on this computer, with every change you make to it |
| `remove name` | remove a package |
| `install` | install everything that `sugya.package` lists |
| `update [name]` | use newer versions with the same first number |
| `search [text]` | list the packages of the registry |
| `versions name` | list the versions of a package, old and new |
| `bump major`, `bump minor`, `bump bug` | raise the version of your own package |
| `publish` | check your package, and add it to the registry |

`sugya.package` lists what the project needs:

```text
package shop
version 0.1.0
require words 1.2.0
```

A package may need others. If several ask for the same package, the highest version
that was asked for is used. Versions with different first numbers do not fit together.

Old versions stay in the registry. `sugya versions words` lists them, and
`sugya add words@1.0.0` goes back to one.

Keep `sugya.package` and `sugya.lock` in version control. The lock file records the
exact commit of every package, so that everyone gets the same code. The packages
themselves go to `sugya_packages`, which Git ignores.

#### Permissions

A package cannot use your files or the world around the program unless you allow it. If
one asks for this, `add`, `install` and `update` stop and show what it asks for. Use the
same command with `--allow` to accept:

```sh
sugya add notes --allow
```

This writes a line to `sugya.package`, and the compiler refuses what is not listed there:

```text
allow notes files
```

| Permission | Allows |
|---|---|
| `files` | `כתבא`: read, write and delete any file that you can |
| `network` | `רשתא`: send and receive anything over the internet |
| `world` | `עלמא`: environment variables, arguments, input, and ending the program |

Permissions limit harm, but not mistakes: a package can still give wrong results or never
finish. Allow only what you trust.

#### Publish a package

A package is a public Git repository with `main.sugya`, `sugya.package`, `test.sugya` and
`README.md` in its top folder. `main.sugya` contains only declarations, like every imported file.

1. Write `test.sugya`, a program that imports `"main.sugya"` and stops with an error, for
   example with `עלמא.סיים(1)`, if something is wrong.
2. Write `README.md`, which explains to people what the package does and how to use it,
   with an example that imports it: `אייתי "@name"`.
3. If the package or its test needs permissions, list them in `sugya.package`:
   `uses files network world`.
4. For a new version, run `sugya bump`: `bug` for a correction (1.2.3 to 1.2.4), `minor`
   for an addition (1.3.0), and `major` for a change that can break programs (2.0.0).
5. Commit and push.
6. Run `sugya publish`.

A published version never changes, and stays available. `publish` downloads the package
as others would, and accepts it only if:

- every `.sugya` file compiles
- it uses only the permissions that it lists
- `README.md` exists and has an example that imports the package
- `test.sugya` succeeds, within 10 seconds of processor time
- no invisible characters make the code look different from what it does

The registry is public, and shows the name and email address of the author of the commit
that you publish.

If the registry does not let you write to it, `publish` shows the line to propose.

The registry keeps a copy of the code of every version, as a Git tag such as `json/1.0.0`,
so a version can still be installed if its author removes or changes the repository. Read
the code of a version there before you add it, for example at
`https://github.com/yoirchalks/sugya-registry/tree/json/1.0.0`. The tag is the same commit
that the registry lists, which `add` checks. A version added by a pull request gets its
copy when a maintainer of the registry runs `sugya archive` in a checkout of it; until
then, it comes from the repository of its author.

## 9. Use the launcher

```sh
./sugya help
```

| Command | Purpose |
|---|---|
| `run file.sugya` | compile and run; `./sugya file.sugya` is a shortcut |
| `build file.sugya` | create a native executable |
| `asm file.sugya` | print the generated assembly |
| `check file.sugya...` | report errors in one or more files without running them |
| `new file.sugya` | create a starter program |
| `init`, `add`, `remove`, `install`, `update`, `search`, `versions`, `bump`, `publish` | manage [packages](#packages) |
| `help`, `version` | show help or the version |

`sugya.cmd` on Windows currently supports only `run`, `build`, `asm` and `-O`.

To use `sugya` from any directory, link it into a directory on your `PATH`:

```sh
ln -s "$PWD/sugya" ~/.local/bin/sugya
```

### Run

```sh
./sugya run file.sugya
```

Compile, link, and execute a program. What follows `--` is passed to the program:

```sh
./sugya run examples/files.sugya -- README.md
```

### Generate assembly

```sh
./sugya asm file.sugya
```

Print the generated assembly to stdout.

To save it:

```sh
./sugya asm file.sugya > file.s
```

### Build

```sh
./sugya build file.sugya
```

Create a native executable beside the source file. For `hello.sugya`, the
output is `hello`.

Choose another output with `-o`. An existing output is replaced only with
`--force`. Both options also work with `asm`.

```sh
./sugya build file.sugya -o program --force
```

### Check

```sh
./sugya check examples/*.sugya
```

The exit status is 1 if any file has an error.

### Optimized output

Add `-O` to `run`, `asm`, `build`, or `check`:

```sh
./sugya run file.sugya -O
./sugya asm file.sugya -O
./sugya build file.sugya -O
```

The optimizer rewrites the generated assembly: it calculates with constants,
branches directly on conditions, and keeps the most used variables of each
function in registers (not on Windows). The program does the same as without it.

### Choose a target architecture

The launcher normally builds for the host architecture. On macOS, you can
select the other supported architecture:

```sh
SUGYA_ARCH=arm64 ./sugya run file.sugya
SUGYA_ARCH=x86_64 ./sugya run file.sugya
./sugya run file.sugya --arch arm64
```

The accepted target values are `arm64` and `x86_64`.

## 10. Use the VS Code extension

The repository includes a VS Code extension in
[vscode-sugya](vscode-sugya).

It provides:

- `.sugya` language recognition
- syntax highlighting
- snippets
- right-to-left editing
- compiler diagnostics on save
- run, build, check, and assembly commands
- compiler selection from the status bar

To try it:

1. Open the repository in VS Code.
2. Run `Developer: Install Extension from Location...`.
3. Select the `vscode-sugya` directory.
4. Open a `.sugya` file.

The extension looks for the `sugya` launcher in the workspace, beside the
current file, and on the `PATH`. To use another one, click `Sugya` in the
status bar or run `Sugya: Select Compiler`, then browse to it. This saves the
setting:

```json
{
  "sugya.compilerPath": "/absolute/path/to/sugya"
}
```

On Windows the extension uses `sugya.cmd`. Start VS Code from an x64 Native
Tools Command Prompt so that `cl` and `ml64` are available.

See [vscode-sugya/README.md](vscode-sugya/README.md) for all extension
settings.

## 11. Run the tests

Run the default regression suite:

```sh
sh test.sh
```

Run the optimized suite:

```sh
OPT=-O sh test.sh
```

Test the launcher itself on macOS or Linux:

```sh
sh test-cli.sh
```

On Windows, start Git Bash from an x64 Native Tools Command Prompt and run the
same commands. The suite then uses `cl` and `ml64`.

The tests compile temporary programs, link them with `runtime.c`, execute
them, verify expected output, and check invalid programs for errors.

## 12. Debug a program

To inspect compiler errors, run the launcher directly:

```sh
./sugya asm file.sugya
```

Compiler errors include the source line:

```text
קשיא בשורה 12 — ...
```

To inspect reference-count behavior:

```sh
SUGYA_TRACE=1 ./sugya run examples/alias.sugya
```

Trace output is written to stderr and shows allocations, retains, releases,
and final frees.

## 13. Project files

| File | Purpose |
|---|---|
| `sugya.cpp` | C++ compiler and assembly emitter |
| `runtime.c` | Allocation, reference counting, text, arrays, mathematics, files, input, and printing |
| `window.c`, `window.h` | The `כוותא` window: components, layout and input |
| `window_mac.m`, `window_linux.c`, `window_windows.cpp` | Drawing and events on each system |
| `network.c`, `network.h` | The `רשתא` module, with libcurl |
| `network_async.c` | Requests of `רשתא` after `המתן` |
| `async.c` | Async functions and promises |
| `sugya` | Command-line interface for macOS and Linux |
| `package.sh` | Package manager, run by `sugya` |
| `sugya.cmd` | Native Windows launcher using `cl` and `ml64` |
| `test.sh` | Regression test suite |
| `test-cli.sh` | Tests for the `sugya` command |
| `test-window.sh` | Tests for windows |
| `test-network.sh` | Tests for the network, with a server on this computer |
| `examples/` | Runnable language examples |
| `tutorials/` | Lessons, each with questions and solutions |
| `vscode-sugya/` | VS Code language extension |
| `DEVELOPMENT.md` | Architecture and contributor guide |

## 14. Next steps

- Follow the [tutorials](tutorials/README.md).
- Read [DEVELOPMENT.md](DEVELOPMENT.md) before changing the compiler.
- Run both test commands after any language or runtime change.
