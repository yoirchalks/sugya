#!/bin/sh
# Tests of כוותא. A script stands in for the user, so no display is needed.
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
arch=${ARCH:-$(uname -m)}
case $arch in aarch64) arch=arm64;; esac
platform=native
case $(uname -s) in
    MINGW*|MSYS*)
        platform=windows
        d=$(cygpath -m "$d")
        export MSYS2_ARG_CONV_EXCL='*'
        cl -nologo -std:c++17 -utf-8 -EHsc "-Fo$d/sugya.obj" "-Fe$d/sugya.exe" sugya.cpp >&2
        for f in runtime window async; do cl -nologo -c -TC -W3 -utf-8 "-Fo$d/$f.obj" $f.c >&2; done
        for f in runtime async; do cl -nologo -c -TC -W3 -utf-8 -DSUGYA_EXCEPTIONS "-Fo$d/$f-exceptions.obj" $f.c >&2; done
        cl -nologo -c -TC -W3 -utf-8 -DSUGYA_ASYNC "-Fo$d/window-async.obj" window.c >&2
        cl -nologo -c -std:c++17 -W3 -utf-8 -EHsc "-Fo$d/backend.obj" window_windows.cpp >&2;;
    Darwin)
        c++ -std=c++17 sugya.cpp -o "$d/sugya"
        for f in runtime window async; do cc -arch "$arch" -Wall -Wextra -Werror -c $f.c -o "$d/$f.o"; done
        for f in runtime async; do cc -arch "$arch" -Wall -Wextra -Werror -DSUGYA_EXCEPTIONS -c $f.c -o "$d/$f-exceptions.o"; done
        cc -arch "$arch" -Wall -Wextra -Werror -DSUGYA_ASYNC -c window.c -o "$d/window-async.o"
        cc -arch "$arch" -Wall -fobjc-arc -c window_mac.m -o "$d/backend.o"
        libraries='-framework Cocoa -framework QuartzCore';;
    *)
        c++ -std=c++17 sugya.cpp -o "$d/sugya"
        for f in runtime window async; do cc -O1 -Wall -Wextra -Werror -c $f.c -o "$d/$f.o"; done
        for f in runtime async; do cc -O1 -Wall -Wextra -Werror -DSUGYA_EXCEPTIONS -c $f.c -o "$d/$f-exceptions.o"; done
        cc -O1 -Wall -Wextra -Werror -DSUGYA_ASYNC -c window.c -o "$d/window-async.o"
        # shellcheck disable=SC2046
        cc -Wall -Wextra -c window_linux.c $(pkg-config --cflags gtk+-3.0) -o "$d/backend.o"
        libraries="$(pkg-config --libs gtk+-3.0) -lm";;
esac
compile() { "$d/sugya" "$1" ${OPT:-} --platform $platform --arch "$arch"; }
build() {
    compile "$1" > "$d/program.s"
    window=window async='' variant=''
    ! grep -q sugya_land "$d/program.s" || variant=-exceptions
    ! grep -q sugya_task_ "$d/program.s" || { window=window-async; async=1; }
    if [ $platform = windows ]; then
        ml64 -nologo -c -Fo "$d/program.obj" "$d/program.s" >&2
        cl -nologo "-Fe$d/program.exe" "$d/program.obj" "$d/runtime$variant.obj" "$d/$window.obj" ${async:+"$d/async$variant.obj"} "$d/backend.obj" \
            user32.lib gdi32.lib gdiplus.lib usp10.lib ole32.lib >&2
        return
    fi
    if [ "$(uname -s)" = Darwin ]; then set -- -arch "$arch"; else set --; fi
    # shellcheck disable=SC2086
    cc "$@" "$d/program.s" "$d/runtime$variant.o" "$d/$window.o" ${async:+"$d/async$variant.o"} "$d/backend.o" $libraries -o "$d/program"
}
# Run the last program with a script, and expect its output.
expect() {
    status=0
    SUGYA_WINDOW_SCRIPT=$1 "$d/program" > "$d/output" 2>"$d/error" || status=$?
    actual=$(tr -d '\r' < "$d/output")
    if [ $status != 0 ] || [ "$actual" != "$2" ]; then
        echo "Script: $1" >&2
        echo "Expected: $2" >&2
        echo "Actual ($status): $actual" >&2
        cat "$d/error" >&2
        exit 1
    fi
}
program() { { echo 'לשנא דארמית'; echo 'אייתי כוותא'; echo 'אייתי אירועים'; cat; } > "$d/check.sugya"; build "$d/check.sugya"; }

