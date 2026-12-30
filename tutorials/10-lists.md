# 10. Lists

**You will learn to** keep any number of values in one variable, and visit them
all with a loop.

You need: positions from [lesson 6](06-text.md), and references from
[lesson 8](08-sharing.md).

## Step 1: many values, one name

To store the grades of thirty students, you do not want thirty variables. A
**list** holds many values of one type. Write them in square brackets:

```text
לשנא דארמית
יהא ציונים ליהוי [90, 75, 60]
תא שמע(ציונים[0])
תא שמע(ציונים[2])
תא שמע(ציונים.מנין())
```

```text
90
60
3
```

This is just like the characters in text: the first position is 0, `מנין()` gives
the length, and the last position is the length minus 1.

Unlike text, a list can change:

```text
לשנא דארמית
יהא ציונים ליהוי [90, 75, 60]
ציונים[1] ליהוי 80
תא שמע(ציונים[1])
```

```text
80
```

## Step 2: visit every item

A list and a loop belong together. The variable `נ` goes through the positions,
and `ציונים[נ]` is the value at each one:

```text
לשנא דארמית
יהא ציונים ליהוי [90, 75, 60]
יהא סכום ליהוי 0
יהא נ ליהוי 0
כל כמה ד נ זוטר ציונים.מנין() {
    סכום אוסיף ציונים[נ]
    נ אוסיף 1
}
תא שמע(סכום פליג ציונים.מנין())
```

```text
75
```

This prints the average. Do not confuse the position with the value: in the second
round, `נ` is 1 and `ציונים[נ]` is 75.

The loop has no 3 in it, because it asks the list for its length. Add a grade to the
first line, and everything still works.

## Step 3: a list that grows

&lrm;`הוסף` ("add") puts a value at the end, and `שלוף` ("pull out") removes the last one
and returns it:

```text
לשנא דארמית
יהא שמות ליהוי ["אביי", "רבא"]
שמות.הוסף("הלל")
תא שמע(שמות.מנין())
תא שמע(שמות.שלוף())
תא שמע(שמות.מנין())
```

```text
3
הלל
2
```

Often you start with nothing. An empty `[]` would not tell Sugya what the list is
for, so write `סדרא` ("a series") and the type of its items. This collects numbers
until the user types 0, and prints them in reverse:

```text
לשנא דארמית
יהא מספרים ליהוי סדרא מנינא()
יהא קלט ליהוי בעי()
כל כמה ד קלט שאני 0 {
    מספרים.הוסף(קלט)
    קלט ליהוי בעי()
}
כל כמה ד מספרים.מנין() טפי 0 {
    תא שמע(מספרים.שלוף())
}
```

With the input `4`, `7`, `9`, `0`, this prints:

```text
9
7
4
```

You could not do this in lesson 4. A sum needs one variable, but here the program
must remember every number.

## Step 4: lists in functions

The type of a list is `סדרא` with the type of its items. This returns the largest
number in a list:

```text
לשנא דארמית
מהלך מרבי(סדרא מנינא ס) {
    יהא גדול ליהוי ס[0]
    יהא נ ליהוי 1
    כל כמה ד נ זוטר ס.מנין() {
        אי ס[נ] טפי גדול {
            גדול ליהוי ס[נ]
        }
        נ אוסיף 1
    }
    הדר גדול
}

תא שמע(מרבי([4, 19, 7]))
תא שמע(מרבי([בציר 5, בציר 2]))
```

```text
19
-2
```

Why does `גדול` start with the first item and not with 0? Because of the second
call: 0 is larger than every number in that list, so the answer would be wrong.

A list is shared, just like an object. If a function adds to its list, the caller's
list grows too.

## Step 5: lists of objects

The items can be objects. Here `כתה` is a school class of students (`תלמיד`):

```text
לשנא דארמית
מינא תלמיד(מילתא שם, מנינא ציון) {
}

יהא כתה ליהוי סדרא תלמיד()
כתה.הוסף(תלמיד("אביי", 90))
כתה.הוסף(תלמיד("רבא", 55))
כתה.הוסף(תלמיד("הלל", 100))

יהא נ ליהוי 0
כל כמה ד נ זוטר כתה.מנין() {
    אי כתה[נ].ציון טפי או שוי 60 {
        תא שמע(כתה[נ].שם)
    }
    נ אוסיף 1
}
```

