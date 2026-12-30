# 6. Text

**You will learn to** join text, pass it to functions, look inside it, and compare
it.

You need: loops, and functions from [lesson 5](05-functions.md).

## Step 1: join

A variable can hold text, and `צרף` joins two values into one text:

```text
לשנא דארמית
יהא שם ליהוי "אביי"
יהא גיל ליהוי 35
תא שמע("שלמא " צרף שם)
תא שמע(שם צרף " בן " צרף גיל)
```

```text
שלמא אביי
אביי בן 35
```

Notice the spaces inside the quotes. `צרף` adds nothing of its own. A number
becomes text automatically.

## Step 2: adding is not joining

What do these two lines print?

```text
לשנא דארמית
תא שמע(1 אוסיף 2)
תא שמע(1 צרף 2)
```

```text
3
12
```

&lrm;`אוסיף` calculates, and `צרף` puts characters side by side. When both appear, Sugya
works from the first to the last, so put the calculation in parentheses:

```text
לשנא דארמית
יהא גיל ליהוי 35
תא שמע("בעוד שנה " צרף (גיל אוסיף 1))
```

```text
בעוד שנה 36
```

Without them, Sugya would first join `"בעוד שנה "` and 35, and then try to add 1 to
text, which is an error.

## Step 3: build text in a loop

In lesson 4 you started a sum at 0. Text starts at `""`, which is text with nothing
in it:

```text
לשנא דארמית
יהא שורה ליהוי ""
יהא נ ליהוי 1
כל כמה ד נ זוטר או שוי 5 {
    שורה ליהוי שורה צרף נ צרף " "
    נ אוסיף 1
}
תא שמע(שורה)
```

```text
1 2 3 4 5 
```

This is also the way to print several values on one line, since `תא שמע` always ends
the line.

## Step 4: text in functions

A function expects numbers unless you say otherwise. The word `מילתא` ("a word")
before a name means that it is text:

```text
לשנא דארמית
מהלך ברך(מילתא שם, פעמים) {
    כל כמה ד פעמים טפי 0 {
        תא שמע("שלום " צרף שם)
        פעמים בציר 1
    }
}

ברך("רבא", 2)
```

```text
שלום רבא
שלום רבא
```

&lrm;`שם` is text, and `פעמים` ("times") is a number. For numbers you can also write
`מנינא`, but you do not have to.

If the function **returns** text, write `מילתא` before its own name too:

```text
לשנא דארמית
מהלך מילתא סוגריים(מילתא תוכן) {
    הדר "(" צרף תוכן צרף ")"
}

תא שמע(סוגריים(סוגריים("א")))
```

```text
((א))
```

These words are **types**. They let Sugya find a mistake before the program runs.
Here a number is passed where text is expected, and the message says that the
argument has the wrong type:

```text
לשנא דארמית
מהלך ברך(מילתא שם) {
    תא שמע("שלום " צרף שם)
}
ברך(5)
```

```text
קשיא בשורה 5 — סוג ארגומנט שגוי שם
```

## Step 5: look inside text

Every character has a position, and the first position is **0**:

| Character | ש | ל | ו | ם |
|---|---|---|---|---|
| Position | 0 | 1 | 2 | 3 |

Square brackets give one character, and `מנין()` ("count") gives the length:

```text
לשנא דארמית
יהא מילה ליהוי "שלום"
תא שמע(מילה[0])
תא שמע(מילה.מנין())
תא שמע(מילה[מילה.מנין() בציר 1])
```

```text
ש
4
ם
```

The length is 4, but the last position is 3, because counting starts at 0. So the
last character is always at the length minus 1. A position that does not exist
stops the program.

Now you can visit every character. The condition is `זוטר`, not `זוטר או שוי`, for
the same reason:

```text
לשנא דארמית
יהא מילה ליהוי "אבא"
יהא מונה ליהוי 0
יהא נ ליהוי 0
כל כמה ד נ זוטר מילה.מנין() {
    אי מילה[נ] שוי "א" {
        מונה אוסיף 1
    }
    נ אוסיף 1
}
תא שמע(מונה)
```