# Components at positions chosen by the program
build examples/window.sugya
expect "click 100 87;type אבייx;delete;click 316 136;click 265 227;click 265 227;save $d/window.png" 'אביי: 4'
test -s "$d/window.png"
expect 'click 265 227;click 100 227;type א' ': 0'
# A press that is released elsewhere is not a click.
expect 'press 265 227;release 5 5;press 5 5;release 265 227' ': 0'

# Text editing. The field starts at the right, so left moves forward.
program <<'END2'
יהא ש ליהוי "אבג דה"
כוותא.התחל("א", 300, 200)
כל כמה ד כוותא.פעיל() {
    ש ליהוי כוותא.שדה(ש)
}
תא שמע(ש)
END2
expect 'key טאב;type א' א
expect 'click 280 30;type 1' '1אבג דה'
expect 'click 280 30;key שמאל;type 1;key סיום;type 2;key התחלה;type 3' '3א1בג דה2'
expect 'click 280 30;key הזזה+שמאל;key הזזה+שמאל;delete' 'ג דה'
expect 'click 280 30;key הזזה+שמאל;key פקודה+c;key סיום;key פקודה+v;key פקודה+v' 'אבג דהאא'
expect 'click 280 30;key פקודה+a;key פקודה+x;type ב;key פקודה+v' 'באבג דה'
expect 'press 280 30;move 20 30;release 20 30;type ד' ד
expect 'click 280 30;click 280 150;type ד' 'אבג דה'
expect 'key טאב;key סיום;type 😀;type שָׁ;delete;delete' 'אבג דה'

program <<'END2'
יהא ש ליהוי "אב\nגד"
כוותא.התחל("א", 300, 300)
כל כמה ד כוותא.פעיל() {
    ש ליהוי כוותא.עורך(ש, 4)
}
תא שמע(ש.החלף("\n", "/"))
END2
expect 'click 280 30;key כניסה;type x' '/xאב/גד'
expect 'click 280 30;key מטה;type 1;key מעלה;type 2' 'א2ב/1גד'
expect 'click 280 30;key מעלה;key מטה;key מטה;type 1' 'אב/גד1'

# Layout: equal and unequal parts, columns within rows, and both directions
program <<'END2'
מהלך שים(שם) {
    אי כוותא.כפתור("" צרף שם) {
        תא שמע(שם)
    }
}
יהא ש ליהוי [0]
כוותא.התחל("א", 432, 400)
כל כמה ד כוותא.פעיל() {
    כוותא.שורה(2)
        שים(1)
        שים(2)
        שים(3)
    כוותא.סוף()
    כוותא.שורה([3, 1])
        שים(4)
        כוותא.עמודה()
            שים(5)
            שים(6)
        כוותא.סוף()
    כוותא.סוף()
    כוותא.כיוון(0)
    כוותא.שורה()
        שים(7)
        כוותא.רווח(100)
        שים(8)
    כוותא.סוף()
    כוותא.כיוון(1)
    ש ליהוי כוותא.שטח(20)
    כוותא.מקום(181, בציר 165, 50, 30)
    שים(9)
    אי אירועים.נלחץ("פקודה+s") {
        תא שמע(ש[0] צרף " " צרף ש[1] צרף " " צרף ש[2] צרף " " צרף ש[3])
    }
}
END2
expect 'click 400 30;click 30 30;click 400 75;click 30 75' '1
2
3'
expect 'click 130 120;click 30 120;click 30 160;click 30 208;click 190 208;click 20 360;key פקודה+s' '4
5
6
7
8
9
0 -46 400 20'

