#!/bin/sh
# The package manager. The launcher runs it as: sh package.sh COMMAND ARGUMENT...
#
# The registry is a Git repository. Its file packages/NAME has a line for each
# version: VERSION URL COMMIT. A project lists what it needs in sugya.package. Of the
# versions that are asked for, the highest is used. sugya.lock records the commits.
set -eu
registry=${SUGYA_REGISTRY:-https://github.com/yoirchalks/sugya-registry.git}
home=$(CDPATH= cd "$(dirname "$0")" && pwd -P)
tab=$(printf '\t')
# Set when running inside a Git hook, and would point Git at the wrong repository.
unset GIT_DIR GIT_WORK_TREE GIT_INDEX_FILE GIT_PREFIX
unset GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_COMMITTER_NAME GIT_COMMITTER_EMAIL
export GIT_TERMINAL_PROMPT=0

fail() { echo "$*" >&2; exit 1; }
misuse() { echo "$*" >&2; echo "Try: sugya help" >&2; exit 1; }
# Never run hooks or create links on behalf of downloaded files.
fetching() { git -c core.hooksPath=/dev/null -c core.symlinks=false -c core.autocrlf=false -c advice.detachedHead=false "$@"; }

# Names become folders, so they must not lead outside.
check_name() {
    case $1 in
        ''|[.@-]*|*[/\\:\*\?\"\<\>\|\#%\&]*|*[[:space:][:cntrl:]]*) fail "Invalid package name: $1";;
    esac
}
is_version() { printf '%s\n' "$1" | LC_ALL=C grep -Eqx '(0|[1-9][0-9]{0,8})(\.(0|[1-9][0-9]{0,8})){2}'; }
is_path() { case $1 in .|..|/*|./*|../*) ;; *) return 1;; esac; }
# The highest of the versions on stdin, or nothing
highest() { sort -t. -k1,1n -k2,2n -k3,3n | tail -n 1; }

# Print the value of a line of a manifest: field package|version MANIFEST
field() { tr -d '\r' < "$2" | awk -v key="$1" '$1==key { print $2; exit }'; }
# Print NAME, VERSION or absolute path, and who asks: requirements FOLDER MANIFEST WHO
requirements() {
    [ -f "$2" ] || return 0
    tr -d '\r' < "$2" | while read -r word name value rest || [ -n "$word" ]; do
        case $word in
            ''|'#'*|package|version|uses|allow) continue;;
            require) ;;
            *) fail "Unknown word in the sugya.package of $3: $word";;
        esac
        check_name "$name"
        [ -z "$rest" ] || fail "Too many words after $name in the sugya.package of $3"
        if is_path "$value"; then
            value=$(CDPATH= cd "$1" && CDPATH= cd "$value" 2>/dev/null && pwd -P) ||
                fail "The folder of $name does not exist"
        else
            is_version "$value" || fail "$name needs a version such as 1.0.0 in the sugya.package of $3"
        fi
        printf '%s\t%s\t%s\n' "$name" "$value" "$3"
    done
}

# Download the registry, once for each command.
load_registry() {
    [ ! -d "$dir/registry" ] || return 0
    fetching clone -q --depth 1 -- "$registry" "$dir/registry" 2> "$dir/error" ||
        { cat "$dir/error" >&2; fail "Cannot read the registry: $registry"; }
}
versions() { [ ! -f "$dir/registry/packages/$1" ] || awk 'NF==3 { print $1 }' "$dir/registry/packages/$1"; }
latest() {
    found=$(versions "$1" | highest)
    [ -n "$found" ] || fail "The registry has no package $1"
    is_version "$found" || fail "The registry has a wrong version of $1"
}

# Set url and commit of a version, from the lock file or the registry.
find_source() {
    entry=''
    [ ! -f "$root/sugya.lock" ] ||
        entry=$(awk -v n="$1" -v v="$2" '$1==n && $2==v { print $3, $4; exit }' "$root/sugya.lock")
    if [ -z "$entry" ]; then
        load_registry
        [ ! -f "$dir/registry/packages/$1" ] ||
            entry=$(awk -v v="$2" '$1==v && NF==3 { print $2, $3; exit }' "$dir/registry/packages/$1")
        [ -n "$entry" ] || fail "The registry has no $1 $2"
    fi
    url=${entry% *}
    commit=${entry##* }
    # Only a registry on this computer, as in the tests, may name local repositories.
    case $registry in file://*|/*) ;; *)
        case $url in https://*) ;; *) fail "$1 $2 does not have an https address: $url";; esac;;
    esac
    printf '%s\n' "$commit" | LC_ALL=C grep -Eqx '[0-9a-f]{40}' || fail "$1 $2 does not have a full commit: $commit"
}
# Download a commit, and check that it is the package it should be. Sets folder.
download() {
    folder=$root/sugya_packages/$1
    if [ ! -L "$folder" ] && [ -f "$folder/.sugya-commit" ] && [ "$(cat "$folder/.sugya-commit")" = "$commit" ]; then return; fi
    folder=$dir/stage/$commit
    [ ! -d "$folder" ] || return 0
    mkdir -p "$folder"
    git -C "$folder" init -q
    # The registry keeps a copy of each version, as the tag NAME/VERSION, so that it stays
    # when its author removes it. Versions without one come from the author. The commit
    # names its content, so a copy that is another commit is not used.
    if fetching -C "$folder" fetch -q --depth 1 -- "$registry" "+refs/tags/$1/$2:refs/tags/copy" 2>/dev/null &&
        [ "$(git -C "$folder" rev-parse -q --verify 'refs/tags/copy^{commit}')" = "$commit" ]; then :
    else
        # Some servers give only branches and tags.
        {
            fetching -C "$folder" fetch -q --depth 1 -- "$url" "$commit" 2>/dev/null ||
            fetching -C "$folder" fetch -q -- "$url" '+refs/heads/*:refs/remotes/all/*' '+refs/tags/*:refs/tags/*'
        } || fail "Cannot download $1 $2 from $url. Is the commit pushed, and the repository public?"
    fi
    fetching -C "$folder" checkout -q --detach "$commit" -- || fail "Cannot download $1 $2 from $url. Is the commit pushed, and the repository public?"
    rm -rf "$folder/.git" "$folder/.sugya-commit"
    [ -f "$folder/main.sugya" ] && [ -f "$folder/sugya.package" ] ||
        fail "$1 $2 has no main.sugya or sugya.package"
    [ "$(field package "$folder/sugya.package") $(field version "$folder/sugya.package")" = "$1 $2" ] ||
        fail "The commit that the registry has for $1 $2 is of another package or version"
    printf '%s\n' "$commit" > "$folder/.sugya-commit"
}

# Read what a manifest needs, directly or not, into the file chosen.
resolve() {
    : > "$dir/seen"; : > "$dir/chosen"
    requirements "$root" "$1" "this project" > "$dir/queue"
    twice=$(cut -f 1 "$dir/queue" | sort | uniq -d)
    [ -z "$twice" ] || fail "Required twice in sugya.package: $twice"
    # The loop adds to the file that it reads.
    while IFS=$tab read -r name value by <&3; do
        # A local folder replaces every version.
        other=$(awk -F "$tab" -v n="$name" '$1==n && $2 ~ /^\// { print $2; exit }' "$dir/seen")
        if is_path "$value"; then
            [ "$other" != "$value" ] || continue
            [ -z "$other" ] || fail "$name is required from two folders: $other and $value"
            [ -f "$value/main.sugya" ] || fail "$name has no main.sugya: $value"
            folder=$value url=- commit=-
        else
            [ -z "$other" ] || continue
            other=$(awk -F "$tab" -v n="$name" -v v="$value" '$1==n && $2==v { print 1; exit }' "$dir/seen")
            [ -z "$other" ] || continue
            other=$(awk -F "$tab" -v n="$name" -v m="${value%%.*}" '$1==n { split($2,p,"."); if(p[1]!=m) { print $2 " for " $6; exit } }' "$dir/seen")
            [ -z "$other" ] || fail "$name is required as $other, and as $value for $by. These versions do not fit together."
            find_source "$name" "$value"
            download "$name" "$value"
        fi
        printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$name" "$value" "$url" "$commit" "$folder" "$by" >> "$dir/seen"
        requirements "$folder" "$folder/sugya.package" "$name" >> "$dir/queue"
    done 3< "$dir/queue"
    # Keep the version chosen for each name, and only what those still need.
    requirements "$root" "$1" "this project" > "$dir/queue"
    while IFS=$tab read -r name value by <&3; do
        [ -z "$(awk -F "$tab" -v n="$name" '$1==n { print 1; exit }' "$dir/chosen")" ] || continue
        value=$(awk -F "$tab" -v n="$name" '$1==n && $2 ~ /^\// { print $2; exit }' "$dir/seen")
        [ -n "$value" ] || value=$(awk -F "$tab" -v n="$name" '$1==n { print $2 }' "$dir/seen" | highest)
        awk -F "$tab" -v n="$name" -v v="$value" '$1==n && $2==v { print; exit }' "$dir/seen" >> "$dir/chosen"
        folder=$(awk -F "$tab" -v n="$name" '$1==n { print $5; exit }' "$dir/chosen")
        requirements "$folder" "$folder/sugya.package" "$name" >> "$dir/queue"
    done 3< "$dir/queue"
}

ours() { [ -L "$1" ] || [ -f "$1/.sugya-commit" ]; }
# Put the chosen packages in place. Nothing in the project changes before this.
install_chosen() {
    packages=$root/sugya_packages
    while IFS=$tab read -r name value url commit folder by <&3; do
        [ ! -e "$packages/$name" ] || ours "$packages/$name" ||
            fail "Not installed by sugya, so it is not replaced: $packages/$name"
    done 3< "$dir/chosen"
    if [ -s "$dir/chosen" ]; then
        mkdir -p "$packages"
        echo '*' > "$packages/.gitignore"
    fi
    while IFS=$tab read -r name value url commit folder by <&3; do
        to=$packages/$name
        if is_path "$value"; then
            [ ! -L "$to" ] || [ "$(readlink "$to")" != "$value" ] || continue
            rm -rf "$to"
            ln -s "$value" "$to"
        else
            [ "$folder" != "$to" ] || continue
            rm -rf "$to"
            mv "$folder" "$to"
        fi
        echo "Installed $name $value"
    done 3< "$dir/chosen"
    for old in "$packages"/*; do
        ours "$old" || continue
        name=${old##*/}
        [ -z "$(awk -F "$tab" -v n="$name" '$1==n { print 1; exit }' "$dir/chosen")" ] || continue
        rm -rf "$old"
        echo "Removed $name"
    done
    awk -F "$tab" '$3!="-" { print $1, $2, $3, $4 }' "$dir/chosen" | LC_ALL=C sort > "$dir/lock"
    if [ -s "$dir/lock" ]; then
        { echo "# Written by sugya. Keep it in version control."; cat "$dir/lock"; } > "$root/sugya.lock"
    else rm -f "$root/sugya.lock"; fi
}
# Set the requirement of a package in the new manifest: require NAME [VALUE]
require() {
    awk -v n="$1" -v v="${2:-}" '
        $1=="require" && $2==n { if(v!="" && !done) print "require", n, v; done=1; next }
        { print }
        END { if(v!="" && !done) print "require", n, v }' "$dir/manifest" > "$dir/edited"
    mv "$dir/edited" "$dir/manifest"
}
# Replace the allow lines of the new manifest by what the chosen packages use. What was
# not allowed before needs --allow.
permissions() {
    : > "$dir/allow"; : > "$dir/asked"
    while IFS=$tab read -r name value url commit folder by <&3; do
        [ -f "$folder/sugya.package" ] || continue
        uses=$(tr -d '\r' < "$folder/sugya.package" | awk '$1=="uses" { for(i=2;i<=NF;i++) if(!seen[$i]++) printf " %s", $i }')
        [ -n "$uses" ] || continue
        # shellcheck disable=SC2086 # one word for each permission
        for use in $uses; do
            case $use in
                files) about='read, write and delete your files';;
                network) about='send and receive anything over the internet';;
                world) about='read environment variables, arguments and input, and end the program';;
                *) fail "$name uses something unknown: $use";;
            esac
            [ -n "$(awk -v n="$name" -v u="$use" '$1=="allow" && $2==n { for(i=3;i<=NF;i++) if($i==u) print 1 }' "$dir/manifest")" ] ||
                echo "  $name: $use ($about)" >> "$dir/asked"
        done
        echo "allow $name$uses" >> "$dir/allow"
    done 3< "$dir/chosen"
    if [ -s "$dir/asked" ] && [ -z "$allow" ]; then
        { echo "These packages ask for permission to:"; cat "$dir/asked"; } >&2
        fail "Nothing was changed. If you trust them, use the same command with --allow."
    fi
    { awk '$1!="allow"' "$dir/manifest"; cat "$dir/allow"; } > "$dir/edited"
    mv "$dir/edited" "$dir/manifest"
}
apply_manifest() {
    resolve "$dir/manifest"
    permissions
    install_chosen
    cmp -s "$dir/manifest" "$root/sugya.package" || cat "$dir/manifest" > "$root/sugya.package"
}

