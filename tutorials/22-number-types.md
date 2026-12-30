# 22. Types of numbers

**You will learn to** calculate with fractions, choose a type for a number, and know
what happens when a number is too large.

You need: functions from [lesson 5](05-functions.md) and text from
[lesson 6](06-text.md). You can do this lesson any time after those. One step also uses
a class from [lesson 7](07-classes.md) and a list from [lesson 10](10-lists.md).

## Step 1: a decimal point

Until now every number was whole, so `7 פליג 2` was 3. Write a decimal point, and the
fraction stays:

```text
לשנא דארמית
תא שמע(7 פליג 2)
תא שמע(7.0 פליג 2)
```

```text
3
3.5
```

The point decides the **type** of the number. `7` is a `מנינא`, a whole number. `7.0` is
a `כפול` ("double"), a number that can have a fraction. When the two meet, the result is
a `כפול`.

A variable takes the type of its first value, and keeps it:

```text
לשנא דארמית
יהא מידה ליהוי 2.5
מידה ליהוי 4
תא שמע(מידה פליג 8)
```

```text
0.5
```

&lrm;`מידה` was created as a `כפול`. The 4 becomes a `כפול` too, so the division keeps its
fraction.

## Step 2: choose the type yourself

To choose a type, write it after `יהא`, before the name:

```text
לשנא דארמית
יהא כפול אורך ליהוי 7
תא שמע(אורך פליג 2)
```

```text
3.5
```

Without `כפול`, line 2 would create a `מנינא`, and the answer would be 3.

It works in the other direction too. Putting a fraction into a whole number drops the
part after the point:

```text
לשנא דארמית
יהא מידה ליהוי 7.9
יהא שלם שלמות ליהוי מידה
תא שמע(שלמות)
```

```text
7
```

It does not round to 8. It drops the fraction, as `פליג` does.

## Step 3: money

Add ten cents and twenty cents:

```text
לשנא דארמית
תא שמע(0.1 אוסיף 0.2)
```

```text
0.30000000000000004
```

This is not a mistake in Sugya. A `כפול` counts in halves, quarters, eighths and so on,
and no sum of these is exactly 0.1, just as no decimal is exactly one third. The error is
tiny, which is fine for a length or a temperature. It is not fine for money.

&lrm;`עשרוני` ("decimal") counts in tenths and hundredths, as we do, so it is exact:

```text
לשנא דארמית
יהא עשרוני א ליהוי 0.1
יהא עשרוני ב ליהוי 0.2
תא שמע(א אוסיף ב)
תא שמע(א אוסיף ב שוי 0.3)
```

```text
0.3
1
```

It keeps six digits after the point, and rounds the rest. **Use `עשרוני` for money.**

## Step 4: types in functions, classes and lists

A type goes before the name of a parameter. Before the name of a function, it is the type
of the result:

```text
לשנא דארמית
קבוע עשרוני מעמ ליהוי 0.18

מהלך עשרוני לתשלום(עשרוני מחיר) {
    הדר מחיר אוסיף מחיר זימני מעמ
}

תא שמע(לתשלום(50))
תא שמע(לתשלום(19.90))
```

```text
59
23.482
```

Parameters and results without a type are `מנינא`, so without `עשרוני` the fractions
would be lost.

Fields and lists work in the same way:

```text
לשנא דארמית
מינא מוצר(מילתא שם, עשרוני מחיר, קצר כמות) {
    מהלך עשרוני סכום() {
        הדר דידי.מחיר זימני דידי.כמות
    }
}

יהא עט ליהוי מוצר("עט", 4.75, 3)
תא שמע(עט.שם צרף ": " צרף עט.סכום())

יהא מידות ליהוי סדרא כפול()
מידות.הוסף(1.5)
מידות.הוסף(2)
תא שמע(מידות[0] אוסיף מידות[1])
```

```text
עט: 14.25
3.5
```

## Step 5: how large can it be?

Every whole number has a size in **bits**, and more bits hold larger numbers:

| Type | Meaning | Bits | From | To |
|---|---|---|---|---|
| `קצר` | short | 16 | -32768 | 32767 |
| `שלם` | whole | 32 | -2147483648 | 2147483647 |
| `ארוך` | long | 64 | about -9 × 10¹⁸ | about 9 × 10¹⁸ |
| `טבעי` | natural | 64 | 0 | about 18 × 10¹⁸ |

What happens at the end? The program stops:

```text
לשנא דארמית
יהא קצר מונה ליהוי 32767
תא שמע(מונה)
מונה אוסיף 1
```

```text
32767
קשיא: גלישה במספר קצר
```

This is called **overflow**. `מנינא` has 64 bits too, but it does not stop. It continues
from the other end, and the result is negative:

