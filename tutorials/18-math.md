# 18. Mathematics

**You will learn to** import `חושבנא` ("calculation"), roll dice, and calculate with
π, √2 and e, using whole numbers.

You need: loops from [lesson 4](04-loops.md) and functions from
[lesson 5](05-functions.md). You can do this lesson any time after those.

## Step 1: roll a die

Mathematical functions are in a **module**, a set of functions that you ask for when
you need it. `אייתי` ("bring") imports it, at the top of the file:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.אקראי(1, 6))
```

&lrm;`אקראי` ("random") returns a number from 1 to 6, and both ends are possible. Run the
program a few times. The result changes.

Now the computer can choose a secret number, and you have a game:

```text
לשנא דארמית
אייתי חושבנא
יהא סוד ליהוי חושבנא.אקראי(1, 100)
יהא ניחוש ליהוי 0
כל כמה ד ניחוש שאני סוד {
    ניחוש ליהוי בעי()
    אי ניחוש זוטר סוד {
        תא שמע("גדול יותר")
    }
    אי ניחוש טפי סוד {
        תא שמע("קטן יותר")
    }
}
תא שמע("נכון!")
```

The secret is chosen once, before the loop. What would happen if that line were
inside the loop? The number would change after every guess.

## Step 2: the same luck again

A program that behaves differently each time is hard to test. `זרע` ("seed") sets the
start of the random numbers. The same seed always gives the same numbers:

```text
לשנא דארמית
אייתי חושבנא
חושבנא.זרע(18)
יהא א ליהוי חושבנא.אקראי(1, 1000)
חושבנא.זרע(18)
יהא ב ליהוי חושבנא.אקראי(1, 1000)
תא שמע(א שוי ב)
```

```text
1
```

Use a seed while you look for a mistake, and remove it when you finish.

## Step 3: π and √2 from the Gemara

The Gemara in Sukkah 8a uses two rules:

- &lrm;**כל שיש בהיקפו שלשה טפחים יש בו רוחב טפח.** A circle that is 3 around is 1 across.
  This ratio is called π.
- &lrm;**כל אמתא בריבועא אמתא ותרי חומשי באלכסונא.** A square with a side of 1 has a
  diagonal of 1⅖. This ratio is √2.

&lrm;`פאי` multiplies a number by the first, and `אלכסון` ("diagonal") by the second:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.פאי(10))
תא שמע(חושבנא.אלכסון(10))
```

```text
30
14
```

A circle 10 wide is 30 around, and a square of 10 by 10 has a diagonal of 14.

Now try a small number:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.אלכסון(1))
```

```text
1
```

The answer should be 1⅖, but `אלכסון` gives only whole numbers, so it was rounded. The
solution is to **use a smaller unit**. Instead of 1 cubit, say 100 hundredths:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.אלכסון(100))
תא שמע(חושבנא.אוילר(1000))
```

```text
140
2718
```

140 hundredths is 1.40. In the same way, `אוילר` multiplies by e, a number that
appears in growth and interest. 2718 thousandths is 2.718.

## Step 4: a sukkah inside a circle

How large must a round sukkah be, so that a square of 4 by 4 cubits fits inside? The
corners of the square touch the circle, so the diagonal of the square is the width of
the circle. Calculate in hundredths of a cubit:

```text
לשנא דארמית
אייתי חושבנא
יהא צלע ליהוי 400
יהא רוחב ליהוי חושבנא.אלכסון(צלע)
יהא היקף ליהוי חושבנא.פאי(רוחב)
תא שמע(רוחב)
תא שמע(היקף)
```

```text
560
1680
```

The circle is 5.60 cubits wide and 16.80 around. This is the Gemara's own answer:
שיבסר נכי חומשא, seventeen less a fifth.

## Step 5: how exact is it?

Tosafot note that 1⅖ is not exact. You can check this. `שורש` is the square root,
rounded down. For a square with a side of 1000, the diagonal is the root of
1000 × 1000 × 2:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.אלכסון(1000))
תא שמע(חושבנא.שורש(1000 זימני 1000 זימני 2))
```

```text
1400
1414
```

The difference is 14 in 1414, about one percent. π is really about 3.14, so there the
difference is larger. Use the Gemara's values for its calculations, and remember the
difference when you need precision.

## Step 6: tools for whole numbers

&lrm;`מחלק` finds the largest number that divides two others. With it, you can reduce a
fraction:

```text
לשנא דארמית
אייתי חושבנא
מהלך צמצם(מונה, מכנה) {
    יהא מ ליהוי חושבנא.מחלק(מונה, מכנה)
    תא שמע((מונה פליג מ) צרף "/" צרף (מכנה פליג מ))
}

