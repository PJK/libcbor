#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
# SPDX-License-Identifier: MIT

# Guides my forgetful self through the release process.
# Usage: release.sh 0.42.0

set -e

function prompt() {
	echo "$1 Confirm with 'Yes'"
	read check
	if [ "$check" != "Yes" ]; then
		echo "Aborting..."
		exit 1
	fi
}
# http://stackoverflow.com/questions/59895/getting-the-source-directory-of-a-bash-script-from-within
DIR="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
if [ -n "${LIBCBOR_RELEASE_SIGNING_KEY:-}" ]; then
	if ! command -v gpg >/dev/null 2>&1; then
		echo "Error: LIBCBOR_RELEASE_SIGNING_KEY is set, but gpg was not found in PATH." >&2
		exit 1
	fi
	if ! gpg --list-secret-keys -- "$LIBCBOR_RELEASE_SIGNING_KEY" >/dev/null; then
		echo "Error: secret key '$LIBCBOR_RELEASE_SIGNING_KEY' not found in GnuPG keyring." >&2
		exit 1
	fi
fi
OUTDIR=$(mktemp -d)
TAG_NAME="v$1"
BRANCH_NAME="release-$1"


echo ">>>>> Bumping version"
cd $DIR
git checkout -b "$BRANCH_NAME"
python3 misc/update_version.py "$1"
git commit -a -m "Bump version to $1"
git log -2
prompt "Check the repository state, everything looks good?"

echo ">>>>> Checking changelog"
grep -A 10 -F "$1" CHANGELOG.md || true
prompt "Is the changelog correct and complete?"

echo ">>>>> Checking Doxyfile"
grep PROJECT_NUMBER Doxyfile
prompt "Is the Doxyfile version correct?"

echo ">>>>> Checking CMakeLists"
grep 'project(libcbor VERSION' CMakeLists.txt
prompt "Is the CMake version correct?"

echo ">>>>> Checking Bazel build"
grep -A 2 'CBOR_MAJOR_VERSION' examples/bazel/third_party/libcbor/cbor/configuration.h
prompt "Is the version correct?"

echo ">>>>> Checking docs"
grep 'version =\|release =' doc/source/conf.py
prompt "Are the versions correct?"

set -x
pushd doc
make clean
popd
# Doxygen does not create missing parent directories of OUTPUT_DIRECTORY
mkdir -p doc/build/doxygen
doxygen
cd doc
make html
cd build

cp -r html libcbor_docs_html
tar -zcf libcbor_docs.tar.gz libcbor_docs_html

cp -r doxygen/html libcbor_api_docs_html
tar -zcf libcbor_api_docs.tar.gz libcbor_api_docs_html

mv libcbor_docs.tar.gz libcbor_api_docs.tar.gz "$OUTDIR"

pushd "$OUTDIR"
cmake "$DIR" -DCMAKE_BUILD_TYPE=Release -DWITH_TESTS=ON
make
ctest
popd

echo ">>>>> Pushing version bump branch"
git push --set-upstream origin $(git rev-parse --abbrev-ref HEAD)
echo "Open and merge PR: https://github.com/PJK/libcbor/pull/new/${BRANCH_NAME}"
prompt "Did you merge the PR?"

git checkout master
git pull

prompt "Will proceed to tag the release with $TAG_NAME."
release_commit=$(git -C "$DIR" rev-parse --verify HEAD)
if [ -n "${LIBCBOR_RELEASE_SIGNING_KEY:-}" ]; then
	source_archive="$OUTDIR/libcbor-$1.tar.gz"
	git -C "$DIR" -c core.autocrlf=false -c core.eol=lf archive --format=tar.gz \
		--prefix="libcbor-$1/" --output="$source_archive" "$release_commit"
	gpg --local-user "$LIBCBOR_RELEASE_SIGNING_KEY" --armor --detach-sign \
		--output "$source_archive.asc" "$source_archive"
	git -C "$DIR" -c gpg.format=openpgp tag -s -u "$LIBCBOR_RELEASE_SIGNING_KEY" \
		-m "Release $TAG_NAME" "$TAG_NAME" "$release_commit"
else
	git -C "$DIR" tag "$TAG_NAME" "$release_commit"
fi
git push --set-upstream origin $(git rev-parse --abbrev-ref HEAD)
git push --tags

set +x

echo "Release ready in $OUTDIR"
if [ -n "${source_archive:-}" ]; then
	printf 'Upload these source release assets together:\n  %s\n  %s\n' \
		"$source_archive" "$source_archive.asc"
fi
echo "Add the release to GitHub at https://github.com/PJK/libcbor/releases/new *now*"
prompt "Have you added the release to https://github.com/PJK/libcbor/releases/tag/$TAG_NAME?"

echo "The Homebrew formula is updated automatically from the new tag."
