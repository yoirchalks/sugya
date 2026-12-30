# 21. Interfaces

**You will learn to** let different classes work together because of what they can do,
even when they have nothing else in common.

You need: inheritance from [lesson 20](20-inheritance.md).

## Step 1: the problem

A shop sells books, and coffee by the cup. Both have a price (`מחיר`), and a function
should add them up. What type should its parameter have?

A book is not a kind of coffee, and coffee is not a kind of book. We could invent a
parent for both, but it would have no fields and no useful methods. All that matters is
that **each can tell its price**.

## Step 2: state the condition

&lrm;`תנאי` ("condition") describes this. It is called an **interface**:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}

מינא ספר(מילתא שם, מנינא עמודים) מקיים נמכר {
    מהלך מחיר() {
        הדר 20 אוסיף דידי.עמודים פליג 10
    }
}

מינא קפה(מנינא כוסות) מקיים נמכר {
    מהלך מחיר() {
        הדר דידי.כוסות זימני 12
    }
}

מהלך חייב(נמכר נ) {
    תא שמע("לתשלום: " צרף נ.מחיר())
}

חייב(ספר("משלי", 100))
חייב(קפה(2))
```

```text
לתשלום: 30
לתשלום: 24
```

There are three parts:

- &lrm;`תנאי נמכר` ("sold") lists the methods that are required. They have no body, since each
  class does it in its own way.
- &lrm;`מקיים נמכר` ("fulfills") is the promise of a class that it has these methods. The
  compiler checks the promise.
- &lrm;`חייב(נמכר נ)` accepts any object whose class made the promise. As with inheritance,
  the object decides which `מחיר` runs.

## Step 3: a mixed list

A list can hold everything that fulfills a condition. Create it empty, with the
interface as its type:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
מינא ספר(מילתא שם) מקיים נמכר {
    מהלך מחיר() {
        הדר 30
    }
}
מינא קפה(מנינא כוסות) מקיים נמכר {
    מהלך מחיר() {
        הדר דידי.כוסות זימני 12
    }
}

מינא עגלה(צניעא סדרא נמכר פריטים) {
    בנה() {
    }

    מהלך הוסף(נמכר נ) {
        דידי.פריטים.הוסף(נ)
    }

    מהלך סכום() {
        יהא תוצאה ליהוי 0
        יהא נ ליהוי 0
        כל כמה ד נ זוטר דידי.פריטים.מנין() {
            תוצאה אוסיף דידי.פריטים[נ].מחיר()
            נ אוסיף 1
        }
        הדר תוצאה
    }
}

יהא ע ליהוי עגלה()
ע.הוסף(ספר("משלי"))
ע.הוסף(קפה(3))
תא שמע(ע.סכום())
```

```text
66
```

The cart (`עגלה`) will accept things that nobody has thought of yet, as long as they have
a price.

## Step 4: several conditions

A class has only one parent, but it can fulfill any number of conditions. Separate them
with `ותו`, or a comma. If there is a parent, it comes first:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
תנאי מתואר {
    מהלך מילתא תאר()
}

מינא ספר(מילתא שם) מקיים מתואר {
    מהלך מילתא תאר() {
        הדר "ספר: " צרף דידי.שם
    }
}
מינא ספרחדש(מנינא עלות) תולדת ספר מקיים נמכר ותו מתואר {
    מהלך מחיר() {
        הדר דידי.עלות אוסיף 5
    }
}

מהלך הצג(מתואר מ) {
    תא שמע(מ.תאר())
}
מהלך חייב(נמכר נ) {
    תא שמע(נ.מחיר())
}

יהא ס ליהוי ספרחדש("משלי", 40)
הצג(ס)
חייב(ס)
```

```text
ספר: משלי
45
```

A new book (`ספרחדש`) never wrote `תאר`. It inherited the method, and that is enough. It
could even leave out `מתואר`, because a subclass keeps the promises of its parent.

## Parent or interface?

| | `תולדת` | `מקיים` |
|---|---|---|
| Says | what the object **is** | what the object **can do** |
| Gives | fields and finished methods | only the obligation |
| How many | one | any number |

If the classes share code or fields, use a parent. If they share only the ability to do
something, use an interface.

## Common mistakes

Promising and not doing. The message names the missing method:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
מינא מתנה() מקיים נמכר {
}
```