# Check a version that the downloaded registry lists, in a project of its own, just as
# others will get it. It may use only what it declares.
check_package() {
    echo "Checking $1 $2" >&2
    (
        root=$dir/check-$1-$2 allow=1
        mkdir "$root"
        printf 'require %s %s\n' "$1" "$2" > "$dir/manifest"
        apply_manifest > /dev/null
        cd "$root/sugya_packages/$1"
        # Not every system tells README.md from readme.md, so compare the listed name.
        [ -n "$(find . -maxdepth 1 -type f -name README.md)" ] ||
            fail "$1 has no README.md, which explains to people how to use it"
        grep -qF "\"@$1" README.md ||
            fail "The README.md of $1 needs an example that imports it: אייתי \"@$1\""
        find . -type f -name '*.sugya' > "$dir/files"
        # These make text look different from what the compiler reads.
        hidden=$(printf '\342\200[\213-\215\252-\256]|\342\201[\246-\251]')
        while IFS= read -r file <&3; do
            ! LC_ALL=C grep -Enq "$hidden" "$file" || fail "$1 has invisible characters that can hide code: $file"
            "$home/sugya" check "$file" > /dev/null </dev/null ||
                fail "$1 $2 does not compile. To use files, the network or the world, its sugya.package needs a line: uses files network world"
        done 3< "$dir/files"
        [ -f test.sugya ] || fail "$1 has no test.sugya, a program that tests the package"
        "$home/sugya" build test.sugya -o "$dir/test" -f > /dev/null
        status=0
        (ulimit -t 10; exec "$dir/test") > "$dir/output" 2>&1 < /dev/null || status=$?
        [ "$status" = 0 ] || { tail -n 20 "$dir/output" >&2; fail "test.sugya of $1 $2 failed with status $status. It may use 10 seconds of processor time."; }
    )
}

