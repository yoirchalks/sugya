# 19. Constructors and private members

**You will learn to** decide how an object begins, and which parts of it the rest of
the program may touch.

You need: classes from [lesson 7](07-classes.md) and objects inside objects from
[lesson 9](09-nested.md).

## Step 1: the problem

In lesson 7, an account (`חשבון`) received a value for each field:

```text
לשנא דארמית
מינא חשבון(מילתא בעלים, מנינא יתרה, מנינא פעולות) {
}

יהא א ליהוי חשבון("רבא", 100, 0)
יהא ב ליהוי חשבון("אביי", בציר 50, 7)
תא שמע(ב.יתרה)
```

```text
-50
```

Every new account has done 0 operations (`פעולות`), so why must we write it? And
nothing prevents an account that begins below zero.

## Step 2: build it yourself

&lrm;`בנה` ("build") inside a class is a **constructor**. It runs whenever an object is
created, and sets the fields:

```text
לשנא דארמית
מינא חשבון(מילתא בעלים, מנינא יתרה, מנינא פעולות) {
    בנה(מילתא שם, סכום) {
        דידי.בעלים ליהוי שם
        אי סכום טפי 0 {
            דידי.יתרה ליהוי סכום
        }
    }
}

יהא א ליהוי חשבון("רבא", 100)
יהא ב ליהוי חשבון("אביי", בציר 50)
תא שמע(א.יתרה)
תא שמע(ב.יתרה)
תא שמע(ב.פעולות)
```

```text
100
0
0
```

Now `חשבון(...)` takes the parameters of `בנה`, and no longer one value for each field.
`בנה` has no `מהלך` before it, and you never call it by name here: calling the class
does that.

Why is `ב.יתרה` 0, when `בנה` did not set it? Before `בנה` begins, every number is 0
and every text or list is empty.

## Step 3: lock the door

The constructor refuses a negative balance, but one line can still spoil it:
`א.יתרה ליהוי בציר 50`. Write `צניעא` ("hidden, modest") before the field:

```text
לשנא דארמית
מינא חשבון(מילתא בעלים, צניעא מנינא יתרה) {
    בנה(מילתא שם) {
        דידי.בעלים ליהוי שם
    }

    מהלך הפקד(סכום) {
        אי סכום טפי 0 {
            דידי.יתרה אוסיף סכום
        }
        הדר דידי.יתרה
    }
}

יהא א ליהוי חשבון("רבא")
א.הפקד(100)
א.הפקד(בציר 30)
תא שמע(א.הפקד(5))
```

```text
105
```

The field is now **private**: only the methods of `חשבון` can read or change it. If the
balance is ever wrong, you need to search only one class for the mistake.

&lrm;`בעלים` has no `צניעא`, so it is **public**, and `א.בעלים` works everywhere.

## Step 4: private methods

A method can be private too. Use this for a step that only the class itself needs:

```text
לשנא דארמית
מינא חשבון(צניעא מנינא יתרה) {
    צניעא מהלך מותר(סכום) {
        הדר סכום טפי 0 ובהדי סכום זוטר או שוי דידי.יתרה
    }

    מהלך העבר(חשבון יעד, סכום) {
        אי דידי.מותר(סכום) {
            דידי.יתרה בציר סכום
            יעד.יתרה אוסיף סכום
            הדר אין
        }
        הדר לאו
    }

    מהלך הצג() {
        תא שמע(דידי.יתרה)
    }
}

יהא א ליהוי חשבון(100)
יהא ב ליהוי חשבון(20)
תא שמע(א.העבר(ב, 30))
תא שמע(א.העבר(ב, 500))
א.הצג()
ב.הצג()
```

```text
1
0
70
50
```

Two things to notice:

- &lrm;`העבר` changes `יעד.יתרה`, which belongs to **another** account. This is allowed,
  because private means "for this class", not "for this object".