```text
2
```

This counts how often א appears. As you see, `שוי` compares text too.

## Step 6: ready-made methods

&lrm;`מנין` is a **method**: a function that belongs to a value, and is called with a
dot. These are the most useful ones for text:

| Method | Result |
|---|---|
| `ש.קטע(מ, עד)` | the part from position `מ` up to, but not including, `עד` |
| `ש.מכיל(חלק)` | whether `חלק` appears in it |
| `ש.פותח(חלק)` | whether it begins with `חלק` |
| `ש.החלף(ישן, חדש)` | the same text with every `ישן` replaced |
| `ש.קצוץ()` | the same text without spaces at both ends |
| `ש.הפוך()` | the characters in reverse order |
| `ש.כפול(נ)` | the text repeated `נ` times |

```text
לשנא דארמית
יהא שם ליהוי "רב פפא"
תא שמע(שם.קטע(3, 6))
תא שמע(שם.החלף("רב", "מר"))
תא שמע(שם)
```

```text
פפא
מר פפא
רב פפא
```

The last line shows an important rule: a method never changes the text. It returns
new text. If you want to keep the result, store it:
`שם ליהוי שם.החלף("רב", "מר")`.

The [README](../README.md#text) lists all methods.

## Common mistake

Calculating with text. `"5"` in quotes is a character, not a number. The message
says that a number was expected and text was received:

```text
לשנא דארמית
תא שמע("5" אוסיף 1)
```

```text
קשיא בשורה 2 — ציפיתי למספר וקיבלתי מילתא
```

&lrm;`"5".מספר()` turns it into the number 5. A variable also keeps its type, so one that
was created with a number cannot hold text later.

## Remember

- &lrm;`צרף` joins, and `אוסיף` adds. Put calculations in parentheses.
- Write `מילתא` before a text parameter, and before a function that returns text.
- Positions go from 0 to the length minus 1.
- Methods return new text and leave the original unchanged.

## Questions

**1.** What does this print?

```text
לשנא דארמית
יהא א ליהוי "תלמוד"
א.הפוך()
תא שמע(א.קטע(0, 2) צרף א.מנין())
```

<details>
<summary>Solution</summary>

```text
תל5
```

Line 3 has no effect, because its result is not stored. `קטע(0, 2)` gives positions
0 and 1.

</details>

**2.** A palindrome reads the same in both directions, like אבא. Write
`פלינדרום(מילה)`, which returns whether a word is one, and try it with two words.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מהלך פלינדרום(מילתא מילה) {
    הדר מילה שוי מילה.הפוך()
}
תא שמע(פלינדרום("אבא"))
תא שמע(פלינדרום("אמא שלי"))
```

```text
1
0
```

The parameter is text, but the answer is true or false, which is a number. So there
is no `מילתא` before the name of the function.

</details>

**3.** Write a function that **returns** a triangle of stars with a given height,
and print one of height 4.

<details>
<summary>Hint</summary>

Keep two variables: one for the current row, which grows by one star each time,
and one for the whole result. Put `\n` between the rows, but not after the last.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מהלך מילתא משולש(גובה) {
    יהא שורה ליהוי ""
    יהא תוצאה ליהוי ""
    יהא נ ליהוי 0
    כל כמה ד נ זוטר גובה {
        שורה ליהוי שורה צרף "*"
        תוצאה ליהוי תוצאה צרף שורה
        נ אוסיף 1
        אי נ זוטר גובה {
            תוצאה ליהוי תוצאה צרף "\n"
        }
    }
    הדר תוצאה
}
תא שמע(משולש(4))
```

```text
*
**
***
****
```

With `כפול` you do not need `שורה`. In each round, join `"*".כפול(נ אוסיף 1)`.

</details>

For a finished program that uses this lesson, see
[examples/06-text.sugya](../examples/06-text.sugya).

---

Previous: [Functions](05-functions.md) | [All lessons](README.md) | Next: [Classes](07-classes.md)
