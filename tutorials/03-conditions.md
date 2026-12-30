# 3. Input and conditions

**You will learn to** read a number from the keyboard, and do different things
depending on its value.

You need: variables and arithmetic from [lesson 2](02-numbers.md).

## Step 1: read a number

So far a program did the same thing every time. `בעי()` ("ask") lets the user take
part. It waits until the user types a whole number and presses Enter, and then the
number takes its place in the program:

```text
לשנא דארמית
תא שמע("בן כמה אתה?")
יהא גיל ליהוי בעי()
תא שמע(גיל אוסיף 1)
```

With the input `10`, this prints:

```text
בן כמה אתה?
11
```

Print a question first. Otherwise the program just waits, and the user does not
know why. Anything that is not a whole number stops the program with an error.

## Step 2: do something only if

&lrm;`אי` ("if") is followed by a condition and a **block**, which is the part between
`{` and `}`. The block runs only when the condition is true. `טפי` means "greater
than":

```text
לשנא דארמית
יהא גיל ליהוי בעי()
אי גיל טפי 12 {
    תא שמע("הגעת למצוות")
}
תא שמע("סוף")
```

With the input `15`, this prints:

```text
הגעת למצוות
סוף
```

Run it again and type 10. Only `סוף` appears, because that line is after the
block and always runs. The four spaces inside the block are not required, but they
let you see at a glance what belongs to it.

These are the comparisons:

| Word | Meaning |
|---|---|
| `שוי` | equal |
| `שאני` | not equal |
| `טפי` | greater than |
| `זוטר` | less than |
| `טפי או שוי` | greater or equal |
| `זוטר או שוי` | less or equal |

## Step 3: otherwise

&lrm;`ואי לאו` ("and if not") adds a second block for when the condition is false.
Exactly one of the two runs:

```text
לשנא דארמית
יהא גיל ליהוי בעי()
אי גיל טפי או שוי 13 {
    תא שמע("הגעת למצוות")
} ואי לאו {
    תא שמע("עוד מעט")
    תא שמע(13 בציר גיל)
}
```

With the input `10`, this prints:

```text
עוד מעט
3
```

Write `} ואי לאו {` on one line, as here.

When you change a condition, test the number at its edge. Here that is 13. If you
had written `טפי` instead of `טפי או שוי`, what would a 13-year-old see? "עוד מעט",
and then 0. Mistakes like this are easy to make and hard to notice.

## Step 4: more than two cases

For three cases, put another `אי` inside the second block:

```text
לשנא דארמית
יהא מספר ליהוי בעי()
אי מספר טפי 0 {
    תא שמע("חיובי")
} ואי לאו {
    אי מספר שוי 0 {
        תא שמע("אפס")
    } ואי לאו {
        תא שמע("שלילי")
    }
}
```

With the input `-5`, this prints:

```text
שלילי
```

Follow it for -5. It is not greater than 0, so the outer second block runs. There,
it is not equal to 0, so the inner second block runs.

## Step 5: combine conditions

| Word | True when |
|---|---|
| `א ובהדי ב` | both are true |
| `א או ב` | at least one is true |
| `לא א` | `א` is false |

```text
לשנא דארמית
יהא גיל ליהוי בעי()
אי גיל זוטר 0 או גיל טפי 120 {
    תא שמע("גיל לא סביר")
}
אי גיל טפי או שוי 13 ובהדי גיל זוטר 20 {
    תא שמע("בגיל העשרה")
}
```

With the input `16`, this prints:

```text
בגיל העשרה
```

Write each comparison in full. `גיל זוטר 0 או טפי 120` is not allowed, although
you might say it that way.

Sugya reads the left side first, and skips the right side if the answer is already
known. This protects you when the right side could fail. With `ב` equal to 0,
nothing is divided here:

```text
לשנא דארמית
יהא א ליהוי 12
יהא ב ליהוי 0
אי ב שאני 0 ובהדי א שיורא ב שוי 0 {
    תא שמע("מתחלק")
} ואי לאו {
    תא שמע("לא מתחלק")
}
```

```text
לא מתחלק
```

## Step 6: true and false are numbers

What does a comparison give? Print one and see:

```text
לשנא דארמית
תא שמע(3 טפי 2)
תא שמע(3 שוי 2)
יהא מבוגר ליהוי 35 טפי 18
אי מבוגר {
    תא שמע("מבוגר")
}
```

```text
1
0
מבוגר
```

True is 1 and false is 0, so you can store an answer in a variable and ask about it
later. You can also write them as `אין` ("yes") and `לאו` ("no"). In a condition,
every number except 0 counts as true.

## Common mistake

A variable created inside a block exists only until the end of that block. Using it
afterwards is an error:

```text
לשנא דארמית
אי אין {
    יהא א ליהוי 5
}
תא שמע(א)
```

```text
קשיא בשורה 5 — משתנה לא מוכר א
```

Create it above the `אי`, and only change it inside:

```text
לשנא דארמית
יהא א ליהוי 0
אי אין {
    א ליהוי 5
}
תא שמע(א)
```

```text
5
```

## Remember

- &lrm;`בעי()` reads one whole number.
- &lrm;`אי` runs its block if the condition is true, and `ואי לאו` if it is false.
- &lrm;`ובהדי` needs both sides, and `או` needs one.
- Test the number at the edge of each condition.

## Questions

**1.** For which of the numbers 5, 10 and 15 does this print `כן`?

```text
לשנא דארמית
יהא נ ליהוי בעי()
אי נ טפי 5 ובהדי לא (נ שוי 10) {
    תא שמע("כן")
}
```

<details>
<summary>Solution</summary>

Only 15. The number 5 is not greater than 5, and 10 is excluded by the second
part.

</details>

**2.** Read a number and print whether it is even (`זוגי`) or odd (`אי זוגי`).

<details>
<summary>Hint</summary>

What is the remainder when you divide an even number by 2?

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא מספר ליהוי בעי()
אי מספר שיורא 2 שוי 0 {
    תא שמע("זוגי")
} ואי לאו {
    תא שמע("אי זוגי")
}
```

With the input `7`, this prints:

```text
אי זוגי
```

If you compared the remainder with 1 instead, negative odd numbers would be wrong,
because the remainder of -7 is -1.

</details>

**3.** Read three numbers and print the largest.

<details>
<summary>Hint</summary>

Suppose that the first is the largest. Then let each of the others prove you
wrong.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא א ליהוי בעי()
יהא ב ליהוי בעי()
יהא ג ליהוי בעי()
יהא גדול ליהוי א
אי ב טפי גדול {
    גדול ליהוי ב
}
אי ג טפי גדול {
    גדול ליהוי ג
}
תא שמע(גדול)
```

With the input `4`, `9`, `6`, this prints:

```text
9
```

You could also compare every pair, but this way a fourth number needs only one
more `אי`.

</details>

For a finished program that uses this lesson, see
[examples/03-conditions.sugya](../examples/03-conditions.sugya).

---

Previous: [Numbers and variables](02-numbers.md) | [All lessons](README.md) | Next: [Loops](04-loops.md)
