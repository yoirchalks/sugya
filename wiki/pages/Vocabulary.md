The words of the language, for files that begin with `לשנא דארמית`. In these files the
operators must be written as words: `+`, `=` and the other symbols are errors.

## Statements

| Word | Meaning | More |
|---|---|---|
| `לשנא דארמית` | selects word syntax; first line of the file | [Getting Started](Getting-Started) |
| `פירושא` | comment, to the end of the line | [Language Basics](Language-Basics) |
| `אייתי` | import a module or another file | [Several files](Programs-of-Several-Files) |
| `יהא` | declare a variable | [Language Basics](Language-Basics) |
| `קבוע` | declare a constant | [Language Basics](Language-Basics) |
| `ליהוי` | assign | [Language Basics](Language-Basics) |
| `תא שמע` | print | [Language Basics](Language-Basics) |
| `תא שמע מילתא` | print the rest of the line literally | [Language Basics](Language-Basics) |
| `בעי()` | read an integer | [Input and Files](Input-and-Files) |

## Control flow

| Word | Meaning |
|---|---|
| `אי` | if |
| `ואי לאו` | else |
| `כל כמה ד` | while |
| `כל … מן … עד` | count from one number up to, not including, another |
| `כל … בגו` | for each element, character or key |
| `כל כמה ש` | once in each window frame, while the condition holds |
| `זיל` | continue with the next round |
| `פוק` | leave the loop |

See [Conditions and Loops](Conditions-and-Loops). `כל כמה ש` is described in
[Windows and Graphics](Windows-and-Graphics).

## Functions and classes

| Word | Meaning |
|---|---|
| `מהלך` | function or method |
| `הדר` | return |
| `מינא` | class |
| `דידי` | the current object |
| `בנה` | custom constructor |
| `תולדת` | extends a parent class |
| `אב` | the parent's version of a method or constructor |
| `צניעא` | private |
| `תנאי` | interface |
| `מקיים` | implements an interface |
| `דילמא` | before a class or interface: a reference that may be empty |

See [Functions](Functions) and [Classes and Objects](Classes-and-Objects).

## Types

| Word | Meaning |
|---|---|
| `מנינא` | integer |
| `קצר`, `שלם`, `ארוך` | integer of 16, 32 or 64 bits |
| `טבעי` | integer that is not negative |
| `צף`, `כפול` | floating point of 32 or 64 bits |
| `עשרוני` | exact decimal |
| `קבוע` | fixed point, when it stands as a type |
| `מרוכב` | complex number, with `אייתי חושבנא` |
| `מילתא` | text |
| `סדרא` | array, followed by the type of its elements |
| `מילון` | map, followed by the types of its keys and values |

See [Arrays and Maps](Arrays-and-Maps).

## Operators

| Word | Symbol in classic syntax | Meaning |
|---|---|---|
| `אוסיף` | `+` | add |
| `בציר` | `-` | subtract or negate |
| `זימני` | `*` | multiply |
| `פליג` | `/` | divide |
| `שיורא` | `%` | remainder |
| `שוי` | `==` | equal |
| `שאני` | `!=` | not equal |
| `טפי` | `>` | greater than |
| `זוטר` | `<` | less than |
| `טפי או שוי` | `>=` | greater than or equal |
| `זוטר או שוי` | `<=` | less than or equal |
| `ובהדי` | `&&` | and |
| `או` | <code>&#124;&#124;</code> | or |
| `לא` | `!` | not |
| `צרף` | `צרף` | join text |

&lrm;`פתח`, `סתום` and `ותו` can replace `(`, `)` and the comma.

## Values

| Word | Value |
|---|---|
| `אין` | true, 1 |
| `לאו` | false, 0 |
| `ליכא` | the empty reference |
| `אפס` `חד` `תרין` `תלת` `ארבע` `חמש` | 0 1 2 3 4 5 |
| `שית` `שבע` `תמני` `תשע` `עשר` | 6 7 8 9 10 |

## Modules

| Import | Provides |
|---|---|
| `אייתי עלמא` | [lines of input, arguments, environment, time](Input-and-Files) |
| `אייתי כתבא` | [files](Input-and-Files) |
| `אייתי חושבנא` | [mathematics](Mathematics) |
| `אייתי כוותא` | [windows, components and shapes](Windows-and-Graphics) |
| `אייתי אירועים` | [keyboard and mouse](Windows-and-Graphics) |