# Choices, sliders and check boxes
program <<'END2'
יהא א ליהוי 0
יהא ב ליהוי 5
יהא ג ליהוי 0
יהא לחיצות ליהוי 0
כוותא.התחל("א", 300, 300)
כל כמה ד כוותא.פעיל() {
    א ליהוי כוותא.בחירה(["א", "ב", "ג"], א)
    ב ליהוי כוותא.מחוון(ב, בציר 10, 10)
    ג ליהוי כוותא.סימון("סימון", ג)
    אי כוותא.כפתור("א") {
        לחיצות ליהוי לחיצות אוסיף 1
    }
}
תא שמע(א צרף " " צרף ב צרף " " צרף ג צרף " " צרף לחיצות)
END2
expect 'click 100 30' '0 5 0 0'
expect 'click 100 30;click 100 100' '1 5 0 0'
expect 'click 100 30;key מטה;key מטה;key כניסה;click 100 165' '2 5 0 1'
# A click outside only closes the list, and one inside does not go through it.
expect 'click 100 30;click 275 120' '2 5 0 0'
expect 'click 100 30;click 100 250;click 100 165' '0 5 0 1'
expect 'click 100 30;key ביטול;click 100 165' '0 5 0 1'
expect 'press 25 77;move 270 77;release 500 77;click 275 120' '0 -10 1 0'
expect 'click 25 77;click 20 120' '0 10 0 0'

# Scrolling reaches a button that starts outside the region.
program <<'END2'
יהא נ ליהוי 0
כוותא.התחל("א", 300, 300)
כל כמה ד כוותא.פעיל() {
    כוותא.גלילה(100)
        נ ליהוי 0
        כל כמה ד נ זוטר 10 {
            אי כוותא.כפתור("" צרף נ) {
                תא שמע(נ)
            }
            נ ליהוי נ אוסיף 1
        }
    כוותא.סוף()
}
END2
expect 'click 100 30;click 100 120;move 100 50;scroll 44;click 100 30;scroll 9999;click 100 100' '0
1
9'
expect 'press 20 20;move 20 200;release 20 200;click 100 100' 9

# Animation, keys that are held, resizing and closing
program <<'END2'
יהא מ ליהוי [0]
כוותא.התחל("א", 300, 300)
כוותא.גמיש(100, 100)
כוותא.הנפש(30)
כל כמה ד כוותא.פעיל() {
    מ ליהוי כוותא.מידות()
    אי אירועים.לחוץ("ימין") {
        תא שמע(כוותא.זמן() צרף " " צרף מ[0] צרף " " צרף מ[1])
    }
    אי אירועים.נלחץ("q") {
        כוותא.סגור()
    }
}
END2
expect 'wait 250;key ימין;resize 400 200;wait 50;key ימין;key q;key ימין' '250 300 300
300 400 200'

# Images, and the shapes of the examples
program <<END2
כוותא.התחל("א", 300, 300)
כל כמה ד כוותא.פעיל() {
    כוותא.תמונה("$d/window.png")
    כוותא.תמונה("$d/window.png", בציר 75, בציר 75, 50, 50)
}
תא שמע("סוף")
END2
expect "save $d/image.png" סוף
test -s "$d/image.png"
build examples/ball.sugya
expect "wait 1;wait 1;save $d/ball.png" 0
build examples/components.sugya
expect 'wait 1;resize 320 400;wait 1' 'שורה ראשונה
שורה שניה'
for f in examples/1[2-6]-*.sugya; do
    build "$f"
    SUGYA_WINDOW_SCRIPT='wait 1;click 20 20;key ימין' "$d/program" >/dev/null
