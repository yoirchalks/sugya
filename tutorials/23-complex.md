# 23. Complex numbers

**You will learn to** calculate with numbers that have two parts, take the root of a
negative number, and use multiplication to turn a point.

You need: `חושבנא` from [lesson 18](18-math.md) and fractions from
[lesson 22](22-number-types.md). No earlier knowledge of complex numbers is needed.

## Step 1: a number with two parts

No ordinary number multiplied by itself gives -4, since minus times minus is plus.
Mathematicians added a new number, called **i**, and gave it one rule: i × i is -1.

A **complex number** has an ordinary part and a number of i's, such as 3+4i.
`מרוכב` ("complex") creates one:

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.מרוכב(3, 4)
תא שמע(ז)
תא שמע(חושבנא.אמיתי(ז))
תא שמע(חושבנא.דמיוני(ז))
```

```text
3+4i
3
4
```

The first part is called **real** (`אמיתי`), and the second **imaginary** (`דמיוני`).
The names are old. Both parts are a `כפול`, and can have fractions.

## Step 2: add and multiply

Complex numbers have functions instead of operators:

```text
לשנא דארמית
אייתי חושבנא
יהא א ליהוי חושבנא.מרוכב(3, 4)
יהא ב ליהוי חושבנא.מרוכב(1, 2)
תא שמע(חושבנא.חיבור(א, ב))
תא שמע(חושבנא.חיסור(א, ב))
תא שמע(חושבנא.כפל(א, ב))
תא שמע(חושבנא.חילוק(א, ב))
```

```text
4+6i
2+2i
-5+10i
2.2-0.4i
```

&lrm;`חיבור` adds each part separately, and `חיסור` subtracts. `כפל` multiplies every part by
every part:

- 3 × 1 is 3
- 3 × 2i is 6i
- 4i × 1 is 4i
- 4i × 2i is 8 × i × i, which is -8

Together that is 3 - 8 = -5, and 6i + 4i = 10i.

Now check the rule from step 1. The number i itself is `מרוכב(0, 1)`:

```text
לשנא דארמית
אייתי חושבנא
יהא י ליהוי חושבנא.מרוכב(0, 1)
תא שמע(חושבנא.כפל(י, י))
```

```text
-1+0i
```

## Step 3: the root of a negative number

In lesson 18, `שורש(בציר 4)` stopped the program. Give it a complex number instead:

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.מרוכב(בציר 4, 0)
יהא ש ליהוי חושבנא.שורש(ז)
תא שמע(ש)
תא שמע(חושבנא.חזקה(ש, 2))
```

```text
0+2i
-4+0i
```

&lrm;`שורש` and `חזקה` look at what they receive. A whole number gives a whole number, and a
complex number gives a complex number.

This solves equations that have no ordinary solution. For x² + 2x + 5 = 0, the formula
says -1 plus or minus the root of 1 - 5:

```text
לשנא דארמית
אייתי חושבנא
יהא אמצע ליהוי חושבנא.מרוכב(בציר 1, 0)
יהא ש ליהוי חושבנא.שורש(חושבנא.מרוכב(1 בציר 5, 0))
תא שמע(חושבנא.חיבור(אמצע, ש))
תא שמע(חושבנא.חיסור(אמצע, ש))
```

```text
-1+2i
-1-2i
```

The two solutions differ only in the sign of i. Such a pair is called **conjugate**, and
`צמוד` changes one into the other.

## Step 4: a point on a map

Think of 3+4i as a point: 3 steps to the right and 4 steps up. Two questions come up. How
far is it from the start, and in which direction?

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.מרוכב(3, 4)
תא שמע(חושבנא.גודל(ז))
תא שמע(חושבנא.זווית(חושבנא.מרוכב(2, 2)))
```

```text
5
45
```

&lrm;`גודל` ("size") is the distance. `זווית` ("angle") is the direction in degrees, from -180
to 180. 0 is to the right and 90 is up, so 2+2i is halfway between them, at 45.

&lrm;`מקוטב` ("polar") goes the other way, from a distance and an angle to a point:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.מקוטב(10, 90))
תא שמע(חושבנא.מקוטב(10, 180))
```

```text
0+10i
-10+0i
```

## Step 5: turn a point

Here is why complex numbers are useful. Multiplying by i turns a point by 90 degrees
around the start:

```text
לשנא דארמית
אייתי חושבנא
יהא נקודה ליהוי חושבנא.מרוכב(3, 1)
יהא רבע ליהוי חושבנא.מקוטב(1, 90)
יהא נ ליהוי 0
כל כמה ד נ זוטר 4 {
    תא שמע(נקודה)
    נקודה ליהוי חושבנא.כפל(נקודה, רבע)
    נ אוסיף 1
}
```

```text
3+1i
-1+3i
-3-1i
1-3i
```

