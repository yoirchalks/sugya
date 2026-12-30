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
            ''|'#'*|package|version) continue;;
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
    # Some servers give only branches and tags.
    {
        fetching -C "$folder" fetch -q --depth 1 -- "$url" "$commit" 2>/dev/null ||
        fetching -C "$folder" fetch -q -- "$url" '+refs/heads/*:refs/remotes/all/*' '+refs/tags/*:refs/tags/*'
    } && fetching -C "$folder" checkout -q --detach "$commit" -- || fail "Cannot download $1 $2 from $url"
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
apply_manifest() {
    resolve "$dir/manifest"
    install_chosen
    cat "$dir/manifest" > "$root/sugya.package"
}

command=$1; shift
for arg; do
    case $arg in
        -h|--help) exec "$home/sugya" help;;
        -*) misuse "Unknown option: $arg";;
    esac
done
case $command in
    add|remove) [ "$#" -gt 0 ] || misuse "Expected a package";;
    init|search) [ "$#" -le 1 ] || misuse "Too many arguments";;
    install|publish) [ "$#" -eq 0 ] || misuse "$command takes no arguments";;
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

# The project is the closest folder above that has a manifest.
root=$(pwd -P)
while [ ! -f "$root/sugya.package" ] && [ "$root" != / ]; do root=$(dirname "$root"); done
if [ ! -f "$root/sugya.package" ]; then
    [ "$command" = add ] || fail "There is no sugya.package here. Create one with: sugya init"
    root=$(pwd -P)
    : > "$dir/manifest"
else tr -d '\r' < "$root/sugya.package" > "$dir/manifest"; fi

case $command in
    install) resolve "$dir/manifest"; install_chosen;;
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
        # Try the package as others will get it: downloaded, with what it needs.
        printf 'require %s %s\n' "$name" "$version" > "$dir/try"
        mkdir -p "$dir/registry/packages"
        entry="$version $url $commit"
        echo "$entry" >> "$entries"
        project=$root
        root=$dir/project
        mkdir "$root"
        (resolve "$dir/try"; install_chosen) > /dev/null || fail "Not published. Is the last commit pushed, and the repository public?"
        "$home/sugya" check "$root/sugya_packages/$name/main.sugya" > /dev/null || fail "Not published, because of this error"
        root=$project
        git -C "$dir/registry" add packages
        git -C "$dir/registry" commit -q -m "Add $name $version"
        if fetching -C "$dir/registry" push -q origin HEAD 2> "$dir/error"; then
            echo "Published $name $version"
        else
            cat "$dir/error" >&2
            page=${registry%.git}
            branch=$(git -C "$dir/registry" symbolic-ref --short HEAD)
            { echo; echo "You cannot write to the registry, so propose this line for packages/$name:"
              echo "  $entry"
              case $page in https://github.com/*)
                  if [ -n "$(git -C "$dir/registry" ls-tree HEAD~1 "packages/$name" 2>/dev/null)" ]; then
                      echo "Add it here: $page/edit/$branch/packages/$name"
                  else
                      echo "Open: $page/new/$branch?filename=packages/$name&value=$(printf '%s' "$entry" | sed 's/ /%20/g')%0A"
                  fi;;
              esac; } >&2
            exit 1
        fi;;
esac