command=$1; shift
allow=''
left=$#
while [ "$left" -gt 0 ]; do
    arg=$1; shift; left=$((left-1))
    case $arg in
        -h|--help) exec "$home/sugya" help;;
        --allow)
            case $command in add|remove|install|update) allow=1;; *) misuse "$arg does not apply to $command";; esac;;
        -*) misuse "Unknown option: $arg";;
        *) set -- "$@" "$arg";;
    esac
done
case $command in
    add|remove) [ "$#" -gt 0 ] || misuse "Expected a package";;
    init|search|verify) [ "$#" -le 1 ] || misuse "Too many arguments";;
    versions) [ "$#" -eq 1 ] || misuse "Expected one package";;
    bump) case $#:${1:-} in 1:major|1:minor|1:bug) ;; *) misuse "Expected major, minor or bug";; esac;;
    install|publish|archive) [ "$#" -eq 0 ] || misuse "$command takes no arguments";;
esac
command -v git >/dev/null 2>&1 || fail "Packages need git"
dir=$(mktemp -d "${TMPDIR:-/tmp}/sugya.XXXXXXXX")
trap 'rm -rf "$dir"' EXIT

if [ "$command" = init ]; then
    [ ! -e sugya.package ] || fail "File already exists: $PWD/sugya.package"
    name=${1:-$(basename "$PWD")}
    check_name "$name"
    printf 'package %s\nversion 0.1.0\n' "$name" > sugya.package
    echo "$PWD/sugya.package"
    exit
