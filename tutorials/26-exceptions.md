# 26. When something goes wrong

**You will learn to** go on after an error, report errors of your own, and clean up in
every case.

You need: functions from [lesson 5](05-functions.md), text from [lesson 6](06-text.md) and
inheritance from [lesson 20](20-inheritance.md). Step 5 also needs
[lesson 25](25-async.md).

## Step 1: try

Until now an error ended the program. Put what may fail in `נסי` ("try"), and the answer to
the difficulty in `תירוץ`, as in the Gemara:

```text
לשנא דארמית
נסי {
    תא שמע("12".מספר())
    תא שמע("שתים עשרה".מספר())
    תא שמע("לא מגיעים לכאן")
} תירוץ ת {
    תא שמע("לא הצליח: " צרף ת.הודעה)
}
תא שמע("ממשיכים")
```

```text
12
לא הצליח: המילתא אינה מספר שלם
ממשיכים
```

At the error, the rest of the `נסי` is skipped and the `תירוץ` runs. If there is no error,
the `תירוץ` is skipped. Either way the program then goes on after it.

&lrm;`ת` is a name that you choose. It holds an object of the class `תקלה` ("fault"), whose
field `הודעה` is the message. If you do not need it, write only `תירוץ {`.

## Step 2: raise a difficulty

Your own functions can fail too. `קשיא` stops the function, and all functions that called
it, up to the nearest `נסי`:

```text
לשנא דארמית
מהלך חלק(עוגיות, ילדים) {
    אי ילדים שוי 0 {
        קשיא "אין למי לחלק"
    }
    הדר עוגיות פליג ילדים
}

נסי {
    תא שמע(חלק(12, 4))
    תא שמע(חלק(12, 0))
} תירוץ ת {
    תא שמע(ת.הודעה)
}
```

```text
3
אין למי לחלק
```

The function does not need to know what the program will do about it. Without a `נסי`, the
program ends and prints the message after `קשיא:`, like any other error.

## Step 3: kinds of errors

To tell errors apart, or to send more than a message, make a class that inherits from
`תקלה`. Its constructor takes the message first, and then your own fields:

```text
לשנא דארמית
מינא צעיר_מדי(מנינא שנים) תולדת תקלה {
}
מהלך כנס(גיל) {
    אי גיל זוטר 0 {
        קשיא "גיל שלילי"
    }
    אי גיל זוטר 18 {
        קשיא צעיר_מדי("צעיר מדי", 18 בציר גיל)
    }
    תא שמע("ברוך הבא")
}

כל גיל בגו [20, 15, בציר 1] {
    נסי {
        כנס(גיל)
    } תירוץ צעיר_מדי צ {
        תא שמע("חזור בעוד " צרף צ.שנים צרף " שנים")
    } תירוץ ת {
        תא שמע(ת.הודעה)
    }
}
```

```text
ברוך הבא
חזור בעוד 3 שנים
גיל שלילי
```

The first `תירוץ` that fits is used. One without a class fits everything, so it must be the
last.

## Step 4: in every case

&lrm;`לבסוף` ("finally") runs whatever happens: after success, after an error, and even after
`הדר`. Use it to finish something that was started:

```text
לשנא דארמית
מהלך עבוד(מילתא מספר) {
    תא שמע("פותחים")
    נסי {
        הדר מספר.מספר()
    } לבסוף {
        תא שמע("סוגרים")
    }
}

תא שמע(עבוד("5"))
נסי {
    עבוד("חמש")
} תירוץ {
    תא שמע("לא מספר")
}
```

```text
פותחים
סוגרים
5
פותחים
סוגרים
לא מספר
```

This `נסי` has no `תירוץ`, so after the `לבסוף` the error goes on to whoever called the
function.

## Step 5: functions that take time

An error in an `אדהכי` function waits in its promise, and appears at the `המתן`:

```text
לשנא דארמית
אדהכי מהלך מנינא קרא(מילתא מספר) {
    המתן הבטחה.השהה(10)
    הדר מספר.מספר()
}

יהא א ליהוי קרא("7")
יהא ב ליהוי קרא("שבע")
תא שמע(המתן א)
נסי {
    תא שמע(המתן ב)
} תירוץ ת {
    תא שמע(ת.הודעה)
}
```

```text
7
המילתא אינה מספר שלם
```

So put the `המתן` inside the `נסי`. If nobody waits for a promise that fails, the program
ends with its error.

## Common mistakes

**Using a variable of the `נסי` after it.** It exists only between its brackets. Declare it
before the `נסי`:

```text
לשנא דארמית
נסי {
    יהא א ליהוי 5
} תירוץ {
}
תא שמע(א)
```

```text
קשיא בשורה 6 — משתנה לא מוכר א
```

**Raising something that is not an error.** Only text or an object of `תקלה` can be raised:

```text
לשנא דארמית
נסי {
    קשיא 5
} תירוץ ת {
}
```

```text
קשיא בשורה 3 — קשיא צריך מילתא או תקלה, ולא מנינא
```

**Catching everything and doing nothing.** An empty `תירוץ` also hides mistakes of your own.
Catch only what you have an answer for, and keep the `נסי` short.

## Questions

**1.** What does this print?

```text
לשנא דארמית
מהלך א() {
    נסי {
        תא שמע("א")
        קשיא "ב"
        תא שמע("ג")
    } לבסוף {
        תא שמע("ד")
    }
}

נסי {
    א()
    תא שמע("ה")
} תירוץ ת {
    תא שמע(ת.הודעה)
}
```

<details>
<summary>Solution</summary>

```text
א
ד
ב
```

&lrm;`ג` and `ה` are skipped. The `לבסוף` runs before the error reaches the `תירוץ` outside.

</details>

**2.** Write a function that adds the numbers in a list of words. It skips words that are not
numbers, and says so. If the sum is 0, it raises `אין מה לסכם`. Try it on the words of
`"5 תפוחים 7"` and of `"אין כאן מספר"`.

<details>
<summary>Hint</summary>

You need two `נסי`: one inside the loop of the function, around `מילה.מספר()`, and one
around the call.

</details>

<details>
<summary>Solution</summary>

See [solutions/26-exceptions.sugya](solutions/26-exceptions.sugya).

```text
מדלגים על תפוחים
12
מדלגים על אין
מדלגים על כאן
מדלגים על מספר
אין מה לסכם
```

</details>

For a finished program that uses this lesson, see
[examples/26-exceptions.sugya](../examples/26-exceptions.sugya). The
[README](../README.md#exceptions) describes all the rules.

---

Previous: [Doing several things at once](25-async.md) | [All lessons](README.md)
