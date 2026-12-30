# 24. Finding the waves in a signal

**You will learn to** find which waves are hidden in a list of numbers, remove the ones
you do not want, and build the list again.

You need: `חושבנא` from [lesson 18](18-math.md), lists from [lesson 10](10-lists.md) and
complex numbers from [lesson 23](23-complex.md).

## Step 1: a wave as a list

A microphone measures the air many times a second, and each measurement is a number. Such
numbers are called **samples**, and the whole list is a **signal**.

A pure tone goes up and down like a sine. Here is a wave that turns 2 full circles in 8
samples, with a height of 10:

```text
לשנא דארמית
אייתי חושבנא
מהלך סדרא מנינא גל(סיבובים, גובה, כמה) {
    יהא דגימות ליהוי סדרא מנינא()
    יהא נ ליהוי 0
    כל כמה ד נ זוטר כמה {
        דגימות.הוסף(חושבנא.קוסינוס(360 זימני סיבובים זימני נ פליג כמה, גובה))
        נ אוסיף 1
    }
    הדר דגימות
}

יהא אות ליהוי גל(2, 10, 8)
יהא נ ליהוי 0
כל כמה ד נ זוטר אות.מנין() {
    תא שמע(אות[נ])
    נ אוסיף 1
}
```

```text
10
0
-10
0
10
0
-10
0
```

## Step 2: ask which waves are there

&lrm;`תדרים` ("frequencies") receives the samples, and returns a list of the same length. Place
0 is about 0 circles, place 1 about 1 circle, place 2 about 2 circles, and so on:

```text
לשנא דארמית
אייתי חושבנא
יהא ת ליהוי חושבנא.תדרים([10, 0, בציר 10, 0, 10, 0, בציר 10, 0])
יהא נ ליהוי 0
כל כמה ד נ זוטר ת.מנין() {
    תא שמע(נ צרף ": " צרף ת[נ])
    נ אוסיף 1
}
```

```text
0: 0+0i
1: 0+0i
2: 40+0i
3: 0+0i
4: 0+0i
5: 0+0i
6: 40+0i
7: 0+0i
```

Place 2 is not zero, so the signal has a wave of 2 circles. Three things to know:

- **The size** is the height of the wave times half the number of samples: 10 × 4 is 40.
- **The second half is a mirror.** With 8 samples, place 6 repeats place 2, and place 7
  repeats place 1. For ordinary numbers, look only at the first half.
- **Place 0** is the sum of all the samples. Divide it by their number to get the average.

The results are complex because a wave has a height and also a starting point. `גודל` gives
the first, and `זווית` the second. A cosine starts at its top, so its angle is 0.

This calculation is called a **Fourier transform**, after the mathematician who said that
every signal is a sum of waves.

## Step 3: take a mixture apart

Add two waves, and the list no longer looks like either of them. `תדרים` still finds both:

```text
לשנא דארמית
אייתי חושבנא
יהא אות ליהוי סדרא מנינא()
יהא נ ליהוי 0
כל כמה ד נ זוטר 20 {
    יהא מעלות ליהוי 360 זימני נ פליג 20
    אות.הוסף(חושבנא.קוסינוס(מעלות, 1000) אוסיף חושבנא.סינוס(3 זימני מעלות, 500))
    נ אוסיף 1
}

יהא ת ליהוי חושבנא.תדרים(אות)
נ ליהוי 0
כל כמה ד נ זוטר 10 {
    יהא מנינא גובה ליהוי חושבנא.גודל(ת[נ]) פליג 10 אוסיף 0.5
    תא שמע(נ צרף ": " צרף גובה)
    נ אוסיף 1
}
```

```text
0: 0
1: 1000
2: 0
3: 500
4: 0
5: 0
6: 0
7: 0
8: 0
9: 0
```

A wave of 1 circle with height 1000, and a wave of 3 circles with height 500. Dividing by
10, half the number of samples, gives the height. Putting a fraction into a `מנינא` drops
what is after the point, so adding 0.5 first rounds it.

## Step 4: from circles to notes

How many circles a second is that? It depends on how fast the samples were taken:

> circles a second = place × samples a second ÷ number of samples

This program makes a tone of 440 circles a second, which is the note that orchestras tune
to, and then finds it by looking for the largest place:

```text
לשנא דארמית
אייתי חושבנא
יהא קצב ליהוי 8000
יהא כמה ליהוי 400
יהא אות ליהוי סדרא מנינא()
יהא נ ליהוי 0
כל כמה ד נ זוטר כמה {
    אות.הוסף(חושבנא.סינוס(360 זימני 440 זימני נ פליג קצב, 1000))
    נ אוסיף 1
}

יהא ת ליהוי חושבנא.תדרים(אות)
יהא חזק ליהוי 1
נ ליהוי 2
כל כמה ד נ זוטר כמה פליג 2 {
    אי חושבנא.גודל(ת[נ]) טפי חושבנא.גודל(ת[חזק]) {
        חזק ליהוי נ
    }
    נ אוסיף 1
}
תא שמע(חזק זימני קצב פליג כמה)
```

```text
440
```

The places here are 20 circles a second apart, because 8000 ÷ 400 is 20. More samples
give a finer answer.

## Step 5: change the waves and go back

&lrm;`דגימות` ("samples") goes the other way. It receives the list that `תדרים` made, and returns
the signal:

```text
לשנא דארמית
אייתי חושבנא
יהא ת ליהוי חושבנא.תדרים([1, 2, 3, 4])
יהא חזרה ליהוי חושבנא.דגימות(ת)
יהא נ ליהוי 0
כל כמה ד נ זוטר 4 {
    תא שמע(ת[נ] צרף " -> " צרף חזרה[נ])
    נ אוסיף 1
}
```

```text
10+0i -> 1+0i
-2+2i -> 2+0i
-2+0i -> 3+0i
-2-2i -> 4+0i
```

The interesting part is what you do in between. Put zero in a place, and that wave
disappears from the signal. Here a slow wave of 1 circle has a fast hiss of 4 circles on it:

```text
לשנא דארמית
אייתי חושבנא
יהא ת ליהוי חושבנא.תדרים([12, 5, 2, בציר 9, בציר 8, בציר 9, 2, 5])
ת[4] ליהוי חושבנא.מרוכב(0, 0)
יהא נקי ליהוי חושבנא.דגימות(ת)
יהא נ ליהוי 0
כל כמה ד נ זוטר 8 {
    תא שמע(עגל(חושבנא.אמיתי(נקי[נ])))
    נ אוסיף 1
}

מהלך מנינא עגל(כפול מספר) {
    אי מספר זוטר 0 {
        הדר מספר בציר 0.5
    }
    הדר מספר אוסיף 0.5
}
```

```text
10
7
0
-7
-10
-7
0
7
```

Place 4 is exactly in the middle of 8, so it is its own mirror. Change any other place
together with its mirror, such as 3 with 5, or the samples get an imaginary part. This is how programs remove noise from a recording, and compressing
music and pictures begins in a similar way.

## Step 6: why it is fast

The plain way compares every sample with every wave. For 1,000,000 samples that is
1,000,000 × 1,000,000 steps, which takes very long.

&lrm;`תדרים` uses the **fast Fourier transform**, or **FFT**. It splits the samples into those
in even places and those in odd places, solves each half, and joins the answers with one
multiplication for each pair. Each half is split again, until one sample is left. A million
can be halved only 20 times, so there are about 20 × 1,000,000 steps, less than a second.

Any number of samples works. A power of two, such as 1024, is the fastest.

## Common mistakes

Giving one number instead of a list:

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.תדרים(5).מנין())
```

```text
קשיא בשורה 3 — סוג ארגומנט שגוי תדרים
```

&lrm;`תדרים` accepts a `סדרא` of `מנינא`, `כפול` or `מרוכב`. `דגימות` accepts only `מרוכב`.

**Expecting an exact zero.** The calculation uses fractions, so a place that should be 0
can be 0.0000000000000004. Do not compare with 0: round, or check that the `גודל` is
small.

**Forgetting the mirror.** Searching the whole list for the largest place can find the
mirror of the wave. Search only up to half.

**Sampling too slowly.** A wave needs more than two samples in every circle. With 8000
samples a second, a tone above 4000 appears as a lower one.

## Remember

- &lrm;`חושבנא.תדרים(אות)` tells how much of each wave is in a signal.
- Place `נ` belongs to the wave of `נ` circles, and the second half is a mirror.
- &lrm;`גודל` divided by half the number of samples is the height of the wave.
- &lrm;`חושבנא.דגימות(ת)` builds the signal again.

## Questions

**1.** What does this print? Remember what place 0 is.

```text
לשנא דארמית
אייתי חושבנא
תא שמע(חושבנא.תדרים([5, 5, 5, 5])[0])
תא שמע(חושבנא.תדרים([5, 5, 5, 5])[1])
```

<details>
<summary>Solution</summary>

```text
20+0i
0+0i
```

The sum is 20. The signal never changes, so it has no waves.

</details>

**2.** You take 1000 samples a second, and 200 samples altogether. The largest place is 15.
How many circles a second does the wave make?

<details>
<summary>Solution</summary>

15 × 1000 ÷ 200 is 75.

</details>

**3.** A shop counted its customers on each day for four weeks. Does the count repeat every
week? Subtract the average, find the largest place, and print the number of days in one
circle.

<details>
<summary>Hint</summary>

The number of days in one circle is the number of samples divided by the place. Setting
place 0 to zero is the same as subtracting the average, but you can also just start the
search at place 1.

</details>

<details>
<summary>Solution</summary>

```text
לשנא דארמית
אייתי חושבנא
יהא קונים ליהוי [20, 22, 25, 30, 48, 60, 5, 21, 20, 27, 33, 50, 58, 4, 18, 23, 24, 31, 47, 63, 6, 22, 21, 26, 29, 51, 61, 5]
יהא ת ליהוי חושבנא.תדרים(קונים)
יהא חזק ליהוי 1
יהא נ ליהוי 2
כל כמה ד נ זוטר קונים.מנין() פליג 2 {
    אי חושבנא.גודל(ת[נ]) טפי חושבנא.גודל(ת[חזק]) {
        חזק ליהוי נ
    }
    נ אוסיף 1
}
תא שמע(קונים.מנין() פליג חזק)
```

```text
7
```

</details>

For a finished program that uses this lesson, see
[examples/24-fft.sugya](../examples/24-fft.sugya). The
[README](../README.md#waves-in-a-signal) describes both functions.

---

Previous: [Complex numbers](23-complex.md) | Next: [Doing several things at once](25-async.md) | [All lessons](README.md)