fi
if [ "$command" = search ]; then
    load_registry
    for file in "$dir/registry/packages"/*; do
        name=${file##*/}
        case $name in *"${1:-}"*) ;; *) continue;; esac
        found=$(versions "$name" | highest)
        [ -z "$found" ] || echo "$name $found"
    done | LC_ALL=C sort
    exit
fi

if [ "$command" = versions ]; then
    check_name "$1"
    load_registry
    latest "$1"
    versions "$1" | sort -t. -k1,1n -k2,2n -k3,3n
    exit
fi

# For a pull request to the registry: check what it adds since another commit. It runs
# in the checkout of the registry, whoever wrote the lines and however.
if [ "$command" = verify ]; then
    base=$(git merge-base "${1:-origin/main}" HEAD) || fail "Cannot compare with ${1:-origin/main}"
    git -c core.quotePath=false diff --no-renames --name-only "$base" HEAD > "$dir/changed"
    if ! grep -q '^"\{0,1\}packages/' "$dir/changed"; then echo "No packages changed"; exit; fi
    fetching clone -q -- "file://$(git rev-parse --show-toplevel)" "$dir/registry"
    while IFS= read -r path <&3; do
        case $path in packages/*) ;; *) fail "Change packages and other files separately: $path";; esac
        name=${path#packages/}
        check_name "$name"
        case $(git ls-tree HEAD -- ":/$path") in '100644 '*) ;; *) fail "$path was removed, or is not a plain file";; esac
        git show "HEAD:$path" > "$dir/new"
        git show "$base:$path" > "$dir/old" 2>/dev/null || : > "$dir/old"
        size=$(($(wc -c < "$dir/old")))
        [ "$size" = 0 ] || head -c "$size" "$dir/new" | cmp -s - "$dir/old" || fail "$path: published lines cannot change"
        tail -c "+$((size+1))" "$dir/new" > "$dir/lines"
        [ -z "$(tail -c 1 "$dir/new")" ] || fail "$path must end with a new line"
        owner=$(awk '{ print $2; exit }' "$dir/new")
        while read -r version url commit rest <&4; do
            is_version "$version" && [ -n "$commit" ] && [ -z "$rest" ] || fail "$path has a line that is not VERSION URL COMMIT"
            [ "$url" = "$owner" ] || fail "The name $name belongs to $owner"
            [ "$(versions "$name" | grep -cxF "$version")" = 1 ] || fail "$name $version is listed twice"
            check_package "$name" "$version"
        done 4< "$dir/lines"
    done 3< "$dir/changed"
    echo "Every new version passed"
    exit
fi

# For maintainers of the registry, in a checkout of it: keep a copy of every listed
# version that has none, as the tag NAME/VERSION. Run it after merging a pull request.
if [ "$command" = archive ]; then
    top=$(git rev-parse --show-toplevel 2>/dev/null) && [ -d "$top/packages" ] ||
        fail "Run this in a checkout of the registry"
    cd "$top"
    git ls-remote -q --tags origin > "$dir/tags" 2> "$dir/error" || { cat "$dir/error" >&2; fail "Cannot read the tags of origin"; }
    : > "$dir/new"
    # A version that cannot be kept does not hold up the others.
    missed=''
    skip() { echo "$*" >&2; missed=1; }
    for file in packages/*; do
        [ -f "$file" ] || continue
        name=${file#packages/}
        check_name "$name"
        while read -r version url commit rest <&3; do
            [ -n "$commit" ] && [ -z "$rest" ] || continue
            is_version "$version" || { skip "$file has a wrong version: $version"; continue; }
            printf '%s\n' "$commit" | LC_ALL=C grep -Eqx '[0-9a-f]{40}' || { skip "$name $version does not have a full commit: $commit"; continue; }
            tag=refs/tags/$name/$version
            kept=$(awk -v t="$tag" '$2==t { print $1; exit }' "$dir/tags")
            if [ -n "$kept" ]; then
                [ "$kept" = "$commit" ] || skip "The copy of $name $version is $kept, and not $commit"
                continue
            fi
            case $registry in file://*|/*) ;; *)
                case $url in https://*) ;; *) skip "$name $version does not have an https address: $url"; continue;; esac;;
            esac
            # Some servers give only branches and tags.
            found=0
            {
                fetching fetch -q -- "$url" "$commit" 2>/dev/null ||
                fetching fetch -q -- "$url" '+refs/heads/*:refs/archive/heads/*' '+refs/tags/*:refs/archive/tags/*'
            } && git cat-file -e "$commit^{commit}" 2>/dev/null || found=1
            git for-each-ref --format='%(refname)' refs/archive | while read -r ref; do git update-ref -d "$ref"; done
            [ "$found" = 0 ] || { skip "Cannot download $name $version from $url"; continue; }
            git show "$commit:sugya.package" 2>/dev/null | tr -d '\r' > "$dir/manifest"
            [ "$(field package "$dir/manifest") $(field version "$dir/manifest")" = "$name $version" ] ||
                { skip "The commit that the registry has for $name $version is of another package or version"; continue; }
            git tag -f "$name/$version" "$commit" > /dev/null
            echo "$tag" >> "$dir/new"
        done 3< "$file"
    done
    if [ -s "$dir/new" ]; then
        # shellcheck disable=SC2046 # one argument for each tag
        git push -q origin $(cat "$dir/new") || fail "Cannot push the copies to origin"
        sed 's|^refs/tags/\(.*\)/\(.*\)$|Kept a copy of \1 \2|' "$dir/new"
    elif [ -z "$missed" ]; then
        echo "Every version has a copy"
    fi
    [ -z "$missed" ] || fail "Some versions have no copy"
    exit
fi

# The project is the closest folder above that has a manifest.
root=$(pwd -P)
while [ ! -f "$root/sugya.package" ] && [ "$root" != / ]; do root=$(dirname "$root"); done
if [ ! -f "$root/sugya.package" ]; then
    [ "$command" = add ] || fail "There is no sugya.package here. Create one with: sugya init"
    root=$(pwd -P)
    : > "$dir/manifest"
else tr -d '\r' < "$root/sugya.package" > "$dir/manifest"; fi

case $command in
    install) apply_manifest;;
    bump)
        old=$(field version "$dir/manifest")
        is_version "$old" || fail "sugya.package needs a version such as 1.0.0"
        new=$(echo "$old" | awk -F . -v part="$1" '{
            if(part=="major") print $1+1 ".0.0"
            else if(part=="minor") print $1 "." $2+1 ".0"
            else print $1 "." $2 "." $3+1 }')
        is_version "$new" || fail "The version cannot go beyond $old"
        awk -v new="$new" '$1=="version" && !done { print "version", new; done=1; next } { print }' "$dir/manifest" > "$root/sugya.package"
        echo "$old -> $new";;
    add)
        for arg; do
            if is_path "$arg"; then
                case $arg in *[[:space:]]*) fail "The path of a package cannot contain spaces: $arg";; esac
                [ -f "$arg/sugya.package" ] || fail "There is no sugya.package in $arg"
                name=$(field package "$arg/sugya.package")
                check_name "$name"
                # The manifest is read from the root of the project.
                here=$(pwd -P)
                case $arg in /*) ;; *) [ "$here" = "$root" ] || arg=./${here#"$root"/}/$arg;; esac
                case $arg in *[[:space:]]*) fail "The path of a package cannot contain spaces: $arg";; esac
                found=$arg
            else
                name=${arg%%@*}
                check_name "$name"
                case $arg in
                    *@*) found=${arg#*@}; is_version "$found" || fail "Expected a version such as 1.0.0: $found";;
                    *) load_registry; latest "$name";;
                esac
            fi
            require "$name" "$found"
        done
        apply_manifest
        for arg; do
            is_path "$arg" && name=$(field package "$arg/sugya.package") || name=${arg%%@*}
            echo "Import it with: אייתי \"@$name\""
            [ ! -f "$root/sugya_packages/$name/README.md" ] || echo "How to use it: $root/sugya_packages/$name/README.md"
        done;;
    remove)
        for name; do
            [ -n "$(awk -v n="$name" '$1=="require" && $2==n' "$dir/manifest")" ] ||
                fail "sugya.package does not require $name"
            require "$name"
        done
        apply_manifest;;
    update)
        requirements "$root" "$dir/manifest" "this project" > "$dir/direct"
        for name; do
            [ -n "$(awk -F "$tab" -v n="$name" '$1==n' "$dir/direct")" ] || fail "sugya.package does not require $name"
        done
        load_registry
        while IFS=$tab read -r name value by <&3; do
            ! is_path "$value" || continue
            if [ "$#" -gt 0 ]; then
                wanted=''
                for arg; do [ "$arg" != "$name" ] || wanted=1; done
                [ -n "$wanted" ] || continue
            fi
            # Another first number may break the project, so it takes sugya add.
            found=$({ echo "$value"; versions "$name" | awk -F . -v m="${value%%.*}" '$1==m'; } | highest)
            [ "$found" = "$value" ] || { echo "$name $value -> $found"; require "$name" "$found"; }
            latest "$name"
            [ "${found%%.*}" = "${value%%.*}" ] || echo "$name $found exists. To use it: sugya add $name@$found"
        done 3< "$dir/direct"
        apply_manifest;;
    publish)
        name=$(field package "$dir/manifest")
        version=$(field version "$dir/manifest")
        check_name "$name"
        is_version "$version" || fail "sugya.package needs a version such as 1.0.0"
        [ "$(git -C "$root" rev-parse --show-toplevel 2>/dev/null)" = "$root" ] ||
            fail "A package must be a Git repository of its own: $root"
        [ -z "$(git -C "$root" status --porcelain)" ] || fail "Commit your changes first"
        commit=$(git -C "$root" rev-parse HEAD)
        url=$(git -C "$root" remote get-url origin 2>/dev/null) || fail "The repository has no remote named origin"
        # Everyone must be able to download it, so without the keys of the author.
        case $url in
            git@*:*) url=${url#git@}; url=https://${url%%:*}/${url#*:};;
            ssh://git@*) url=https://${url#ssh://git@};;
        esac
        case $url in *://*@*) fail "The address of origin contains a user name or password. Remove it first.";; esac
        case $url in *[[:space:]]*) fail "The address of origin contains a space";; esac
        load_registry
        requirements "$root" "$dir/manifest" "$name" > "$dir/direct"
        while IFS=$tab read -r needed value by <&3; do
            ! is_path "$value" || fail "$needed is a local folder. Publish it, and then use: sugya add $needed"
            versions "$needed" | grep -qxF "$value" || fail "The registry has no $needed $value"
        done 3< "$dir/direct"
        entries=$dir/registry/packages/$name
        if [ -f "$entries" ]; then
            ! versions "$name" | grep -qxF "$version" || fail "$name $version is already published. Change the version in sugya.package."
            owner=$(awk 'NF==3 { print $2 }' "$entries" | tail -n 1)
            [ "$owner" = "$url" ] || fail "The name $name belongs to $owner"
        fi
        mkdir -p "$dir/registry/packages"
        entry="$version $url $commit"
        echo "$entry" >> "$entries"
        check_package "$name" "$version"
        git -C "$dir/registry" add packages
        # The registry is public. The author of the published commit is already known to
        # everyone, but the address that Git is set to use elsewhere may be private.
        person=$(git -C "$root" log -1 --format=%an) address=$(git -C "$root" log -1 --format=%ae)
        git -C "$dir/registry" -c user.name="$person" -c user.email="$address" -c user.useConfigOnly=true \
            commit -q -m "Add $name $version"
        # The registry keeps a copy of the code, which stays if the repository goes away.
        fetching -C "$dir/registry" fetch -q -- "$root" HEAD
        git -C "$dir/registry" tag "$name/$version" "$commit"
        if fetching -C "$dir/registry" push -q --atomic origin HEAD "refs/tags/$name/$version" 2> "$dir/error"; then
            echo "Published $name $version"
        else
            cat "$dir/error" >&2
            page=${registry%.git}
            branch=$(git -C "$dir/registry" symbolic-ref --short HEAD)
            { echo; echo "The registry accepts this only as a pull request. The line for packages/$name:"
              echo "  $entry"
              case $page in https://github.com/*)
                  if [ -n "$(git -C "$dir/registry" ls-tree HEAD~1 "packages/$name" 2>/dev/null)" ]; then
                      echo "Add it here: $page/edit/$branch/packages/$name"
                  else
                      echo "Open: $page/new/$branch?filename=packages/$name&value=$(printf '%s' "$entry" | sed 's/ /%20/g')%0A"
                  fi;;
              esac
              echo "After it is merged, the registry keeps a copy of the code when a maintainer runs: sugya archive"; } >&2
            exit 1
        fi;;
esac