done

# Every value is freed.
build examples/components.sugya
SUGYA_WINDOW_SCRIPT='click 200 80;type אב;click 200 126;key מטה;key כניסה;key פקודה+s' SUGYA_TRACE=1 \
    "$d/program" 2>"$d/error" >/dev/null
test "$(grep -c '^new' "$d/error")" = "$(grep -c 'refs=0' "$d/error")"

# Tasks go on while the window is open, and may draw.
program <<'END2'
מינא מצב(מילתא טקסט, מנינא מונה) {
    אדהכי מהלך טען() {
        המתן הבטחה.השהה(20)
        דידי.טקסט ליהוי "נטען"
        כוותא.צבע(1, 2, 3)
        כוותא.מלבן(0, 0, 10, 10)
        כל כמה ד דידי.מונה זוטר 3 {
            המתן הבטחה.השהה(1)
            דידי.מונה אוסיף 1
        }
    }
}
כוותא.התחל("א", 300, 200)
יהא מ ליהוי מצב("טוען", 0)
מ.טען()
יהא קודם ליהוי ""
כל כמה ד כוותא.פעיל() {
    אי מ.טקסט שאני קודם {
        קודם ליהוי מ.טקסט
        תא שמע(קודם)
    }
    כוותא.כתוב(מ.טקסט)
}
תא שמע(מ.מונה)
END2
expect 'wait 1;wait 40;wait 5;wait 5;wait 5;wait 5' 'טוען
נטען
3'
SUGYA_WINDOW_SCRIPT='wait 40;wait 5' SUGYA_TRACE=1 "$d/program" 2>"$d/error" >/dev/null
test "$(grep -c '^new' "$d/error")" = "$(grep -c 'refs=0' "$d/error")"

# Errors that are caught, also in tasks, do not close the window.
program <<'END2'
אדהכי מהלך טען() {
    נסי {
        המתן הבטחה.השהה(5)
        קשיא "במשימה"
    } תירוץ ק {
        תא שמע(ק.הודעה)
    }
}
נסי { כוותא.מלבן(1, 2, 3, 4) } תירוץ ק { תא שמע(ק.הודעה) }
כוותא.התחל("א", 300, 200)
טען()
יהא נ ליהוי 0
כל כמה ד כוותא.פעיל() {
    נ אוסיף 1
    נסי {
        כוותא.צבע(נ, 300, 0)
    } תירוץ ק {
        אי נ שוי 1 { תא שמע(ק.הודעה) }
    }
    כוותא.כתוב("א" צרף נ)
}
תא שמע("סוף")
END2
expect 'wait 1;wait 20;wait 1' "$(printf 'יש לקרוא תחילה לכוותא.התחל\nערכי צבע הם מ־0 עד 255\nבמשימה\nסוף')"
SUGYA_WINDOW_SCRIPT='wait 1;wait 20' SUGYA_TRACE=1 "$d/program" 2>"$d/error" >/dev/null
test "$(grep -c '^new' "$d/error")" = "$(grep -c 'refs=0' "$d/error")"

# Errors while running
fails() {
    build "$d/check.sugya"
    if SUGYA_WINDOW_SCRIPT='wait 1' "$d/program" >/dev/null 2>"$d/error"; then
        echo "No error: $(cat "$d/check.sugya")" >&2; exit 1
    fi
    grep -q "$1" "$d/error"
}
printf 'אייתי כוותא\nכוותא.מלבן(1, 2, 3, 4)\n' > "$d/check.sugya"
fails 'כוותא.התחל'
for bad in 'כוותא.שורה()|סוף' 'כוותא.סוף()|סוף' 'כוותא.כפתור("א", 1, 1, 0, 1)|מידות' \
    'כוותא.תמונה("חסר.png")|חסר.png' 'אירועים.נלחץ("אבג")|מקש' 'כוותא.בחירה(["א"], 1)|הבחירה' \
    'כוותא.מחוון(1, 2, 2)|מחוון' 'כוותא.הנפש(1000)|קצב' 'כוותא.שורה([1, 0])|חלק'; do
    printf 'אייתי כוותא\nאייתי אירועים\nכוותא.התחל("א", 100, 100)\nכל כמה ד כוותא.פעיל()\n%s\nהדרן\n' "${bad%|*}" > "$d/check.sugya"
    fails "${bad##*|}"
