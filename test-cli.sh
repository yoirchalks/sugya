#!/bin/sh
# Tests the Unix launcher. The language itself is tested by test.sh.
set -eu
home=$(CDPATH= cd "$(dirname "$0")" && pwd)
d=$(mktemp -d)
d=$(CDPATH= cd "$d" && pwd -P)
trap 'rm -rf "$d"' EXIT
cd "$d"
sugya() { "$home/sugya" "$@"; }
die() { echo "Failed: $*" >&2; exit 1; }
# same EXPECTED COMMAND...
same() {
    want=$1; shift
    got=$("$@") || die "status $?: $*"
    [ "$got" = "$want" ] || die "$*: $got"
}
# rejects PATTERN ARGUMENT...
rejects() {
    pattern=$1; shift
    status=0
    sugya "$@" > out 2> err || status=$?
    [ $status = 1 ] || die "status $status: sugya $*"
    [ ! -s out ] || die "wrote to stdout: sugya $*"
    grep -q -e "$pattern" err || die "sugya $*: $(cat err)"
}

# The VS Code extension depends on this line.
rejects 'Usage: .*build|run|asm'
rejects 'Unknown command: fly' fly
same "sugya 0.7.2" sugya --version
sugya help | grep -q '^Commands:' || die help
sugya build --help | grep -q '^Commands:' || die 'build --help'

same "$d/a b.sugya" sugya new 'a b.sugya'
rejects 'already exists' new 'a b.sugya'
rejects 'Expected .sugya' new other.txt
same 'שלום עולם' sugya run 'a b.sugya'
rejects 'Unknown command' -- 'a b.sugya'
same 'שלום עולם' sugya 'a b.sugya' -O
same 'שלום עולם' sugya run -O -- 'a b.sugya'


# What follows -- after the file goes to the program.
cat > args.sugya <<'END'
אייתי עלמא
כל א בגו עלמא.ארגומנטים() {
    תא שמע("<" צרף א צרף ">")
}
END
same '<-O>
<א ב>
<>
<-->
<c.sugya>' sugya run args.sugya -O -- -O 'א ב' '' -- c.sugya
same '<x>' sugya args.sugya -- x
same '' sugya run args.sugya --
rejects 'Expected one file' run args.sugya args.sugya -- x
rejects 'Expected .sugya' check args.sugya -- x

same "$d/a b" sugya build 'a b.sugya'
same 'שלום עולם' './a b'
rejects 'already exists' build 'a b.sugya'
echo old > prog
rejects 'already exists' build 'a b.sugya' -o prog
same old cat prog
same "$d/prog" sugya build -f -o prog 'a b.sugya'
same 'שלום עולם' ./prog
mkdir folder
rejects 'is a directory' build 'a b.sugya' -f -o folder
rejects 'replace the source' asm 'a b.sugya' -f -o 'a b.sugya'

sugya asm 'a b.sugya' > one.s
same "$d/two.s" sugya asm 'a b.sugya' --output=two.s
cmp one.s two.s
for arch in x86_64 arm64; do
    sugya asm 'a b.sugya' --arch $arch > option.s
    SUGYA_ARCH=$arch "$home/sugya" asm 'a b.sugya' > variable.s
    cmp option.s variable.s
done
rejects 'Unsupported architecture' run 'a b.sugya' --arch vax

echo 'תא שמע(חסר)' > bad.sugya
same 'a b.sugya: ok' sugya check 'a b.sugya'
status=0
sugya check bad.sugya 'a b.sugya' missing.sugya > out 2> err || status=$?
[ $status = 1 ] || die "check status $status"
same 'a b.sugya: ok' cat out
grep -q '^bad.sugya: קשיא בשורה 1' err || die 'check error'
grep -q '^missing.sugya: Cannot open' err || die 'check missing'
rejects 'קשיא' run bad.sugya
rejects 'Cannot open' run missing.sugya

rejects 'needs a value' build 'a b.sugya' -o
rejects 'does not apply' run 'a b.sugya' -o x
rejects 'does not apply' new x.sugya -O
rejects 'Unknown option' run 'a b.sugya' --fast
rejects 'Expected one file' run 'a b.sugya' bad.sugya
rejects 'Expected a .sugya file' run

# A failing program passes on its status, and its input is not touched.
echo 'תא שמע(1 / בעי())' > divide.sugya
same 1 sh -c 'echo 1 | "$1" run divide.sugya' sh "$home/sugya"
status=0
echo 0 | sugya run divide.sugya > out 2> err || status=$?
[ $status = 1 ] || die "program status $status"

# Links on the PATH, absolute and relative.
mkdir bin
ln -s "$home/sugya" bin/absolute
ln -s absolute bin/relative
same 'שלום עולם' bin/relative run 'a b.sugya'
echo "Passed launcher"
