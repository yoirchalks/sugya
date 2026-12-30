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
same "sugya 0.8.0" sugya --version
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

# Packages, from a registry in a local folder.
export GIT_CONFIG_GLOBAL="$d/gitconfig" GIT_CONFIG_NOSYSTEM=1 SUGYA_REGISTRY="file://$d/registry.git"
git config --global user.name Test
git config --global user.email test@example.com
git config --global init.defaultBranch main
# rejects writes these where it runs.
printf '/out\n/err\n' > ignored
git config --global core.excludesFile "$d/ignored"
git init -q --bare registry.git
git init -q seed
git -C seed commit -q --allow-empty -m Start
git -C seed push -q "$d/registry.git" HEAD:main
# package NAME: a repository with a remote
package() {
    git init -q --bare "$1.git"
    git init -q "$1"
    git -C "$1" remote add origin "file://$d/$1.git"
}
# release NAME VERSION [REQUIREMENT...]: commit, push and publish
release() {
    name=$1 number=$2; shift 2
    { echo "package $name"; echo "version $number"; for need; do echo "require $need"; done; } > "$name/sugya.package"
    git -C "$name" add -A
    git -C "$name" commit -q -m "$number"
    git -C "$name" push -q origin HEAD
    (cd "$name" && same "Published $name $number" sugya publish)
}
package מילים
printf 'מהלך מילתא ברכה()\n    הדר "אחד"\nהדרן\n' > מילים/main.sugya
release מילים 1.0.0
printf 'מהלך מילתא ברכה()\n    הדר "שנים"\nהדרן\n' > מילים/main.sugya
release מילים 1.10.0
printf 'מהלך מילתא ברכה()\n    הדר "שלוש"\nהדרן\n' > מילים/main.sugya
release מילים 2.0.0
package greet
printf 'אייתי "@מילים"\nאייתי "more/twice.sugya"\n' > greet/main.sugya
mkdir greet/more
printf 'לשנא דארמית\nאייתי "@מילים"\nמהלך מילתא פעמיים()\n    הדר ברכה() צרף ברכה()\nהדרן\n' > greet/more/twice.sugya
release greet 0.1.0 'מילים 1.10.0'
same 'greet 0.1.0
מילים 2.0.0' sugya search
same 'greet 0.1.0' sugya search gre

mkdir -p 'my app/src'
cd 'my app'
rejects 'no sugya.package' install
same "$PWD/sugya.package" sugya init app
rejects 'already exists' init
sugya add מילים@1.0.0 > out
grep -q '^Installed מילים 1.0.0$' out || die 'add'
printf 'אייתי "@מילים"\nתא שמע(ברכה())\n' > src/main.sugya
same אחד sugya run src/main.sugya
# The highest version that is asked for wins, and the folder below finds the project.
(cd src && sugya add greet > /dev/null)
same 'package app
version 0.1.0
require מילים 1.0.0
require greet 0.1.0' cat sugya.package
printf 'אייתי "@greet"\nאייתי "@greet/more/twice.sugya"\nתא שמע(פעמיים())\n' > src/main.sugya
same שניםשנים sugya run src/main.sugya
grep -q '^מילים 1.10.0 file://.* [0-9a-f]\{40\}$' sugya.lock || die lock
same '' sugya install
# Another first number does not fit, and a failure changes nothing.
cp sugya.package before; cp sugya.lock lock
rejects 'do not fit together' add מילים@2.0.0
rejects 'no package' add missing
rejects 'no מילים 1.5.0' add מילים@1.5.0
rejects 'Expected a version' add מילים@new
rejects 'Invalid package name' add a/../b@1.0.0
rejects 'Invalid package name' add .hidden
rejects 'Unknown option' add --fast
rejects 'does not require' remove missing
cmp before sugya.package; cmp lock sugya.lock
same שניםשנים sugya run src/main.sugya
sugya update מילים > out
grep -q '^מילים 1.0.0 -> 1.10.0$' out || die update
grep -q '^מילים 2.0.0 exists' out || die 'update notice'
# The lock is enough to install again, without the registry.
rm -rf sugya_packages
rejects 'להתקנה: sugya install' run src/main.sugya
SUGYA_REGISTRY="file://$d/none" "$home/sugya" install > /dev/null
same שניםשנים sugya run src/main.sugya
# Files that sugya did not install are kept.
rm -rf sugya_packages/greet; mkdir sugya_packages/greet; echo mine > sugya_packages/greet/x
rejects 'not replaced' install
same mine cat sugya_packages/greet/x
rm -rf sugya_packages/greet
sugya remove greet > /dev/null
same 'Removed מילים' sugya remove מילים
[ ! -e sugya.lock ] || die 'empty lock'
# A local folder is used in place, and replaces the versions that others ask for.
mkdir -p ../local
printf 'package מילים\nversion 9.0.0\n' > ../local/sugya.package
printf 'מהלך מילתא ברכה()\n    הדר "כאן"\nהדרן\n' > ../local/main.sugya
sugya add greet > /dev/null
(cd src && sugya add ../../local > /dev/null)
same כאןכאן sugya run src/main.sugya
printf 'מהלך מילתא ברכה()\n    הדר "שם"\nהדרן\n' > ../local/main.sugya
same שםשם sugya run src/main.sugya
sugya remove מילים greet > /dev/null
[ -f ../local/main.sugya ] || die 'removed a local package'
printf 'require ../x 1.0.0\n' > sugya.package
rejects 'Invalid package name' install
printf 'requires x 1.0.0\n' > sugya.package
rejects 'Unknown word' install
cd ..

cd מילים
rejects 'already published' publish
echo > dirty
rejects 'Commit your changes' publish
rm dirty
printf 'package מילים\nversion 2.1.0\n' > sugya.package
git commit -q -a -m 2.1.0
rejects 'last commit pushed' publish
echo 'מהלך' > main.sugya
git commit -q -a -m Broken
git push -q origin HEAD
rejects 'קשיא' publish
git remote set-url origin "file://$d/greet.git"
rejects 'belongs to' publish
git remote set-url origin https://me:secret@example.com/x.git
rejects 'user name or password' publish
cd ..
# Without permission to write, the line to propose is shown.
printf '#!/bin/sh\nexit 1\n' > registry.git/hooks/pre-receive
chmod +x registry.git/hooks/pre-receive
cd greet
printf 'package greet\nversion 0.2.0\nrequire מילים 1.10.0\n' > sugya.package
git commit -q -a -m 0.2.0
git push -q origin HEAD
rejects '^  0.2.0 file://.*greet.git [0-9a-f]\{40\}$' publish
cd ..
# A registry that points at another package is not believed.
rm registry.git/hooks/pre-receive
echo "1.0.0 file://$d/greet.git $(git -C greet rev-parse HEAD)" > entry
git clone -q registry.git edit
cp entry edit/packages/false
git -C edit add -A; git -C edit commit -q -m False; git -C edit push -q origin HEAD
mkdir last; cd last
rejects 'of another package' add false
[ ! -e sugya.package ] || die 'add failed but wrote sugya.package'
cd ..
echo "Passed launcher"