done
# Errors while compiling
for bad in 'כוותא.חסר()' 'כוותא.צבע(1, 2)' 'כוותא.כתוב(1, 2, 3, 4)' 'כוותא.שורה("א")' 'כוותא.כפתור("א", 1)' 'כוותא.סוף(1'; do
    printf 'אייתי כוותא\n%s\n' "$bad" > "$d/check.sugya"
    if compile "$d/check.sugya" >/dev/null 2>"$d/error"; then echo "No error: $bad" >&2; exit 1; fi
    grep -q קשיא "$d/error"
done
# The import, and the window as a value
program <<'END2'
מינא לוח(כוותא ח, מנינא לחיצות) {
    מהלך צייר() {
        אי דידי.ח.כפתור("א") {
            דידי.לחיצות ליהוי דידי.לחיצות אוסיף 1
        }
    }
}
מהלך כוותא פתח_חדשה(מילתא שם) {
    כוותא.התחל(שם, 300, 200)
    הדר כוותא
}
מהלך מילתא ערוך(כוותא ח, מילתא ש) {
    הדר ח.שדה(ש)
}
יהא חלון ליהוי פתח_חדשה("א")
יהא ל ליהוי לוח(חלון, 0)
יהא ש ליהוי ""
כל כמה ד חלון.פעיל() {
    ל.צייר()
    ש ליהוי ערוך(חלון, ש)
    חלון ליהוי כוותא
}
תא שמע(ש צרף ל.לחיצות)
END2
expect 'click 100 30;click 100 75;type א' א1
SUGYA_WINDOW_SCRIPT='click 100 30' SUGYA_TRACE=1 "$d/program" 2>"$d/error" >/dev/null
test "$(grep -c '^new' "$d/error")" = "$(grep -c 'refs=0' "$d/error")"
while IFS='|' read -r source message; do
    printf "$source\n" > "$d/check.sugya"
    if compile "$d/check.sugya" >/dev/null 2>"$d/error"; then echo "No error: $source" >&2; exit 1; fi
    grep -q "$message" "$d/error" || { echo "$source" >&2; cat "$d/error" >&2; exit 1; }