```text
קשיא בשורה 5 — חסר במתנה מהלך שנדרש בתנאי: נמכר.מחיר
```

Having the method without the promise. A class must say `מקיים`, even if it has a method
with the right name:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
מינא קפה() {
    מהלך מחיר() {
        הדר 12
    }
}
מהלך חייב(נמכר נ) {
    תא שמע(נ.מחיר())
}
חייב(קפה())
```

```text
קשיא בשורה 13 — סוג ארגומנט שגוי נ
```

Creating an object from the interface. It is only a condition, so there is nothing to
create:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
יהא א ליהוי נמכר()
```

```text
קשיא בשורה 5 — אין ליצור עצם מתנאי: נמכר
```

Beginning a mixed list with `[...]`. Such a list looks only for a shared parent, so use
`סדרא נמכר()` as in step 3:

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
מינא קפה() מקיים נמכר {
    מהלך מחיר() {
        הדר 12
    }
}
מינא תה() מקיים נמכר {
    מהלך מחיר() {
        הדר 10
    }
}
יהא א ליהוי [קפה(), תה()]
```

```text
קשיא בשורה 15 — סוג איבר שגוי, נדרש קפה
```

## Remember

- &lrm;`תנאי` lists methods without bodies, and `מקיים` promises to have them.
- An interface can be the type of a parameter, a field, a return value or a list.
- Through an interface you can use only its methods.
- Write the interface before the classes that fulfill it.

## Questions

**1.** Which line is a mistake, and why?

```text
לשנא דארמית
תנאי נמכר {
    מהלך מחיר()
}
מינא קפה(מנינא כוסות) מקיים נמכר {
    מהלך מחיר() {
        הדר דידי.כוסות זימני 12
    }
}
מהלך בדוק(נמכר נ) {
    תא שמע(נ.מחיר())
    תא שמע(נ.כוסות)
}
בדוק(קפה(2))
```

<details>
<summary>Solution</summary>

```text
קשיא בשורה 12 — אין שדות לסוג נמכר
```

&lrm;`בדוק` accepts everything that is sold, and a book has no cups. Here the object happens
to be coffee, but the function promises to work with any `נמכר`.

</details>

**2.** Write an interface `צורה` (shape) with a method `שטח()` (area), and two classes, a
rectangle and a right triangle. Write a function that receives two shapes and returns the
larger area.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
תנאי צורה {
    מהלך שטח()
}
מינא מרובע(מנינא רוחב, מנינא גובה) מקיים צורה {
    מהלך שטח() {
        הדר דידי.רוחב זימני דידי.גובה
    }
}
מינא משולש(מנינא בסיס, מנינא גובה) מקיים צורה {
    מהלך שטח() {
        הדר דידי.בסיס זימני דידי.גובה פליג 2
    }
}
מהלך גדול(צורה א, צורה ב) {
    אי א.שטח() טפי ב.שטח() {
        הדר א.שטח()
    }
    הדר ב.שטח()
}
תא שמע(גדול(מרובע(3, 4), משולש(10, 5)))
```

```text
25
```

</details>

**3.** Change `גדול` so that it returns the larger **shape**, and not its area. Then print
the area of the result.

<details>
<summary>Hint</summary>

The return type goes before the name: `מהלך צורה גדול(...)`.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
תנאי צורה {
    מהלך שטח()
}
מינא מרובע(מנינא רוחב, מנינא גובה) מקיים צורה {
    מהלך שטח() {
        הדר דידי.רוחב זימני דידי.גובה
    }
}
מינא משולש(מנינא בסיס, מנינא גובה) מקיים צורה {
    מהלך שטח() {
        הדר דידי.בסיס זימני דידי.גובה פליג 2
    }
}
מהלך צורה גדול(צורה א, צורה ב) {
    אי א.שטח() טפי ב.שטח() {
        הדר א
    }
    הדר ב
}
יהא ג ליהוי גדול(מרובע(3, 4), משולש(10, 5))
תא שמע(ג.שטח())
```

```text
25
```

</details>

For a finished program that uses this lesson, see
[examples/21-interfaces.sugya](../examples/21-interfaces.sugya).

---

Previous: [Inheritance](20-inheritance.md) | [All lessons](README.md) | Next: [Types of numbers](22-number-types.md)