After four quarter turns, the point is back where it began. `מקוטב(1, מעלות)` turns by
any angle, because multiplication **multiplies the sizes and adds the angles**. This is
how programs turn pictures, and how engineers calculate with waves and electricity.

## Step 6: in functions and lists

&lrm;`מרוכב` is also the name of the type, so it can stand before a parameter or the name of a
function:

```text
לשנא דארמית
אייתי חושבנא
מהלך מרוכב סובב(מרוכב נקודה, כפול מעלות) {
    הדר חושבנא.כפל(נקודה, חושבנא.מקוטב(1, מעלות))
}

יהא פינות ליהוי סדרא מרוכב()
פינות.הוסף(חושבנא.מרוכב(2, 0))
פינות.הוסף(חושבנא.מרוכב(0, 2))
יהא נ ליהוי 0
כל כמה ד נ זוטר פינות.מנין() {
    תא שמע(פינות[נ] צרף " -> " צרף סובב(פינות[נ], 90))
    נ אוסיף 1
}
```

```text
2+0i -> 0+2i
0+2i -> -2+0i
```

## Common mistakes

Using an operator. The message says that a number was expected:

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.מרוכב(1, 2)
תא שמע(ז אוסיף ז)
```

```text
קשיא בשורה 4 — ציפיתי למספר וקיבלתי מרוכב
```

Mixing in an ordinary number. The message says that the type of an argument is wrong:

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.מרוכב(1, 2)
תא שמע(חושבנא.כפל(ז, 3))
```

```text
קשיא בשורה 4 — סוג ארגומנט שגוי כפל
```

Write `חושבנא.מרוכב(3, 0)`.

To compare, use `שוים(א, ב)`, which is 1 if both parts are the same. As with any `כפול`, a
tiny error makes two results different. There is no "larger" or "smaller" between complex
numbers, but you can compare their `גודל`.

## Remember

- &lrm;`חושבנא.מרוכב(3, 4)` is 3+4i, and i × i is -1.
- &lrm;`חיבור`, `חיסור`, `כפל` and `חילוק` calculate with two complex numbers.
- &lrm;`שורש` of a complex number works for negative numbers too.
- &lrm;`גודל` and `זווית` give the distance and direction, and `מקוטב` goes back.
- Multiplying adds the angles, so it turns a point.

## Questions

**1.** What does this print? Calculate it by hand first.

```text
לשנא דארמית
אייתי חושבנא
יהא ז ליהוי חושבנא.מרוכב(2, 1)
תא שמע(חושבנא.כפל(ז, חושבנא.צמוד(ז)))
```

<details>
<summary>Solution</summary>

```text
5+0i
```

(2+i)(2-i) is 4 - 2i + 2i - i × i, which is 4 + 1. A number times its conjugate never has
an imaginary part.

</details>

**2.** You walk 3 steps right, then 5 steps up, then 15 steps left. How far are you from
the start?

<details>
<summary>Hint</summary>

Every walk is a complex number. Add them.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
אייתי חושבנא
יהא מקום ליהוי חושבנא.מרוכב(3, 0)
מקום ליהוי חושבנא.חיבור(מקום, חושבנא.מרוכב(0, 5))
מקום ליהוי חושבנא.חיבור(מקום, חושבנא.מרוכב(בציר 15, 0))
תא שמע(מקום)
תא שמע(חושבנא.גודל(מקום))
```

```text
-12+5i
13
```

</details>

**3.** Write a function that prints both solutions of x² + bx + c = 0. The solutions are
half of -b plus or minus the root of b² - 4c. Try b = 2 and c = 5, and then b = -3 and
c = 2.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
אייתי חושבנא
מהלך פתור(כפול ב, כפול ג) {
    יהא ש ליהוי חושבנא.שורש(חושבנא.מרוכב(ב זימני ב בציר 4 זימני ג, 0))
    יהא מינוס ליהוי חושבנא.מרוכב(0 בציר ב, 0)
    יהא שנים ליהוי חושבנא.מרוכב(2, 0)
    תא שמע(חושבנא.חילוק(חושבנא.חיבור(מינוס, ש), שנים))
    תא שמע(חושבנא.חילוק(חושבנא.חיסור(מינוס, ש), שנים))
}
פתור(2, 5)
פתור(בציר 3, 2)
```

```text
-1+2i
-1-2i
2+0i
1+0i
```

The second equation has ordinary solutions, 2 and 1, so the imaginary parts are 0.

</details>

For a finished program that uses this lesson, see
[examples/23-complex.sugya](../examples/23-complex.sugya). The
[README](../README.md#complex-numbers) lists all the functions.

---

Previous: [Types of numbers](22-number-types.md) | [All lessons](README.md) | Next: [Finding the waves in a signal](24-fft.md)
