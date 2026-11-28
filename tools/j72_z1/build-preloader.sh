#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 || ( $1 != pmt && $1 != gpt ) ]]; then
    printf 'Usage: %s pmt|gpt OUTPUT_DIR\n' "$0" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
output=$(mkdir -p -- "$2" && cd -- "$2" && pwd)
toolchain="$root/prebuilts/gcc/linux-x86/arm/arm-linux-androideabi-4.6/bin"
export PATH="$toolchain:$PATH"
export TARGET_PRODUCT=j72_z1 TARGET_BUILD_VARIANT=user DEFINE=-DMT6572 MTK_PLATFORM=MT6572
export MTK_INC="-I$root/mediatek/custom/j72_z1/lk/inc"
export MTK_PRELOADER_SECURITY_DIR="${MTK_PRELOADER_SECURITY_DIR:-$root/mediatek/custom/pe900s/security}"
export MTK_PRELOADER_GFH_INFO_EMMC="$root/mediatek/custom/j72_z1/preloader/GFH_INFO_EMMC.tag"
J72_Z1_GPT=0
if [[ $1 == gpt ]]; then
    J72_Z1_GPT=1
fi
export J72_Z1_GPT

# The vendor preloader Makefile uses fixed object and image directories.
exec 9>"$root/mediatek/preloader/.j72-z1-build.lock"
flock 9
cd -- "$root/mediatek/preloader"
if ! bash build.sh > "$output/build.log" 2>&1; then
    tail -50 -- "$output/build.log" >&2
    exit 1
fi
for extension in elf bin; do
    install -m 0644 "bin/preloader_j72_z1.$extension" "$output/"
done
printf '%s\n' "$output/preloader_j72_z1.bin"
