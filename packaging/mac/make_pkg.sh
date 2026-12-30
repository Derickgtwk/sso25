#!/bin/bash
# The Mac installer: SSO-25-<version>-macOS.pkg, with the AU, the VST3, the CLAP and the app, each of them a choice.
#   make_pkg.sh <folder with AU VST3 CLAP Standalone> <version> <output.pkg>
# macOS marks what a browser downloads, and Logic does not load a marked plugin that Apple has not signed. What Apple's
# Installer writes has no such mark: only the installer itself has to be allowed once, in System Settings. It installs for
# the user who runs it (~/Library/Audio/Plug-Ins, ~/Applications), without a password, over a copy put there by hand.
set -euo pipefail
src=$1; ver=$2; out=$3
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT

part() {   # part <id> <bundle> <folder it goes to, from the home folder>
  mkdir -p "$work/root-$1/$3"
  cp -R "$2" "$work/root-$1/$3/"
  pkgbuild --analyze --root "$work/root-$1" "$work/$1.plist" > /dev/null
  # always this folder, also when macOS knows a copy somewhere else, and also over a newer version. What macOS does not
  # take for a bundle is not in the list, and goes in as plain files, which is the same
  local list=()
  if /usr/libexec/PlistBuddy -c "Print :0" "$work/$1.plist" > /dev/null 2>&1; then
    for key in BundleIsRelocatable BundleIsVersionChecked; do
      /usr/libexec/PlistBuddy -c "Delete :0:$key" "$work/$1.plist" > /dev/null 2>&1 || true
      /usr/libexec/PlistBuddy -c "Add :0:$key bool false" "$work/$1.plist"
    done
    list=(--component-plist "$work/$1.plist")
  fi
  pkgbuild --root "$work/root-$1" ${list[@]+"${list[@]}"} --identifier "com.derickgtwk.sso25.pkg.$1" \
           --version "$ver" --install-location / ${4:+--scripts "$4"} "$work/$1.pkg" > /dev/null
}
part au   "$src/AU/SSO-25.component"   Library/Audio/Plug-Ins/Components "$here/scripts"
part vst3 "$src/VST3/SSO-25.vst3"      Library/Audio/Plug-Ins/VST3
part clap "$src/CLAP/SSO-25.clap"      Library/Audio/Plug-Ins/CLAP
part app  "$src/Standalone/SSO-25.app" Applications

productbuild --distribution "$here/distribution.xml" --package-path "$work" "$out" > /dev/null
ls -l "$out"