```text
אביי
הלל
```

&lrm;`כתה[נ]` is a student, so `כתה[נ].שם` is a name.

With classes and lists together you can describe almost anything: a shop with its
products, or a book with its chapters. The next lesson does exactly that.

## Common mistakes

Going past the end. The message says that position 3 is outside a list whose length
is 3:

```text
לשנא דארמית
יהא ס ליהוי [5, 6, 7]
תא שמע(ס[3])
```

```text
קשיא: מקום 3 מחוץ לסדרא שאורכה 3
```

In a loop, the cause is nearly always `זוטר או שוי` where `זוטר` is needed.

Mixing types. The message says that a number is required:

```text
לשנא דארמית
יהא ס ליהוי [1, "ב"]
```

```text
קשיא בשורה 2 — סוג איבר שגוי, נדרש מנינא
```

Printing a whole list:

```text
לשנא דארמית
יהא ס ליהוי [1, 2]
תא שמע(ס)
```

```text
קשיא בשורה 3 — אין להדפיס סדרא מנינא
```

Print the items in a loop. For a list of text, `", ".חבר(ס)` joins all items with a
comma between them.

## Remember

- `[...]` creates a list with items, and `סדרא מנינא()` an empty one.
- Positions go from 0 to `מנין()` minus 1, so loop while `נ זוטר ס.מנין()`.
- &lrm;`הוסף` adds at the end, and `שלוף` removes from the end.
- All items have the same type. That can also be a list, as in `[[1, 2], [3, 4]]`.
- &lrm;`כל שם בגו שמות` goes through a list without positions.

## Questions

**1.** What does this print?

```text
לשנא דארמית
יהא א ליהוי [1, 2, 3]
יהא ב ליהוי א
ב.הוסף(א[0] אוסיף א[2])
תא שמע(א.מנין())
תא שמע(א[3])
```

<details>
<summary>Solution</summary>

```text
4
4
```

There is only one list, with two names. The new item is 1 + 3, at position 3.

</details>

**2.** Write `מקום(ס, ערך)`, which returns the position of a number in a list, or -1
if it is not there.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מהלך מקום(סדרא מנינא ס, ערך) {
    יהא נ ליהוי 0
    כל כמה ד נ זוטר ס.מנין() {
        אי ס[נ] שוי ערך {
            הדר נ
        }
        נ אוסיף 1
    }
    הדר בציר 1
}

תא שמע(מקום([8, 5, 3], 5))
תא שמע(מקום([8, 5, 3], 4))
```

```text
1
-1
```

&lrm;`הדר` leaves the loop as well as the function. Only after the whole list was checked
do you know that the number is missing. A common mistake is to return -1 in an
`ואי לאו` inside the loop, which gives up after the first item.

</details>

**3.** A list has no method that removes an item from the middle. Write a function
that returns a **new** list without the negative numbers, and print how many are
left of 4, -1, 7, -3.

<details>
<summary>Hint</summary>

Start with an empty list and add only what stays. The function returns a list, so
its definition begins with `מהלך סדרא מנינא`.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מהלך סדרא מנינא חיוביים(סדרא מנינא ס) {
    יהא תוצאה ליהוי סדרא מנינא()
    יהא נ ליהוי 0
    כל כמה ד נ זוטר ס.מנין() {
        אי ס[נ] טפי או שוי 0 {
            תוצאה.הוסף(ס[נ])
        }
        נ אוסיף 1
    }
    הדר תוצאה
}

יהא נקי ליהוי חיוביים([4, בציר 1, 7, בציר 3])
תא שמע(נקי.מנין())
תא שמע(נקי[1])
```

```text
2
7
```

You will use this method in [lesson 16](16-todo.md) to remove finished tasks.

</details>

For a finished program that uses this lesson, see
[examples/10-lists.sugya](../examples/10-lists.sugya).

---

Previous: [Objects inside objects](09-nested.md) | [All lessons](README.md) | Next: [Project: a small shop](11-project.md)
