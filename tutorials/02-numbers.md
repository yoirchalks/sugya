# 2. Numbers and variables

**You will learn to** calculate, store results under a name, change them, and mark
the ones that must not change.

You need: `תא שמע` from [lesson 1](01-hello.md).

## Step 1: arithmetic

Sugya writes operations as words, not symbols:

| Word | Meaning | Example | Result |
|---|---|---|---|
| `אוסיף` | add | `5 אוסיף 2` | 7 |
| `בציר` | subtract | `5 בציר 2` | 3 |
| `זימני` | multiply | `5 זימני 2` | 10 |
| `פליג` | divide | `17 פליג 5` | 3 |
| `שיורא` | remainder | `17 שיורא 5` | 2 |

The last two need an explanation. These are whole numbers, so division drops
the fraction. ([Lesson 22](22-number-types.md) has numbers with fractions.) If you share 17 coins among 5 people, each gets 3 (`פליג`), and 2
are left over (`שיורא`):

```text
לשנא דארמית
תא שמע(17 פליג 5)
תא שמע(17 שיורא 5)
```

```text
3
2
```

&lrm;`בציר` before a single number makes it negative: `בציר 7` is -7.

## Step 2: which operation comes first?

What does `2 אוסיף 3 זימני 4` give, 20 or 14? Decide, and then run:

```text
לשנא דארמית
תא שמע(2 אוסיף 3 זימני 4)
תא שמע((2 אוסיף 3) זימני 4)
```

```text
14
20
```

As in school, multiplication, division and remainder come before addition and
subtraction. Parentheses come before everything. When you are not sure, add them.

## Step 3: give a value a name

A **variable** is a name for a value. `יהא` ("let there be") creates it, and
`ליהוי` ("shall be") gives it its value. Here `מחיר` is a price and `כמות` is an
amount:

```text
לשנא דארמית
יהא מחיר ליהוי 12
יהא כמות ליהוי 3
תא שמע(מחיר זימני כמות)
```

```text
36
```

Read line 2 aloud as "let there be a price, and it shall be 12". Wherever the name
appears later, Sugya uses its value.

Why not just write `12 זימני 3`? The names say what the numbers **mean**, and when
the price changes, you correct one line even if the program uses it ten times.

## Step 4: change a variable

To give an existing variable a new value, leave out `יהא`. Here `סכום` is a total:

```text
לשנא דארמית
יהא סכום ליהוי 36
סכום ליהוי 30
תא שמע(סכום)
סכום ליהוי סכום בציר 6
תא שמע(סכום)
```

```text
30
24
```

Look closely at `סכום ליהוי סכום בציר 6`. In mathematics this would be nonsense,
but it is not an equation. It is an instruction with two parts:

1. Calculate the right side with the current value: 30 - 6 is 24.
2. Store the result in the name on the left.

The old value is gone. This pattern is so common that it has a short form.
`סכום בציר 6` on a line of its own does the same thing, and `סכום אוסיף 6` adds.

## Step 5: a variable does not follow another

Predict the output before you run this:

```text
לשנא דארמית
יהא מחיר ליהוי 10
יהא כפול ליהוי מחיר זימני 2
מחיר ליהוי 50
תא שמע(כפול)
```

```text
20
```

&lrm;`כפול` ("double") was calculated once, on line 3, when the price was 10. It stores
the number 20 and not the calculation, so a later change to the price does not
affect it.

A good way to understand a program is a table with the value of each variable
after each line:

| After line | `מחיר` | `כפול` |
|---|---|---|
| 2 | 10 | |
| 3 | 10 | 20 |
| 4 | 50 | 20 |

Whenever a program surprises you, draw this table.

## Step 6: a value that must not change

Some values should stay the same for the whole program, such as the number of
minutes in an hour. Create them with `קבוע` ("fixed") instead of `יהא`:

```text
לשנא דארמית
קבוע דקותבשעה ליהוי 60
יהא שעות ליהוי 3
תא שמע(שעות זימני דקותבשעה)
```

```text
180
```

This is called a **constant**. If you try to change it by mistake, Sugya tells you
before the program runs:

```text
לשנא דארמית
קבוע דקותבשעה ליהוי 60
דקותבשעה ליהוי 61
```

```text
קשיא בשורה 3 — אין לשנות קבוע: דקותבשעה
```

Use `קבוע` when you can, and `יהא` when the value has to change. A reader then knows
which names to follow through the program.

## Common mistakes

Using a name before creating it. The message says "unknown variable":

```text
לשנא דארמית
תא שמע(סכום)
```

```text
קשיא בשורה 2 — משתנה לא מוכר סכום
```

Creating the same name twice. The message says "variable already exists":

```text
לשנא דארמית
יהא סכום ליהוי 5
יהא סכום ליהוי 6
```

```text
קשיא בשורה 3 — משתנה כבר קיים
```

Using symbols. The message says that this language uses words:

```text
לשנא דארמית
תא שמע(2 + 3)
```

```text
קשיא בשורה 2 — בלשון ארמית יש להשתמש במילים
```

Dividing by zero is different. Sugya finds it only when it reaches that line, so
the lines before it do run:

```text
לשנא דארמית
תא שמע(1)
תא שמע(5 פליג 0)
```

```text
1
קשיא: חלוקה באפס או גלישה בחלוקה
```

## Remember

- &lrm;`יהא` creates a variable, once. `ליהוי` alone changes it.
- &lrm;`קבוע` creates a value that never changes.
- The right side is calculated first, and then stored.
- &lrm;`פליג` drops the fraction, and `שיורא` gives what is left.
- Zero to ten can also be words:
  `אפס חד תרין תלת ארבע חמש שית שבע תמני תשע עשר`. These words, like the
  operations, cannot be names of variables.

## Questions

**1.** What does this print? Draw the table first.

```text
לשנא דארמית
יהא א ליהוי 4
יהא ב ליהוי א אוסיף 1
א ליהוי ב זימני 2
ב אוסיף א
תא שמע(א)
תא שמע(ב)
```

<details>
<summary>Solution</summary>

```text
10
15
```

| After line | `א` | `ב` |
|---|---|---|
| 2 | 4 | |
| 3 | 4 | 5 |
| 4 | 10 | 5 |
| 5 | 10 | 15 |

</details>

**2.** Store 135 minutes in a variable. Print the number of full hours, and then
the minutes left over.

<details>
<summary>Hint</summary>

How many times does 60 fit into 135? What is left?

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא דקות ליהוי 135
תא שמע(דקות פליג 60)
תא שמע(דקות שיורא 60)
```

```text
2
15
```

</details>

&lrm;**3.** `א` is 3 and `ב` is 8. Swap them, so that `א` is 8 and `ב` is 3. Do not
write the numbers 3 and 8 again.

<details>
<summary>Hint</summary>

After `א ליהוי ב`, both are 8 and the 3 is lost. Where could you keep it?

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא א ליהוי 3
יהא ב ליהוי 8
יהא זמני ליהוי א
א ליהוי ב
ב ליהוי זמני
תא שמע(א)
תא שמע(ב)
```

```text
8
3
```

The third variable, `זמני` ("temporary"), saves the old value of `א` before it is
replaced.

</details>

For a finished program that uses this lesson, see
[examples/02-numbers.sugya](../examples/02-numbers.sugya).

---

Previous: [Hello, world](01-hello.md) | [All lessons](README.md) | Next: [Input and conditions](03-conditions.md)
