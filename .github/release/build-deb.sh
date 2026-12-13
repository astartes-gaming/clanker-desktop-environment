#!/bin/bash
# Build the clde .deb (and a plain .tar.gz of its files) for the
# architecture of the container this runs in (Debian; emulated or not).
# usage: build-deb.sh VERSION   (source at /src, results in /src/out)
set -Eeuo pipefail
version=$1
export DEBIAN_FRONTEND=noninteractive IFFEFLAGS=-d1 LANG=C.UTF-8
apt-get -o Acquire::Retries=3 update
apt-get -o Acquire::Retries=3 install -y --no-install-recommends \
    build-essential devscripts equivs fakeroot ca-certificates
arch=$(dpkg --print-architecture)
work=/build/cde-$arch
rm -rf "$work"; mkdir -p "$work"
cp -a /src/cde/. "$work/"
cd "$work"
# The tree's debian/ (shared with upstream and the CI install tests)
# makes a package called cde-desktop.  Releases call it clde, and it
# replaces an installed cde-desktop.
sed -i 's/^Package: cde-desktop$/Package: clde\nProvides: cde-desktop\nReplaces: cde-desktop\nBreaks: cde-desktop/' debian/control
sed -i 's|debian/cde-desktop|debian/clde|g; s|doc/cde-desktop|doc/clde|g' debian/rules
for f in debian/cde-desktop.*; do
  [ -e "$f" ] && mv "$f" "debian/clde.${f#debian/cde-desktop.}"
done
test "$(dh_listpackages)" = clde
# this release's version on top of the changelog
{
  printf 'cde-desktop (%s-1) unstable; urgency=medium\n\n' "$version"
  printf '  * CLDE, the Clanker Desktop Environment %s.\n\n' "$version"
  printf ' -- CLDE release <noreply@github.com>  %s\n\n' "$(date -R)"
  cat debian/changelog
} > debian/changelog.new
mv debian/changelog.new debian/changelog
mk-build-deps --install --remove \
    --tool 'apt-get -y -o Acquire::Retries=3 --no-install-recommends' debian/control
dpkg-buildpackage -b -us -uc -j"$(nproc)"
mkdir -p /src/out
# debug symbols (clde-dbgsym) stay out of the release
cp ../clde_*_"$arch".deb /src/out/
# the same files as a plain tarball, for systems without dpkg
deb=$(ls ../clde_*_"$arch".deb | head -1)
rm -rf /tmp/root; mkdir -p /tmp/root
dpkg-deb -x "$deb" /tmp/root
tar -C /tmp/root -czf "/src/out/clde-$version-linux-$arch.tar.gz" .
ls -la /src/out
