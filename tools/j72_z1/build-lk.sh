#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "$0")/../.." && pwd)"
cd "$root"
if (( $# != 1 )); then
	printf 'Usage: %s OUTPUT_DIRECTORY\n' "$0" >&2
	exit 2
fi
out_dir="$(realpath -m "$1")"
compiler="${CROSS_COMPILE:-$root/prebuilts/gcc/linux-x86/arm/arm-linux-androideabi-4.6/bin/arm-linux-androideabi-}"
stock_custom=mediatek/custom/common/lk
platform_custom=mediatek/custom/mt6572/lk
board_custom=mediatek/custom/j72_z1
stage=mediatek/custom/out/j72_z1
lk_dir=bootable/bootloader/lk
build_dir="$lk_dir/build-j72_z1"

mkdir -p "$stage/lk"/{include/target,lcm/inc,logo} "$stage/common" "$build_dir/include/dfo" "$out_dir"
mkdir -p "$stage/kernel/dct"
cp "$stock_custom/rules.mk" "$platform_custom/rules_platform.mk" "$stage/lk/"
cp "$stock_custom/include/target/"*.h "$stage/lk/include/target/"
cp "$stock_custom/lcm/inc/"*.h "$stage/lk/lcm/inc/"
cp "$stock_custom/logo/rules.mk" "$stage/lk/logo/"
cp -r "$stock_custom/logo/"{qvga,tool} "$stage/lk/logo/"
cp -r "$board_custom/lk/." "$stage/lk/"
cp "$board_custom/common/partition_define.h" "$stage/common/"
cp mediatek/custom/pe900s/common/pmt.h "$stage/common/"
cp mediatek/custom/pe900s/kernel/dct/mdk/cust_*.h "$stage/kernel/dct/"

DFO_MISC= perl mediatek/build/tools/gendfoboot.pl boot "$build_dir/include/dfo/dfo_boot.h"
make -C "$lk_dir" -j"${JOBS:-$(nproc)}" PROJECT=j72_z1 TOOLCHAIN_PREFIX="$compiler" \
	TARGET_BUILD_VARIANT=user CUSTOM_LK_USB_UNIQUE_SERIAL=yes \
	JIABO_Z1_GPT="${JIABO_Z1_GPT:-no}" build-j72_z1/lk.bin
cp "$build_dir/lk.bin" "$build_dir/lk" "$out_dir/"