done <<'END2'
כוותא.סגור()|אייתי כוותא
יהא א = כוותא|אייתי כוותא
יהא א = 1\nאייתי כוותא|בראש הקובץ
אייתי חלון|אין מה לייבא
אייתי|חסר ביטוי
אייתי כוותא א|מיותרת
אייתי כוותא\nיהא כוותא = 1|קיים
אייתי כוותא\nתא שמע(כוותא)|להדפיס
אייתי כוותא\nיהא א = כוותא\nא.חסר()|לא מוכרת
END2
# Events and shapes
program <<'END2'
מהלך הזז(עיגול ע) {
    כל כמה ש אירועים.לחוץ("מעלה") {
        ע.קדימה אוסיף 5
    }
    כל כמה ש אירועים.לחוץ("ימין") {
        ע.ימה בציר 2 בציר 1
    }
}
יהא עיגול ליהוי עיגול(50, 50, 20)
יהא מלבן ליהוי מלבן(בציר 75, בציר 65, 50, 30)
יהא כיתוב ליהוי כיתוב("א", 0, 100, 20)
יהא הוקלד ליהוי ""
יהא נ ליהוי 0
עיגול.צבע(255, 0, 0)
כוותא.התחל("א", 300, 300)
כל כמה ד כוותא.פעיל() {
    הזז(עיגול)
    נ אוסיף אירועים.נלחץ("רווח") אוסיף 10 זימני אירועים.שוחרר("רווח")
    הוקלד ליהוי הוקלד צרף אירועים.הוקלד()
    אי עיגול.נלחץ() {
        תא שמע("עיגול")
    }
    אי מלבן.נלחץ() {
        מלבן.הסר()
        תא שמע("מלבן")
    }
    אי אירועים.זז() {
        תא שמע(אירועים.ימה() צרף "," צרף אירועים.קדימה())
    }
    אי אירועים.קליק() {
        תא שמע("קליק")
    }
    נ אוסיף 100 זימני אירועים.גלגל()
    כיתוב.תוכן ליהוי "" צרף נ
}
תא שמע(עיגול.קדימה צרף " " צרף עיגול.ימה צרף " " צרף נ צרף " " צרף הוקלד)
END2
expect "hold מעלה;wait 1;wait 1;let מעלה;key ימין;save $d/shapes.png" '65 47 0 '
expect 'hold רווח;key רווח;let רווח;type אב;scroll 2' '50 50 211 אב'
expect 'click 100 100;hold מעלה;let מעלה;click 100 116;click 81 78' '50,50
עיגול
קליק
50,34
קליק
69,72
קליק
55 50 0 '
expect 'click 210 210;click 210 210;move 1 2' '-60,-60
מלבן
קליק
קליק
149,148
50 50 0 '
SUGYA_WINDOW_SCRIPT='click 210 210;type א' SUGYA_TRACE=1 "$d/program" 2>"$d/error" >/dev/null
test "$(grep -c '^new' "$d/error")" = "$(grep -c 'refs=0' "$d/error")"
# 0, 0 is the middle, also after resizing, and shapes are placed by their center.
program <<'END2'
יהא ע ליהוי מלבן(0, 0, 20, 10)
כוותא.התחל("א", 300, 200)
כל כמה ד כוותא.פעיל() {
    אי ע.נלחץ() {
        תא שמע(אירועים.ימה() צרף " " צרף אירועים.קדימה())
    }
}
END2
expect 'click 150 100;click 141 96;click 139 100;click 150 106;resize 500 400;click 150 100;click 259 204' '0 0
9 4
-9 -4'
# A program may define these names itself.
program <<'END2'
יהא נ ליהוי 0
כוותא.התחל("א", 100, 100)
כל כמה ד כוותא.פעיל() ובהדי לא אירועים.נלחץ("q") {
    נ אוסיף אירועים.נלחץ("a")
}
תא שמע(נ)
END2
expect 'key a;key q;key a' 1
program <<'END2'
מינא עיגול(מנינא א) {
}
מהלך מלבן(א) {
    הדר א אוסיף 1
}
תא שמע(מלבן(עיגול(3).א))
END2
expect '' 4
while IFS='|' read -r source message; do
    printf "אייתי כוותא\nאייתי אירועים\n$source\n" > "$d/check.sugya"
    if compile "$d/check.sugya" >/dev/null 2>"$d/error"; then echo "No error: $source" >&2; exit 1; fi
    grep -q "$message" "$d/error" || { echo "$source" >&2; cat "$d/error" >&2; exit 1; }
done <<'END2'
כל כמה ד אירועים.לחוץ("א")\nהדרן|כל כמה ש
כל כמה ש אירועים.לחוץ("א")\nהדרן|לולאת
כוותא.לחוץ("א")|לא מוכרת
יהא ע = עיגול(1, 2)|ארגומנטים
יהא ע = עיגול(1, 2, 3)\nע.חסר()|לא מוכרת
יהא ע = עיגול(1, 2, 3)\nע.חסר + 1|שדה
END2
echo "Passed windows on $platform $arch ${OPT:-default}"