- There is no `בנה` here, so the class takes one value for each field, even a private
  one.

## Common mistakes

Using a private field from outside. The message names the field and its class:

```text
לשנא דארמית
מינא חשבון(צניעא מנינא יתרה) {
}
יהא א ליהוי חשבון(100)
תא שמע(א.יתרה)
```

```text
קשיא בשורה 5 — יתרה צניעא במינא חשבון
```

Passing the fields when the class has a `בנה` with other parameters:

```text
לשנא דארמית
מינא מונה(מנינא ערך) {
    בנה() {
        דידי.ערך ליהוי 1
    }
}
יהא א ליהוי מונה(5)
```

```text
קשיא בשורה 7 — מספר ארגומנטים שגוי מונה.בנה
```

Leaving a field without an object. Numbers, text and lists have an empty value, but
there is no empty object, so `בנה` must create one:

```text
לשנא דארמית
מינא בית(מילתא עיר) {
}
מינא אדם(מילתא שם, בית דירה) {
    בנה(מילתא שם) {
        דידי.שם ליהוי שם
    }
}
יהא א ליהוי אדם("רבא")
```

```text
קשיא: בנה לא נתן ערך לכל השדות
```

A field that may really be empty needs `דילמא` before its type, as in
[lesson 9](09-nested.md).

## Remember

- &lrm;`בנה` runs when an object is created, and its parameters replace the list of fields.
- &lrm;`צניעא` keeps a field or a method for the methods of its own class.
- Start with private, and make public only what others need.

## Questions

**1.** What does this print?

```text
לשנא דארמית
מינא מלבן(מנינא רוחב, מנינא גובה) {
    בנה(צלע) {
        דידי.רוחב ליהוי צלע
        דידי.גובה ליהוי דידי.רוחב אוסיף 1
        צלע ליהוי 100
    }
}
יהא מ ליהוי מלבן(3)
תא שמע(מ.רוחב זימני מ.גובה)
```

<details>
<summary>Solution</summary>

```text
12
```

The width is 3 and the height 4. `צלע` is a parameter, which disappears when `בנה` ends,
so the last line of `בנה` changes nothing in the object.

</details>

**2.** Write a class `מונה` (counter) that always begins at 0. Its value must be
private. `קדם()` adds one, and `ערכו()` returns the value. Nobody should be able to make
it go back.

<details>
<summary>Hint</summary>

A `בנה` without parameters is enough, and its body may be empty.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מינא מונה(צניעא מנינא ערך) {
    בנה() {
    }

    מהלך קדם() {
        דידי.ערך אוסיף 1
    }

    מהלך ערכו() {
        הדר דידי.ערך
    }
}
יהא מ ליהוי מונה()
מ.קדם()
מ.קדם()
תא שמע(מ.ערכו())
```

```text
2
```

Without `בנה`, anyone could write `מונה(50)`.

</details>

**3.** Write a class `כיתה` (school class) with a private list of names. `הוסף(שם)` adds
a name, but only if it is not empty, and `מנין()` returns how many there are.

<details>
<summary>Solution</summary>

```text
לשנא דארמית
מינא כיתה(צניעא סדרא מילתא שמות) {
    בנה() {
    }

    מהלך הוסף(מילתא שם) {
        אי שם שאני "" {
            דידי.שמות.הוסף(שם)
        }
    }

    מהלך מנין() {
        הדר דידי.שמות.מנין()
    }
}
יהא כ ליהוי כיתה()
כ.הוסף("הלל")
כ.הוסף("")
כ.הוסף("שמאי")
תא שמע(כ.מנין())
```

```text
2
```

The list is empty before `בנה` begins, so there is nothing to set.

</details>

For a finished program that uses this lesson, see
[examples/19-constructors.sugya](../examples/19-constructors.sugya).

---

Previous: [Mathematics](18-math.md) | [All lessons](README.md) | Next: [Inheritance](20-inheritance.md)
