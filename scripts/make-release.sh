#!/bin/sh
set -e
scriptdir="$(dirname "$0")"
basedir="${scriptdir}"/..
version="$(python3 ${scriptdir}/gen-version.py)"
DESTDIR="$(mktemp -d)"
zipfile="${1:-nextp8-funcval_${version}.zip}"
if [ -f "${zipfile}" ]; then rm "${zipfile}"; fi

# Create directory structure
mkdir -p "${DESTDIR}/machines/nextp8"
mkdir -p "${DESTDIR}/machines/nextp8/tests"
mkdir -p "${DESTDIR}/machines/next"

cp "${basedir}"/../nextp8-core/nextp8-issue5.runs/impl_1/nextp8_top_issue5.bit "${DESTDIR}"/machines/nextp8/core3.bit
#cp "${basedir}"/machines/nextp8/core.cfg "${DESTDIR}"/machines/nextp8
#cp "${basedir}"/../../tbblue/TBBLUE.FW "${DESTDIR}"/
#cp "${basedir}"/../../tbblue/machines/next/MENU.DEF "${DESTDIR}"/machines/next

# Define ROM name mappings
# Base tests (01-09) -> b01post.rom, b02uart.rom, etc.
# Main tests (00, 01-14) -> m00menu.rom, m01version.rom, etc.

# Base test ROMs
cp "${basedir}/base/01_post_code/01_post_code.bin" "${DESTDIR}/machines/nextp8/b01post.rom"
cp "${basedir}/base/02_uart_output/02_uart_output.bin" "${DESTDIR}/machines/nextp8/b02uart.rom"
cp "${basedir}/base/03_sram_read/03_sram_read.bin" "${DESTDIR}/machines/nextp8/b03sramr.rom"
cp "${basedir}/base/04_sram_write/04_sram_write.bin" "${DESTDIR}/machines/nextp8/b04sramw.rom"
cp "${basedir}/base/05_vram_access/05_vram_access.bin" "${DESTDIR}/machines/nextp8/b05vram.rom"
cp "${basedir}/base/06_timers/06_timers.bin" "${DESTDIR}/machines/nextp8/b06timer.rom"
cp "${basedir}/base/07_screen_output/07_screen_output.bin" "${DESTDIR}/machines/nextp8/b07scrout.rom"
cp "${basedir}/base/08_interrupts/08_interrupts.bin" "${DESTDIR}/machines/nextp8/b08intr.rom"
cp "${basedir}/base/09_memcpy/09_memcpy.bin" "${DESTDIR}/machines/nextp8/b09memcpy.rom"

# Main test ROMs
cp "${basedir}/main/00_menu/00_menu.bin" "${DESTDIR}/machines/nextp8/m00menu.rom"
cp "${basedir}/main/01_version_info/01_version_info.bin" "${DESTDIR}/machines/nextp8/m01version.rom"
cp "${basedir}/main/03_joystick/03_joystick.bin" "${DESTDIR}/machines/nextp8/m03joy.rom"
cp "${basedir}/main/04_mouse/04_mouse.bin" "${DESTDIR}/machines/nextp8/m04mouse.rom"
cp "${basedir}/main/05a_built_in_keyboard/05a_built_in_keyboard.bin" "${DESTDIR}/machines/nextp8/m05akbd.rom"
cp "${basedir}/main/05b_external_keyboard/05b_external_keyboard.bin" "${DESTDIR}/machines/nextp8/m05bkbd.rom"
cp "${basedir}/main/06_sdspi/06_sdspi.bin" "${DESTDIR}/machines/nextp8/m06sdspi.rom"
cp "${basedir}/main/07_i2c/07_i2c.bin" "${DESTDIR}/machines/nextp8/m07i2c.rom"
cp "${basedir}/main/08_advanced_screen_output/08_advanced_screen_output.bin" "${DESTDIR}/machines/nextp8/m08advscr.rom"
cp "${basedir}/main/09_uart_esp/09_uart_esp.bin" "${DESTDIR}/machines/nextp8/m09uart.rom"
cp "${basedir}/main/10_digital_audio/10_digital_audio.bin" "${DESTDIR}/machines/nextp8/m10audio.rom"
cp "${basedir}/main/12_palette/12_palette.bin" "${DESTDIR}/machines/nextp8/m12pal.rom"
cp "${basedir}/main/13_p8audio/13_p8audio.bin" "${DESTDIR}/machines/nextp8/m13p8aud.rom"
cp "${basedir}/main/14_overlay/14_overlay.bin" "${DESTDIR}/machines/nextp8/m14overlay.rom"

# Generate zip
abszipfile="$(readlink -f "${zipfile}")"
oldpwd="${PWD}"
cd "${DESTDIR}"
zip -r "${abszipfile}" *
cd "${oldpwd}"
rm -r "${DESTDIR}"
