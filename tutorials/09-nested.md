# 9. Objects inside objects

**You will learn to** build objects out of other objects, and to use classes as
types everywhere.

You need: references from [lesson 8](08-sharing.md).

## Step 1: an object as a field

A person (`אדם`) has a name and an address, and an address (`כתובת`) has a city and
a number. So one field of a person is itself an object:

```text
לשנא דארמית
מינא כתובת(מילתא עיר, מנינא מספר) {
}

מינא אדם(מילתא שם, כתובת בית) {
}

יהא א ליהוי אדם("אביי", כתובת("פומבדיתא", 3))
תא שמע(א.שם)
תא שמע(א.בית.עיר)
```

```text
אביי
פומבדיתא
```

A class name is a type, like `מילתא` and `מנינא`. `כתובת בית` means a field named
`בית` ("home") that holds an address.

Read the dots one at a time: `א` is a person, `א.בית` is an address, and
`א.בית.עיר` is text. If you are not sure what you may write after a dot, ask what is
before it.

## Step 2: each object does its own part

A method can call the methods of its fields:

```text
לשנא דארמית
מינא כתובת(מילתא עיר, מנינא מספר) {
    מהלך מילתא תאר() {
        הדר דידי.עיר צרף " " צרף דידי.מספר
    }
}

מינא אדם(מילתא שם, כתובת בית) {
    מהלך מילתא תאר() {
        הדר דידי.שם צרף ", " צרף דידי.בית.תאר()
    }
}

יהא א ליהוי אדם("אביי", כתובת("פומבדיתא", 3))
תא שמע(א.תאר())
```

```text
אביי, פומבדיתא 3
```

Both methods have the same name, and that is fine, because they belong to different
classes. The person does not know how an address is written. If addresses get a
street one day, only `כתובת` changes.

## Step 3: functions that return objects

Write the class before the name of the function, as you did with `מילתא`. `שכן` ("a
neighbor") creates a person with the same address:

```text
לשנא דארמית
מינא כתובת(מילתא עיר, מנינא מספר) {
}

מינא אדם(מילתא שם, כתובת בית) {
}

מהלך אדם שכן(אדם א, מילתא שם) {
    הדר אדם(שם, א.בית)
}

יהא א ליהוי אדם("אביי", כתובת("פומבדיתא", 3))
יהא ב ליהוי שכן(א, "רבא")
תא שמע(ב.שם צרף " " צרף ב.בית.עיר)
תא שמע(שכן(ב, "רמי").בית.מספר)
```

```text
רבא פומבדיתא
3
```

In the last line, the call gives a person, so a dot can follow it directly.

## Step 4: sharing, one level deeper

&lrm;`שכן` passed `א.בית` on. Did it copy the address, or share it? Use the rule from the
last lesson, and predict the output:

```text
לשנא דארמית
מינא כתובת(מילתא עיר, מנינא מספר) {
}

מינא אדם(מילתא שם, כתובת בית) {
}

יהא א ליהוי אדם("אביי", כתובת("פומבדיתא", 3))
יהא ב ליהוי אדם("רבא", א.בית)

א.בית.עיר ליהוי "נהרדעא"
תא שמע(ב.בית.עיר)

ב.בית ליהוי כתובת("מחוזא", 7)
תא שמע(א.בית.עיר)
תא שמע(ב.בית.עיר)
```

```text
נהרדעא
נהרדעא
מחוזא
```

&lrm;`כתובת` was called once before the first change, so there was one address with two
owners:

```text
א ─▶ אביי ──┐
            ├──▶ פומבדיתא 3
ב ─▶ רבא  ──┘
```

- &lrm;`א.בית.עיר ליהוי ...` changes the address **itself**, so both people move.
- &lrm;`ב.בית ליהוי כתובת(...)` gives only `ב` a new address, so `א` stays.

Neither is wrong. For a family that moves together you want the first, and for one
person who moves out you want the second.

## Common mistake

Requiring every object to have another of the same class. To create the first person,
you would already need one:

```text
לשנא דארמית
מינא אדם(מילתא שם, אדם חבר) {
}
```

```text
קשיא בשורה 2 — אין דרך ליצור אדם ראשון, כי הוא צריך עצם שעוד לא נוצר. לשדה כזה יש להוסיף דילמא
```

&lrm;`דילמא` ("perhaps") lets the field also be empty, which is written `ליכא` ("there is
not"):

```text
לשנא דארמית
מינא אדם(מילתא שם, דילמא אדם חבר) {
}
יהא א ליהוי אדם("אביי", ליכא)
יהא ב ליהוי אדם("רבא", א)
אי א.חבר שוי ליכא {
    א.חבר ליהוי ב
}
תא שמע(א.חבר.שם)
```

```text
רבא
```

Using a field that is `ליכא` stops the program with an error, so check it first.

## Remember

- A class name can be the type of a field, a parameter or a result.
- Read a chain of dots from its beginning, one step at a time.
- Change a field inside a shared object to change it for all. Assign a new object to
  change it for one.
- &lrm;`דילמא` before a class allows `ליכא`, which is no object.

## Questions

**1.** With the classes from step 1 and `יהא א ליהוי אדם("אביי", כתובת("סורא", 9))`,
what is the type of each of these: `א`, `א.בית`, `א.בית.מספר`, `א.שם.מנין()`? Which
of them can you print?

<details>
<summary>Solution</summary>

&lrm;`אדם`, `כתובת`, `מנינא`, `מנינא`. You can print the last two. The first two are
objects, and objects cannot be printed.

</details>

**2.** Write the classes `מחבר` (author), with a name, and `ספר` (book), with a title
(`כותר`) and an author. Add a function that takes a book and a title, and returns a
sequel by the same author. Print both books.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מינא מחבר(מילתא שם) {
}

מינא ספר(מילתא כותר, מחבר כותב) {
    מהלך מילתא תאר() {
        הדר דידי.כותר צרף " מאת " צרף דידי.כותב.שם
    }
}

מהלך ספר המשך(ספר קודם, מילתא כותר) {
    הדר ספר(כותר, קודם.כותב)
}

יהא א ליהוי ספר("חלק ראשון", מחבר("רבינא"))
יהא ב ליהוי המשך(א, "חלק שני")
תא שמע(א.תאר())
תא שמע(ב.תאר())
```

```text
חלק ראשון מאת רבינא
חלק שני מאת רבינא
```

</details>

**3.** In your solution, add `ב.כותב.שם ליהוי "רב אשי"` before the printing. Which
books change? Is that good here?

<details>
<summary>Solution</summary>

Both, because they share one author object. Here that is good. It really is the same
person, so a corrected name should appear in every book. To give only the second
book another author, write `ב.כותב ליהוי מחבר("רב אשי")`.

</details>

For a finished program that uses this lesson, see
[examples/09-nested.sugya](../examples/09-nested.sugya).

---

Previous: [Sharing objects and memory](08-sharing.md) | [All lessons](README.md) | Next: [Lists](10-lists.md)
