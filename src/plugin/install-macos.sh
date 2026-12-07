#!/bin/bash
# Build TeXstudio from this checkout and install it as an application.
#
#   src/plugin/install-macos.sh            build, then install
#   src/plugin/install-macos.sh --force    also replace an app this script did not install
#
# Run it again after changing the code or merging upstream; only what changed
# is rebuilt. Quit TeXstudio and open it again to get the new version.

set -euo pipefail

APP_NAME="TeXstudio.app"
PACKAGES=(cmake ninja qt hunspell poppler-qt6 pkgconf)
# Left inside the installed app, so that a later run knows the app is ours.
MARKER="Contents/Resources/installed-from-source"

force=0
for arg in "$@"; do
	case "$arg" in
		--force) force=1 ;;
		-h|--help) sed -n '2,8s/^# \{0,1\}//p' "$0"; exit 0 ;;
		*) echo "Unknown option: $arg" >&2; exit 2 ;;
	esac
done

step() { printf '\n==> %s\n' "$*"; }
die() { echo "error: $*" >&2; exit 1; }

[[ "$(uname)" == "Darwin" ]] || die "this script is for macOS"
command -v brew >/dev/null || die "Homebrew is needed: https://brew.sh"

repo="$(cd "$(dirname "$0")/../.." && pwd)"
build="$repo/build"

step "Checking the Homebrew packages"
missing=()
for package in "${PACKAGES[@]}"; do
	brew list --formula "$package" >/dev/null 2>&1 || missing+=("$package")
done
if ((${#missing[@]})); then
	echo "Installing: ${missing[*]}"
	brew install "${missing[@]}"
else
	echo "All there."
fi

step "Configuring"
# poppler-qt6 is keg-only, so pkg-config does not find it by itself.
export PKG_CONFIG_PATH="$(brew --prefix poppler-qt6)/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
# The two -U flags drop the cached file lists: they are rebuilt on every
# configure, and a stale one breaks the build after a file is moved or removed.
cmake -S "$repo" -B "$build" -G Ninja \
	-U SOURCE_FILES -U HEADER_FILES \
	-DCMAKE_PREFIX_PATH="$(brew --prefix qt);$(brew --prefix hunspell)" \
	-DCMAKE_DISABLE_FIND_PACKAGE_QuaZip-Qt6=ON \
	-DCMAKE_DISABLE_FIND_PACKAGE_QuaZip=ON \
	-DCMAKE_BUILD_TYPE=RelWithDebInfo \
	-DTEXSTUDIO_ENABLE_TESTS=OFF

step "Building"
cmake --build "$build"

built="$build/texstudio.app"
[[ -x "$built/Contents/MacOS/texstudio" ]] || die "the build did not produce $built"

step "Installing"
if [[ -w /Applications ]]; then
	destination="/Applications/$APP_NAME"
else
	mkdir -p "$HOME/Applications"
	destination="$HOME/Applications/$APP_NAME"
fi

if [[ -e "$destination" && ! -e "$destination/$MARKER" && $force -eq 0 ]]; then
	die "$destination exists and was not installed by this script; run again with --force to replace it"
fi

# Copy next to the destination first, so a failed copy leaves the old app alone.
staging="$destination.new"
rm -rf "$staging"
ditto "$built" "$staging"
printf '%s\n' "$repo" > "$staging/$MARKER"
rm -rf "$destination"
mv "$staging" "$destination"

echo "Installed $(git -C "$repo" describe --always --dirty 2>/dev/null || echo "this checkout") to $destination"
if pgrep -qf "/Contents/MacOS/texstudio"; then
	echo "TeXstudio is running: quit it and open it again to use the new version."
fi
