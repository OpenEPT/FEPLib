#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
#
# Commit an exported Zephyr module (Scripts/export_zephyr_module.py) to the `zephyr` branch.
#
#   Scripts/publish_zephyr_branch.sh <module_dir> [--dry-run]
#
# Run from a clone of the main repository whose HEAD is the commit that was exported, with
# full history (the commit message is built from the commits since the last export).
#
# - The branch only moves forward: each export is one new commit on top of the previous one,
#   so commits that users pinned in west.yml stay valid. No force push.
# - Nothing is committed when the module's content did not change.
# - Of the source commits since the last export, only those that touched the module's sources
#   count (export_zephyr_module.py --sources). A single one keeps its message (and
#   Signed-off-by) and author; several are listed in one commit. Every commit ends with a "Source-Commit: <sha>" trailer, which is
#   how the next run finds where it left off.
# - The committer is github-actions[bot] in CI, or whoever runs this locally.
#
# --dry-run builds the commit and prints it without pushing.

set -euo pipefail

module=${1:?usage: $0 <module_dir> [--dry-run]}
dry_run=${2:-}
branch=zephyr
remote=origin
module=$(cd "$module" && pwd)

src_sha=$(git rev-parse HEAD)
src_branch=${GITHUB_REF_NAME:-$(git rev-parse --abbrev-ref HEAD)}

# Tree of the module directory, built in a throw-away index: the work tree is not touched.
index=$(mktemp)
rm -f "$index"
trap 'rm -f "$index"' EXIT
GIT_INDEX_FILE=$index git --work-tree="$module" add --all --force -- "$module"
tree=$(GIT_INDEX_FILE=$index git write-tree)

parent=
if git fetch --quiet "$remote" "refs/heads/$branch:refs/remotes/$remote/$branch" 2>/dev/null; then
    parent=$(git rev-parse "refs/remotes/$remote/$branch")
    if [ "$(git rev-parse "$parent^{tree}")" = "$tree" ]; then
        echo "$branch is up to date: the module did not change."
        exit 0
    fi
fi

# Source commits since the last export that touched the module's sources.
last=
if [ -n "$parent" ]; then
    last=$(git log -1 --format='%(trailers:key=Source-Commit,valueonly)' "$parent" | head -1)
fi
if [ -n "$last" ] && git merge-base --is-ancestor "$last" "$src_sha" 2>/dev/null; then
    py=$(command -v python3 || command -v python)
    mapfile -t paths < <("$py" "$(dirname "$0")/export_zephyr_module.py" --sources | tr -d "\r")
    mapfile -t commits < <(git rev-list --reverse --no-merges "$last..$src_sha" -- "${paths[@]}")
else
    commits=()
fi

msg=$(mktemp)
if [ -z "$parent" ]; then
    {
        echo "Create the zephyr branch from $src_branch"
        echo
        echo "FEPLib as a stand-alone Zephyr module, exported by"
        echo "Scripts/export_zephyr_module.py from $src_branch."
    } > "$msg"
    author_from=$src_sha
elif [ ${#commits[@]} -eq 1 ]; then
    git log -1 --format=%B "${commits[0]}" > "$msg"
    author_from=${commits[0]}
else
    n=${#commits[@]}
    {
        if [ "$n" -gt 1 ]; then
            echo "Sync $n commits from $src_branch"
            echo
            git log --no-walk=unsorted --format='- %h %s' "${commits[@]}"
        else
            echo "Sync with $src_branch"
        fi
    } > "$msg"
    author_from=$src_sha
fi
git interpret-trailers --in-place --if-exists addIfDifferent \
    --trailer "Source-Commit: $src_sha" "$msg"

export GIT_AUTHOR_NAME GIT_AUTHOR_EMAIL GIT_AUTHOR_DATE
GIT_AUTHOR_NAME=$(git log -1 --format=%an "$author_from")
GIT_AUTHOR_EMAIL=$(git log -1 --format=%ae "$author_from")
GIT_AUTHOR_DATE=$(git log -1 --format=%aD "$author_from")
if [ -n "${GITHUB_ACTIONS:-}" ]; then
    export GIT_COMMITTER_NAME="github-actions[bot]"
    export GIT_COMMITTER_EMAIL="41898282+github-actions[bot]@users.noreply.github.com"
fi

commit=$(git commit-tree "$tree" ${parent:+-p "$parent"} -F "$msg")
rm -f "$msg"

git --no-pager log -1 --format='%H%nAuthor:    %an <%ae>%nCommitter: %cn <%ce>%n%n%B' "$commit"
if [ -n "$parent" ]; then
    git --no-pager diff --stat "$parent" "$commit"
else
    git --no-pager show --stat --format= "$commit"
fi

if [ "$dry_run" = "--dry-run" ]; then
    echo "dry run: not pushed"
    exit 0
fi
git push "$remote" "$commit:refs/heads/$branch"
echo "pushed $commit to $branch"
