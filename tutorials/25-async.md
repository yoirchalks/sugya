# 25. Doing several things at once

**You will learn to** start work that takes time, go on with something else, and collect
the result later.

You need: functions from [lesson 5](05-functions.md), lists from
[lesson 10](10-lists.md) and `כל … בגו` from [lesson 4](04-loops.md).

## Step 1: wait

&lrm;`הבטחה.השהה` ("delay") waits for a number of milliseconds. A second has 1000:

```text
לשנא דארמית
תא שמע("רגע")
המתן הבטחה.השהה(1000)
תא שמע("עבר")
```

```text
רגע
עבר
```

There are two parts here. `הבטחה.השהה(1000)` returns at once with a **promise**, `הבטחה`:
something that will have a result later. `המתן` ("wait") stops until the promise has its
result. Remove the word `המתן` and run the program again: it no longer pauses between the
two lines.

## Step 2: a function that takes time

Write `אדהכי` ("meanwhile") before `מהלך`, and the function may use `המתן`:

```text
לשנא דארמית
אדהכי מהלך מילתא בשל(מילתא מאכל, זמן) {
    תא שמע(מאכל צרף " על האש")
    המתן הבטחה.השהה(זמן)
    הדר מאכל צרף " מוכן"
}

יהא מרק ליהוי בשל("מרק", 200)
יהא ביצה ליהוי בשל("ביצה", 100)
תא שמע("עורכים את השולחן")
תא שמע(המתן מרק)
תא שמע(המתן ביצה)
```

```text
מרק על האש
ביצה על האש
עורכים את השולחן
מרק מוכן
ביצה מוכן
```

- Calling the function starts it at once. At its first `המתן` the caller goes on, and has a
  promise.
- The function says `הדר` with a `מילתא`, and the caller receives a `הבטחה מילתא`. `המתן`
  turns the second into the first.
- The whole program takes 200 milliseconds and not 300, since both are on the fire at the
  same time.

Only the main program and functions marked `אדהכי` may use `המתן`.

## Step 3: wait for all of them

&lrm;`הבטחה.כולם` ("all") receives a list of promises. Its result is the list of their results,
in the same order:

```text
לשנא דארמית
אדהכי מהלך כפול2(נ) {
    המתן הבטחה.השהה(100 בציר נ)
    הדר נ זימני 2
}

כל נ בגו המתן הבטחה.כולם([כפול2(1), כפול2(20), כפול2(3)]) {
    תא שמע(נ)
}
```

```text
2
40
6
```

&lrm;`הבטחה.ראשון` ("first") receives such a list too, and gives the result of whichever is
ready first.

## Step 4: pages from the internet

This is where waiting matters most. With `המתן` before a call of `רשתא`, other functions
go on until the answer arrives:

```text
לשנא דארמית
אייתי רשתא
אדהכי מהלך אורך(מילתא כתובת) {
    הדר (המתן רשתא.קרא(כתובת)).מנין()
}

יהא א ליהוי אורך("https://example.com")
יהא ב ליהוי אורך("https://example.org")
תא שמע((המתן א) אוסיף (המתן ב))
```

The parentheses around `המתן רשתא.קרא(כתובת)` are needed: without them, `.מנין()` would
belong to what is not there yet.

## Step 5: one at a time

Only one function runs at any moment. The others get their turn when it says `המתן`, or
when it ends. So nothing changes behind your back between two waits, but a long
calculation without `המתן` holds up everything else.

## Common mistakes

**Forgetting `המתן`.**

```text
תא שמע(הבטחה.השהה(5))
```

```text
קשיא בשורה 1 — אין להדפיס הבטחה מנינא. האם חסר המתן?
```

**Waiting too early.** This takes 200 milliseconds, because the second starts only after
the first ends. Start both, and then wait:

```text
המתן הבטחה.השהה(100)
המתן הבטחה.השהה(100)
```

## Questions

**1.** What does this print?

```text
לשנא דארמית
אדהכי מהלך אמור(מילתא מה) {
    תא שמע(מה)
    המתן הבטחה.השהה(0)
    תא שמע(מה)
}

אמור("א")
תא שמע("ב")
```

<details>
<summary>Solution</summary>

```text
א
ב
א
```

The call runs up to its first `המתן`. Then the main program goes on, and when it ends, the
function still finishes.

</details>

**2.** Three runners need 90, 10 and 50 milliseconds. Print each when they arrive, then the
winner as soon as it is known, and at the end how many arrived.

<details>
<summary>Hint</summary>

Keep the promises in a list, and give it to `הבטחה.ראשון` and then to `הבטחה.כולם`.

</details>

<details>
<summary>Solution</summary>

See [solutions/25-async.sugya](solutions/25-async.sugya).

```text
ארנב הגיע
המנצח: ארנב
סוס הגיע
צב הגיע
הגיעו 3
```

</details>

For a finished program that uses this lesson, see
[examples/25-async.sugya](../examples/25-async.sugya). The
[README](../README.md#async-functions) describes all the rules.

---

Previous: [Finding the waves in a signal](24-fft.md) | Next: [When something goes wrong](26-exceptions.md) | [All lessons](README.md)
