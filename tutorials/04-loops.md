# 4. Loops

**You will learn to** repeat a block, count, add up a series, and leave a loop
early.

You need: conditions and blocks from [lesson 3](03-conditions.md).

## Step 1: repeat while something is true

To print 3, 2, 1 you could write three statements. For a hundred numbers you need
a loop. `כל כמה ד` ("as long as") looks like `אי`, but after its block it goes back
and asks again:

```text
לשנא דארמית
יהא נ ליהוי 3
כל כמה ד נ טפי 0 {
    תא שמע(נ)
    נ ליהוי נ בציר 1
}
תא שמע("סוף")
```

```text
3
2
1
סוף
```

Follow it round by round:

| Round | `נ` at the start | `נ טפי 0`? | Prints | `נ` afterwards |
|---|---|---|---|---|
| 1 | 3 | yes | 3 | 2 |
| 2 | 2 | yes | 2 | 1 |
| 3 | 1 | yes | 1 | 0 |
| 4 | 0 | no | | |

The condition is checked only before each round. If it is false the first time,
the block never runs at all.

What happens without the line that changes `נ`? It stays 3, the condition stays
true, and the program prints 3 forever. Try it, and press Control-C to stop.

## Step 2: the three parts of a counting loop

Almost every counting loop has a start, a condition and a step. To count up from 1
to 4:

```text
לשנא דארמית
יהא נ ליהוי 1
כל כמה ד נ זוטר או שוי 4 {
    תא שמע(נ זימני נ)
    נ אוסיף 1
}
```

```text
1
4
9
16
```

The start is `נ ליהוי 1`, the condition is `נ זוטר או שוי 4`, and the step is
`נ אוסיף 1`, the short form from lesson 2. When a loop is wrong, check these three.

## Step 3: collect a result

To add up numbers, create a variable **before** the loop and add to it in each
round. This is the sum of 1 to 10:

```text
לשנא דארמית
יהא סכום ליהוי 0
יהא נ ליהוי 1
כל כמה ד נ זוטר או שוי 10 {
    סכום אוסיף נ
    נ אוסיף 1
}
תא שמע(סכום)
```

```text
55
```

&lrm;`סכום` starts at 0 because nothing has been added yet. The last line is after the
block, so it prints only the final result. What would you see if you moved it
inside? The sum after every round. That is a useful way to look for mistakes.

## Step 4: leave early

Sometimes you only know in the middle of a round that it is time to stop. `פוק`
("go out") leaves the loop at once. This adds numbers until the user types 0:

```text
לשנא דארמית
תא שמע("הקלד מספרים, אפס לסיום")
יהא סכום ליהוי 0
יהא קלט ליהוי 0
כל כמה ד אין {
    קלט ליהוי בעי()
    אי קלט שוי 0 {
        פוק
    }
    סכום אוסיף קלט
}
תא שמע(סכום)
```

With the input `5`, `8`, `0`, this prints:

```text
הקלד מספרים, אפס לסיום
13
```

The condition is `אין`, which is always true, so `פוק` is the only way out. You
cannot check for 0 in the condition, because the number has not been read yet.

## Step 5: skip a round

&lrm;`זיל` ("go") skips the rest of this round and goes back to the condition. Here it
skips multiples of 3:

```text
לשנא דארמית
יהא נ ליהוי 0
כל כמה ד נ זוטר 7 {
    נ אוסיף 1
    אי נ שיורא 3 שוי 0 {
        זיל
    }
    תא שמע(נ)
}
```

```text
1
2
4
5
7
```

The step is at the top this time, and that is important. If `נ אוסיף 1` were the
last line, `זיל` would skip it as well. `נ` would stay 3, and the loop would never
end.

## Step 6: a loop inside a loop

The inner loop runs from beginning to end in **every** round of the outer one.
`שורה` is a row and `טור` is a column. Predict the output:

```text
לשנא דארמית
יהא שורה ליהוי 1
יהא טור ליהוי 1
כל כמה ד שורה זוטר או שוי 2 {
    טור ליהוי 1
    כל כמה ד טור זוטר או שוי 3 {
        תא שמע(שורה זימני 10 אוסיף טור)
        טור אוסיף 1
    }
    שורה אוסיף 1
}
```

```text
11
12
13
21
22
23
```

&lrm;`טור ליהוי 1` inside the outer loop is essential. Without it, `טור` would still be
4 in the second round, and the inner loop would not run again.

In nested loops, `פוק` and `זיל` affect only the innermost loop around them.

## Step 7: let the loop count

Counting is so common that there is a shorter way. `מן` means "from" and `עד` means
"until". Predict the output:

```text
לשנא דארמית
כל נ מן 1 עד 4 {
    תא שמע(נ)
}
```

```text
1
2
3
```

The loop creates `נ`, takes the step, and stops **before** 4. You cannot change `נ`
yourself, and it does not exist after the loop.

&lrm;`בגו` ("within") goes through the characters of a text. After
[lesson 10](10-lists.md) you can use it with a list too:

```text
לשנא דארמית
כל אות בגו "אבג" {
    תא שמע(אות)
}
```

```text
א
ב
ג
```

Use `כל כמה ד` when you do not know in advance how many rounds there will be.

## Common mistake

Using `פוק` outside a loop. The message says exactly that:

```text
לשנא דארמית
פוק
```

```text
קשיא בשורה 2 — מחוץ ללולאה
```

## Remember

- A counting loop needs a start, a condition and a step.
- Create the variable that collects a result before the loop.
- `כל נ מן 0 עד 5` counts for you, from 0 to 4.
- &lrm;`פוק` leaves the loop, and `זיל` starts the next round.
- Control-C stops a program that is stuck.

## Questions

**1.** How many numbers does this print, and what is the last one?

```text
לשנא דארמית
יהא נ ליהוי 1
כל כמה ד נ זוטר 20 {
    תא שמע(נ)
    נ ליהוי נ זימני 2
}
```

<details>
<summary>Solution</summary>

Five numbers, and the last is 16:

```text
1
2
4
8
16
```

Then `נ` becomes 32, and the condition is false.

</details>

**2.** Print the multiplication table from 1 to 3, one result per line, using a
loop inside a loop.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא שורה ליהוי 1
יהא טור ליהוי 1
כל כמה ד שורה זוטר או שוי 3 {
    טור ליהוי 1
    כל כמה ד טור זוטר או שוי 3 {
        תא שמע(שורה זימני טור)
        טור אוסיף 1
    }
    שורה אוסיף 1
}
```

```text
1
2
3
2
4
6
3
6
9
```

With `מן` and `עד` this is shorter:

```text
לשנא דארמית
כל שורה מן 1 עד 4 {
    כל טור מן 1 עד 4 {
        תא שמע(שורה זימני טור)
    }
}
```

</details>

**3.** Read a number greater than 1, and print the smallest number above 1 that
divides it. For 35 that is 5. When is the answer the number itself?

<details>
<summary>Hint</summary>

Try 2, then 3, and so on. What is the condition to keep looking?

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
יהא מספר ליהוי בעי()
יהא מחלק ליהוי 2
כל כמה ד מספר שיורא מחלק שאני 0 {
    מחלק אוסיף 1
}
תא שמע(מחלק)
```

With the input `35`, this prints:

```text
5
```

The loop always ends, because every number divides itself. If the answer is the
number itself, nothing smaller divides it, so it is a prime number.

</details>

For a finished program that uses this lesson, see
[examples/04-loops.sugya](../examples/04-loops.sugya).

---

Previous: [Input and conditions](03-conditions.md) | [All lessons](README.md) | Next: [Functions](05-functions.md)
