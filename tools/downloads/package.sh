#!/usr/bin/env bash
# Make one download from a finished build.
#
#   tools/downloads/package.sh linux|windows|macos BUILD DATA KIT OUT
#
# DATA is the data folder of the `data` job in downloads.yml, and KIT comes from kit.sh. The
# game, the 3D module and the models must all be from one revision. OUT gets one folder.
set -euo pipefail

system=$1 build=$2 data=$3 kit=$4 out=$5
root="$(cd "$(dirname "$0")/../.." && pwd)"
rm -rf "$out"
mkdir -p "$out"

case $system in
macos)
	app="$out/OpenApoc.app"
	cp -R "$build/bin/OpenApoc.app" "$app"
	home="$app/Contents/Resources"
	libs="$app/Contents/Frameworks"
	;;
windows) home=$out libs=$out ;;
linux) home=$out libs="$out/lib" ;;
esac
mkdir -p "$libs"

# Never ship a disc image, or tilesets baked from one.
rm -rf "$home/data"
cp -R "$data" "$home/data"
rm -rf "$home/data/test_images"
mod="$home/data/mods/live3d"
cp "$build"/mods/live3d/{modinfo.xml,city-alien.bin,toronto.bin} "$build"/mods/live3d/tiles.* "$mod/"
cp -R "$kit" "$home/prepare-battles"
cp "$root/LICENSE" "$root/tools/downloads/CREDITS.txt" "$out/"
cp "$root/tools/downloads/README.txt" "$out/README.txt"

case $system in
macos)
	cp "$build"/angle/lib/*.dylib "$libs/"
	cp "$build/angle/LICENSES.chromium.html" "$home/"
	install_name_tool -add_rpath @executable_path/../Frameworks "$mod"/tiles.*
	cp "$root"/tools/downloads/macos/*.command "$out/"
	# Without a Developer ID this is only good for the Mac that opens it on purpose.
	find "$app" -type f \( -name '*.dylib' -o -name '*.so' -o -perm +111 \) -print0 |
		xargs -0 -n 50 codesign --force --sign - 2>/dev/null || true
	codesign --force --sign - --entitlements "$root/cmake/macos/OpenApoc.entitlements" "$app"
	codesign --verify "$app"
	;;
windows)
	cp "$build"/bin/OpenApoc{,_Launcher}.exe "$out/"
	windeployqt6 --no-translations --no-opengl-sw --no-compiler-runtime "$out/OpenApoc_Launcher.exe"
	# The libraries of the programs, of Qt's plugins and of the 3D module, from MSYS2.
	find "$out" -maxdepth 2 \( -name '*.exe' -o -name '*.dll' \) -print0 | xargs -0 ldd 2>/dev/null |
		awk '$3 ~ /^\/ucrt64/ {print $3}' | sort -u | xargs -I{} cp -n {} "$out/"
	ldd "$mod/tiles.dll" | awk '$3 ~ /^\/ucrt64/ {print $3}' | sort -u | xargs -I{} cp -n {} "$out/"
	cp "$root"/tools/downloads/windows/*.bat "$root/portable.txt" "$out/"
	;;
linux)
	cp "$build"/bin/OpenApoc{,_Launcher} "$out/"
	plugins="$(qmake6 -query QT_INSTALL_PLUGINS)"
	mkdir -p "$out/plugins"
	for part in platforms xcbglintegrations wayland-shell-integration wayland-graphics-integration-client; do
		[[ -d "$plugins/$part" ]] && cp -R "$plugins/$part" "$out/plugins/"
	done
	printf '[Paths]\nPlugins = plugins\n' >"$out/qt.conf"
	# The system keeps its own C library, graphics driver and window system.
	find "$out/OpenApoc" "$out/OpenApoc_Launcher" "$out/plugins" "$mod" -type f \( -name '*.so' -o -perm -111 \) -print0 |
		xargs -0 ldd 2>/dev/null | awk '$2 == "=>" && $3 ~ /^\// {print $3}' | sort -u |
		grep -Ev '/(ld-linux|lib(c|m|dl|rt|pthread|resolv|stdc\+\+|gcc_s|GL|GLX|GLdispatch|OpenGL|EGL|GLESv2|drm|gbm|X11|X11-xcb|xcb|wayland-[a-z]+|asound|fontconfig|freetype|z|expat|dbus-1|systemd|udev))[.-]' |
		xargs -I{} cp -Ln {} "$libs/"
	patchelf --set-rpath '$ORIGIN/lib' "$out/OpenApoc" "$out/OpenApoc_Launcher"
	find "$libs" -type f -exec patchelf --set-rpath '$ORIGIN' {} +
	find "$out/plugins" -type f -name '*.so' -exec patchelf --set-rpath '$ORIGIN/../../lib' {} +
	cp "$root"/tools/downloads/linux/*.sh "$root/portable.txt" "$out/"
	chmod +x "$out"/*.sh
	;;
esac

if find "$out" -iname '*.iso' -o -path '*live3d/battle/*.bin' -o -name props.dat | grep .; then
	echo 'This download holds files from the original game that must stay private.' >&2
	exit 1
fi
git -C "$root" rev-parse HEAD >"$out/REVISION.txt"
du -sh "$out"
