#!/usr/bin/env bash
# SPDX-License-Identifier: Apache-2.0
#
# Tag the `zephyr` branch commit that carries a release of the main repository.
#
#   Scripts/tag_zephyr_release.sh vX.Y.Z [--dry-run]
#
# Run from a clone of the main repository with full history, with vX.Y.Z checked out. The
# release tag vX.Y.Z is on a main-repository commit; west users need a tag on the matching
# commit of the `zephyr` branch instead. This script creates it as zephyr-vX.Y.Z.
#
# - The versions in feplib.h, CMakeLists.txt and library.json must match the tag
#   (Scripts/check_version.py).
# - The tagged commit must be on a branch that publishes the zephyr branch (RELEASE_BRANCHES).
# - The zephyr commit is the newest one whose Source-Commit: trailer is the tagged commit or an
#   ancestor of it with no change to the module's sources in between
#   (export_zephyr_module.py --sources), so its content is the module at the release.
#   When the branch run that publishes it is still going, the script waits for it.
# - zephyr-vX.Y.Z is never moved: when it exists on another commit, the script fails.
#
# --dry-run finds the commit and prints it without tagging.

set -euo pipefail

tag=${1:?usage: $0 vX.Y.Z [--dry-run]}
dry_run=${2:-}
branch=zephyr
remote=origin
# Keep in step with the zephyr-branch job's if: in .github/workflows/feplib-ci.yml.
RELEASE_BRANCHES="master feature/restructure-multi-os"
WAIT_S=${WAIT_S:-1800}
POLL_S=30

here=$(dirname "$0")
py=$(command -v python3 || command -v python)

version=$("$py" "$here/check_version.py" --tag "$tag")
ztag="zephyr-$tag"
src_sha=$(git rev-parse "$tag^{commit}")

on_branch=
for b in $RELEASE_BRANCHES; do
    if git fetch --quiet "$remote" "refs/heads/$b:refs/remotes/$remote/$b" 2>/dev/null &&
       git merge-base --is-ancestor "$src_sha" "refs/remotes/$remote/$b"; then
        on_branch=$b
        break
    fi
done
if [ -z "$on_branch" ]; then
    echo "$tag ($src_sha) is on none of: $RELEASE_BRANCHES" >&2
    exit 1
fi

mapfile -t paths < <("$py" "$here/export_zephyr_module.py" --sources | tr -d "\r")

# The zephyr commit holding the module as it is at $src_sha, or nothing yet.
find_commit() {
    local z s
    git fetch --quiet "$remote" "refs/heads/$branch:refs/remotes/$remote/$branch" || return 0
    while read -r z; do
        s=$(git log -1 --format='%(trailers:key=Source-Commit,valueonly)' "$z" | head -1)
        [ -n "$s" ] || continue
        git merge-base --is-ancestor "$s" "$src_sha" 2>/dev/null || continue
        if [ -z "$(git rev-list -1 "$s..$src_sha" -- "${paths[@]}")" ]; then
            echo "$z"
        fi
        return 0  # the newest published ancestor decides: older commits are older content
    done < <(git rev-list "refs/remotes/$remote/$branch")
}

deadline=$((SECONDS + WAIT_S))
zsha=$(find_commit)
while [ -z "$zsha" ]; do
    if [ "$SECONDS" -ge "$deadline" ]; then
        echo "no $branch commit carries $tag ($src_sha) after ${WAIT_S}s: did the $on_branch run publish it?" >&2
        exit 1
    fi
    echo "waiting for the $on_branch run to publish $src_sha to $branch..."
    sleep "$POLL_S"
    zsha=$(find_commit)
done

echo "$tag = $src_sha on $on_branch (FEPLib $version)"
git --no-pager log -1 --format="$ztag -> %H%n  %s%n  %(trailers:key=Source-Commit)" "$zsha"

if git fetch --quiet "$remote" "refs/tags/$ztag:refs/tags/$ztag" 2>/dev/null; then
    if [ "$(git rev-parse "$ztag^{commit}")" = "$zsha" ]; then
        echo "$ztag already tags this commit."
        exit 0
    fi
    echo "$ztag already exists on $(git rev-parse "$ztag^{commit}"): not moved." >&2
    exit 1
fi

if [ "$dry_run" = "--dry-run" ]; then
    echo "dry run: not tagged"
    exit 0
fi

if [ -n "${GITHUB_ACTIONS:-}" ]; then
    export GIT_COMMITTER_NAME="github-actions[bot]"
    export GIT_COMMITTER_EMAIL="41898282+github-actions[bot]@users.noreply.github.com"
fi
git tag -a "$ztag" -m "FEPLib $version as a Zephyr module" \
    -m "The $branch branch at release $tag." -m "Source-Commit: $src_sha" "$zsha"
git push "$remote" "refs/tags/$ztag"
echo "pushed $ztag"