צמצם(14, 10)
צמצם(18, 24)
```

```text
7/5
3/4
```

The import is known inside functions too. There are more tools like this one:

| Function | Result | Example |
|---|---|---|
| `מוחלט(נ)` | the number without its sign | `מוחלט(בציר 5)` is 5 |
| `מזער(א, ב)`, `מרב(א, ב)` | the smaller or larger of two | `מרב(3, 8)` is 8 |
| `חזקה(בסיס, מעריך)` | a number multiplied by itself | `חזקה(2, 10)` is 1024 |
| `לוג(נ, בסיס)` | how many times you can divide by `בסיס` | `לוג(1000, 10)` is 3 |
| `כפולה(א, ב)` | the smallest number that both divide | `כפולה(4, 6)` is 12 |
| `עצרת(נ)` | 1 × 2 × 3 ... up to `נ` | `עצרת(5)` is 120 |
| `ראשוני(נ)` | 1 if the number is prime | `ראשוני(7)` is 1 |

&lrm;`סינוס` and `קוסינוס` take an angle in degrees and a radius, and tell you where a point
on a circle is. They are useful with [drawing](14-drawing.md), for example for the hand
of a clock.

## Common mistakes

Forgetting the import. The message tells you which line to add:

```text
לשנא דארמית
תא שמע(חושבנא.פאי(10))
```

```text
קשיא בשורה 2 — כדי להשתמש בחושבנא יש לכתוב בראש הקובץ: אייתי חושבנא
```

Using `פאי` as if it were a number. It needs something to multiply, so the message says
that the number of arguments is wrong:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.פאי() זימני 10)
```

```text
קשיא בשורה 3 — מספר ארגומנטים שגוי פאי
```

Asking for something that does not exist, such as the root of a negative number:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.שורש(בציר 4))
```

```text
קשיא: אין שורש למספר שלילי
```

## Remember

- &lrm;`אייתי חושבנא` goes at the top of the file.
- &lrm;`אקראי(1, 6)` includes both 1 and 6, and `זרע` repeats the same numbers.
- &lrm;`פאי` is 3 and `אלכסון` is 1⅖, as in the Gemara.
- For more digits, calculate in a smaller unit.
- [Lesson 22](22-number-types.md) teaches numbers with fractions, and
  [lesson 23](23-complex.md) the complex numbers of `חושבנא`.

## Questions

**1.** What does this print, and why are the two results different?

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.אלכסון(3) זימני 10)
תא שמע(חושבנא.אלכסון(3 זימני 10))
```

<details>
<summary>Solution</summary>

```text
40
42
```

The diagonal of 3 is 4.2. The first line rounds it to 4 and then multiplies, so the
fifth is already lost. Multiply first, and round last.

</details>

**2.** Print all prime numbers up to 20 on one line.

<details>
<summary>Hint</summary>

Collect the result in a text variable, as in [lesson 6](06-text.md).

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
אייתי חושבנא
יהא תוצאה ליהוי ""
יהא נ ליהוי 2
כל כמה ד נ זוטר או שוי 20 {
    אי חושבנא.ראשוני(נ) {
        תוצאה ליהוי תוצאה צרף נ צרף " "
    }
    נ אוסיף 1
}
תא שמע(תוצאה)
```

```text
2 3 5 7 11 13 17 19 
```

</details>

**3.** Roll two dice 1000 times, and count how often their sum is 7. About how many do
you expect?

<details>
<summary>Solution</summary>

```text
לשנא דארמית
אייתי חושבנא
יהא מנין ליהוי 0
יהא נ ליהוי 0
כל כמה ד נ זוטר 1000 {
    אי חושבנא.אקראי(1, 6) אוסיף חושבנא.אקראי(1, 6) שוי 7 {
        מנין אוסיף 1
    }
    נ אוסיף 1
}
תא שמע(מנין)
```

About 167. There are 36 possible pairs, and 6 of them give 7: that is one in six. Your
result will be a little different each time.

&lrm;`אקראי(2, 12)` would not be the same. It makes 2 as likely as 7, but with two dice only
one pair gives 2.

</details>

For a finished program that uses this lesson, see
[examples/18-math.sugya](../examples/18-math.sugya). The
[README](../README.md#mathematics) lists all the functions.

---

Previous: [Under the hood](17-machine.md) | [All lessons](README.md) | Next: [Constructors and private members](19-constructors.md)
