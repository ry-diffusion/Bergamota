#!/bin/bash
# Build the BERGAMOTA kernel on your own Mac (same steps as .github/workflows/xnu.yml, macOS 26.5 sources).
# Needs: Xcode 26.x (macOS 15.6+ is enough), Homebrew, ~60 GB free, git. Run from the repo root:  bash xnu/build-local.sh
# Output: out/kernel.*  (+ SHA256SUMS). ponytail: no ccache/host-tool caching, the first build is slow (1-2 h on an Air).
set -euo pipefail
DXB_REPO=https://github.com/blacktop/darwin-xnu-build
DXB_SHA=663906528d1cd5ea8fde7de6f16de73db9511549
export MACOS_VERSION=26.5 KERNEL_CONFIG=${KERNEL_CONFIG:-DEVELOPMENT} MACHINE_CONFIG=${MACHINE_CONFIG:-SWEET}
export MAKEFLAGS=${MAKEFLAGS:--k}
command -v brew >/dev/null || { echo "install Homebrew first: https://brew.sh"; exit 1; }
brew install jq gum bash cmake ninja ccache
[ -x /usr/local/bin/xcodes ] || { printf '#!/bin/sh\nexit 0\n' | sudo tee /usr/local/bin/xcodes >/dev/null; sudo chmod +x /usr/local/bin/xcodes; }
XC=$(ls -d /Applications/Xcode*26*.app 2>/dev/null | sort -V | tail -1)
[ -n "$XC" ] || { echo "install Xcode 26.x into /Applications first (developer.apple.com/download/all)"; exit 1; }
sudo xcode-select -s "$XC"; export DEVELOPER_DIR="$XC/Contents/Developer"; xcodebuild -version
export CCACHE=ccache CCACHE_DIR="$PWD/.ccache" CCACHE_COMPRESS=1 CCACHE_MAXSIZE=4G CCACHE_SLOPPINESS=include_file_mtime,include_file_ctime CCACHE_COMPILERCHECK=content
rm -rf dxb; git init -q dxb; git -C dxb fetch -q --depth 1 "$DXB_REPO" "$DXB_SHA"; git -C dxb checkout -q FETCH_HEAD
for f in xnu/patches-12377/*.patch xnu/patches-12377/*.sh; do [ -e "$f" ] && cp "$f" "dxb/patches/26.0/zz-bergamota-$(basename "$f")"; done
sed -i '' 's/ARCHS="x86_64 arm64e" VALID_ARCHS="x86_64 arm64e"/ARCHS="x86_64 arm64e arm64" VALID_ARCHS="x86_64 arm64e arm64"/' dxb/build.sh
python3 - <<'PY'
p = 'dxb/build.sh'; s = open(p).read()
n = '                warning "Skipping patch ${PATCH} (already upstream, previously applied, or malformed): ${APPLY_CHECK}"\n'
assert n in s, 'build.sh layout changed'
open(p, 'w').write(s.replace(n, n + '                case "$(basename "${PATCH}")" in [0-9]*|zz-bergamota-*) error "our patch does not apply: ${PATCH}"; exit 1 ;; esac\n'))
PY
(cd dxb && bash build.sh) 2>&1 | tee build.log | grep -aE "error:|our patch does not apply" || true
mkdir -p out; cp -R dxb/fakeroot/System/Library/Kernels/. out/; (cd out && shasum -a 256 kernel.* > SHA256SUMS); ls -la out
