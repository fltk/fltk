#!/bin/sh
# Builds FLTK for an Amiga system and packs it: libraries, headers, FLUID, fonts, examples and programs made with them.
#
#   FREETYPE=/path/to/freetype [DEJAVU=/path/to/dejavu-fonts-ttf-2.37] sh misc/amiga/build-sdk.sh aros|morphos|amigaos4 [drawer for the results]
#
# The cross compiler (x86_64-aros-g++, ppc-morphos-g++, ppc-amigaos-g++) and a "fluid" of this version for the computer that builds have to be in PATH.
# With LHa for UNIX (https://github.com/jca02266/lha) in PATH the result is an .lha archive, else a .tar.gz.
set -eu
t=${1:?aros, morphos or amigaos4}
src=$(cd "$(dirname "$0")/../.." && pwd)
mkdir -p "${2:-amiga-sdk}"
out=$(cd "${2:-amiga-sdk}" && pwd)
: "${FREETYPE:?the sources of FreeType}"
case $t in
  aros)     cc=x86_64-aros; name=AROS-x86_64;  strip="--strip-unneeded -R .comment"; flags=;                libs="-lpthread -lamiga" ;;
  morphos)  cc=ppc-morphos; name=MorphOS-ppc;  strip=;                               flags="-noixemul ";    libs="-lpthread -labox" ;;
  amigaos4) cc=ppc-amigaos; name=AmigaOS4-ppc; strip=;                               flags="-athread=native "; libs="-lauto" ;;
  *) echo "aros, morphos or amigaos4"; exit 1 ;;
esac
version=$(cat "$src/fltk_version.dat" | tr -d ' \n')${FLTK_AMIGA:--amiga1}
work=$out/work-$t
tool=$src/misc/amiga/$t.cmake
SDK=$work/sdk; export SDK

if [ ! -f "$SDK/lib/libfreetype.a" ]; then
  cmake -S "$FREETYPE" -B "$work/freetype" -DCMAKE_TOOLCHAIN_FILE="$tool" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$SDK" \
    -DFT_DISABLE_ZLIB=ON -DFT_DISABLE_PNG=ON -DFT_DISABLE_BZIP2=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_HARFBUZZ=ON
  cmake --build "$work/freetype" -j "${JOBS:-2}"
  cmake --install "$work/freetype"
fi
drawer=FLTK-$version
to=$work/$drawer
rm -rf "$to"
cmake -S "$src" -B "$work/fltk" -DCMAKE_TOOLCHAIN_FILE="$tool" -DCMAKE_PREFIX_PATH="$SDK" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$to" \
  -DFLTK_BUILD_FLUID=ON -DFLTK_BUILD_TEST=ON -DFLTK_BUILD_FORMS=ON -DFLTK_BUILD_FLTK_OPTIONS=OFF \
  -DFLTK_USE_SYSTEM_LIBJPEG=OFF -DFLTK_USE_SYSTEM_LIBPNG=OFF -DFLTK_USE_SYSTEM_ZLIB=OFF
cmake --build "$work/fltk" -j "${JOBS:-2}"
cmake --install "$work/fltk"

# ---- the drawer
rm -rf "$to/share/man"
cp "$SDK/lib/libfreetype.a" "$to/lib/"
$cc-ranlib "$to"/lib/*.a
# nothing in it may know where it was built
for f in "$to"/share/fltk/*.cmake; do
  sed -e "s#$SDK/lib/libfreetype.a#\${_IMPORT_PREFIX}/lib/libfreetype.a#g" -e "s#\"$to/include\"#\"\${CMAKE_CURRENT_LIST_DIR}/../../include\"#" "$f" > "$f.new"
  mv "$f.new" "$f"
done
sed -e 's#^prefix=.*#prefix=$(cd "$(dirname "$0")/.." \&\& pwd)#' -e 's#^libdir=.*#&; LDLIBS="-L$libdir $LDLIBS"#' -e "s#^CC=.*#CC=\"\${CC:-$cc-gcc}\"#" -e "s#^CXX=.*#CXX=\"\${CXX:-$cc-g++}\"#" "$to/bin/fltk-config" > "$to/fc"
mv "$to/fc" "$to/bin/fltk-config"
chmod 755 "$to/bin/fltk-config"
mkdir -p "$to/Demos" "$to/licences"
rm -f "$to/bin/blocks" "$to/bin/checkers" "$to/bin/sudoku"
$cc-strip $strip "$to/bin/fluid"
cp "$src/misc/amiga/fluid.info" "$to/bin/"
for p in blocks checkers sudoku mandelbrot unittests tree tabs table fonts native-filechooser threads iconize cursor symbols; do
  $cc-strip $strip -o "$to/Demos/$p" "$work/fltk/bin/test/$p"
  cp "$src/misc/amiga/demo.info" "$to/Demos/$p.info"
done
if [ -n "${DEJAVU:-}" ]; then   # with the names FLTK looks for
  mkdir -p "$to/fonts"
  for p in Sans:DejaVuSans SansBold:DejaVuSans-Bold SansItalic:DejaVuSans-Oblique SansBoldItalic:DejaVuSans-BoldOblique Mono:DejaVuSansMono MonoBold:DejaVuSansMono-Bold \
           Serif:DejaVuSerif SerifBold:DejaVuSerif-Bold SerifItalic:DejaVuSerif-Italic; do
    cp "$DEJAVU/ttf/${p#*:}.ttf" "$to/fonts/${p%%:*}.ttf"
  done
  cp "$DEJAVU/LICENSE" "$to/licences/DejaVu.txt"
fi
mkdir -p "$to/examples"
cp "$src"/examples/*.cxx "$src/test/hello.cxx" "$src/test/radio.fl" "$to/examples/"
(cd "$to/examples" && rm -f OpenGL3* cairo-draw-x.cxx howto-add_fd-and-popen.cxx howto-simple-svg.cxx shapedwindow.cxx table-sort.cxx)
sed -e "s#@CC@#$cc#g" -e "s#@FLAGS@#$flags#g" -e "s#@LIBS@#$libs#g" "$src/misc/amiga/Makefile.example" > "$to/examples/Makefile"
cp "$tool" "$to/share/fltk/toolchain.cmake"
cp "$src/COPYING" "$to/licences/FLTK.txt"
cp "$FREETYPE/docs/FTL.TXT" "$to/licences/FreeType.txt"
cp "$src/README.Amiga.txt" "$src/CREDITS.txt" "$to/"
sed -e "s#@NAME@#$name#g" -e "s#@VERSION@#$version#g" -e "s#@CC@#$cc#g" -e "s#@FLAGS@#$flags#g" -e "s#@LIBS@#$libs#g" \
  -e "s#@GCC@#$($cc-gcc -dumpfullversion 2>/dev/null || $cc-gcc -dumpversion)#g" "$src/misc/amiga/README.sdk" > "$to/README"
cp "$src/misc/amiga/drawer.info" "$work/$drawer.info"
grep -rlI "$out" "$to" && { echo "these files know where they were built"; exit 1; }

cd "$work"
if command -v lha > /dev/null; then
  f=$out/$drawer-$name.lha; rm -f "$f"; lha aq "$f" "$drawer" "$drawer.info"
else
  f=$out/$drawer-$name.tar.gz; tar czf "$f" "$drawer" "$drawer.info"
fi
ls -l "$f"