```text
לשנא דארמית
תא שמע(9223372036854775807 אוסיף 1)
```

```text
-9223372036854775808
```

For ordinary counting `מנינא` is enough. Choose `ארוך` when you would rather stop than
continue with a wrong number.

&lrm;`טבעי` cannot be negative. That suits an amount that must never go below zero:

```text
לשנא דארמית
יהא טבעי מלאי ליהוי 2
מלאי בציר 3
```

```text
קשיא: גלישה במספר טבעי
```

## Step 6: two more types

&lrm;`צף` ("floating") is like `כפול` with half the bits. It is exact to about 7 digits
instead of 16:

```text
לשנא דארמית
יהא צף קטן ליהוי 1
יהא כפול גדול ליהוי 1
תא שמע(קטן פליג 3)
תא שמע(גדול פליג 3)
```

```text
0.33333334
0.3333333333333333
```

&lrm;`קבוע` ("fixed") always has 32 bits before the point and 32 after it, so its precision
is the same for large and small numbers:

```text
לשנא דארמית
יהא קבוע מיקום ליהוי 100.25
תא שמע(מיקום אוסיף 0.5)
```

```text
100.75
```

You already know the word `קבוע` from [lesson 2](02-numbers.md#step-6-a-value-that-must-not-change).
At the start of a line it creates a constant. After `יהא` it is a type.

## Which one should I use?

| You have | Use |
|---|---|
| something you count | `מנינא`, without writing a type |
| a measurement, or a result with a fraction | `כפול` |
| money | `עשרוני` |
| an amount that is never negative | `טבעי` |
| a count that must not overflow silently | `ארוך` |

The others are for special needs. When you are not sure, use `מנינא` or `כפול`.

## Common mistakes

Dividing two whole numbers, and only then storing a fraction. The fraction is lost
before it arrives:

```text
לשנא דארמית
יהא כפול חצי ליהוי 1 פליג 2
תא שמע(חצי)
```

```text
0
```

Write `1.0 פליג 2`.

Writing a number that does not fit its type. Sugya sees this before the program runs:

```text
לשנא דארמית
יהא קצר גדול ליהוי 40000
```

```text
קשיא בשורה 2 — המספר 40000 אינו מתאים לסוג קצר
```

Using a fraction as a position in a list. Even 1.0 is not allowed:

```text
לשנא דארמית
יהא רשימה ליהוי [10, 20, 30]
תא שמע(רשימה[1.0])
```

```text
קשיא בשורה 3 — ציפיתי למספר שלם וקיבלתי כפול
```

Store it in a `מנינא` first.

## Remember

- A decimal point makes a `כפול`. Without one, a number is a `מנינא`.
- A type goes before the name: `יהא עשרוני מחיר ליהוי 5`.
- &lrm;`עשרוני` is exact for money, and `כפול` is not.
- Storing a fraction in a whole number drops the part after the point.
- &lrm;`קצר`, `שלם`, `ארוך`, `טבעי`, `עשרוני` and `קבוע` stop the program on overflow.

## Questions

**1.** What does this print, and why are the results different?

```text
לשנא דארמית
תא שמע(5 פליג 2 זימני 2.0)
תא שמע(5 זימני 2.0 פליג 2)
```

<details>
<summary>Solution</summary>

```text
4
5
```

The first line begins with two whole numbers: `5 פליג 2` is 2, and only then comes the
2.0. In the second line the 2.0 comes first, so everything after it keeps its fraction.

</details>

**2.** Write a function that changes a temperature from Celsius to Fahrenheit: multiply
by 1.8 and add 32. Print the result for 36.6.

<details>
<summary>Hint</summary>

Both the parameter and the result need a type.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מהלך עשרוני פרנהייט(עשרוני מעלות) {
    הדר מעלות זימני 1.8 אוסיף 32
}
תא שמע(פרנהייט(36.6))
```

```text
97.88
```

With `כפול` you may see a tiny error at the end of the number.

</details>

**3.** Three friends share a bill of 100. Print how much each pays with `עשרוני`, and
then three times that amount. Where did the rest go?

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא עשרוני חשבון ליהוי 100
יהא עשרוני חלק ליהוי חשבון פליג 3
תא שמע(חלק)
תא שמע(חלק זימני 3)
```

```text
33.333333
99.999999
```

&lrm;`עשרוני` is exact for tenths and hundredths, but one third has no end in decimals. It was
rounded after six digits. When you share money, decide who pays the last cent.

</details>

For a finished program that uses this lesson, see
[examples/22-number-types.sugya](../examples/22-number-types.sugya). The
[README](../README.md#types-of-numbers) lists all the types.

---

Previous: [Interfaces](21-interfaces.md) | [All lessons](README.md) | Next: [Complex numbers](23-complex.md)
