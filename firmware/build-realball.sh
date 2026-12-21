#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

mode=${1:-verify}
if [[ $mode != verify && $mode != candidate ]]; then
    echo 'Usage: bash firmware/build-realball.sh [verify|candidate]' >&2
    exit 2
fi

# Keep each build separate from the tested files and from normal QMK builds.
mkdir -p .build
work=$(mktemp -d .build/realball.XXXXXXXX)
out=$work/firmware
mkdir "$out"
unset VIAL_BUILD_ID

for model in standard rgb; do
    if [[ $mode == verify ]]; then
        id=$(awk -v model="$model" '$1 == model {print $2}' firmware/realball.ids)
        [[ $id =~ ^[0-9A-F]{6}$ ]] || { echo "Invalid build ID for $model" >&2; exit 1; }
        export VIAL_BUILD_ID=$id
    fi

    target=nayu_realball_${model}_vial
    make -j"${JOBS:-4}" "nayu/realball/$model:vial" BUILD_DIR="$work" SKIP_GIT=yes SKIP_VERSION=yes
    id=$(sed -nE 's/^#define BUILD_ID .*0x00([0-9A-F]{6}).*/\1/p' "$work/obj_$target/src/version.h")
    [[ $id =~ ^[0-9A-F]{6}$ ]] || { echo "Missing build ID for $model" >&2; exit 1; }
    printf '%s %s\n' "$model" "$id" >> "$out/realball.ids"
    cp "$work/$target.uf2" "$out/"
done

(cd "$out" && sha256sum nayu_realball_{standard,rgb}_vial.uf2) > "$out/SHA256SUMS"
cat "$out/SHA256SUMS"
if [[ $mode == verify ]]; then
    diff -u firmware/realball.ids "$out/realball.ids"
    diff -u firmware/SHA256SUMS "$out/SHA256SUMS"
    echo 'Both UF2 files match the reference builds.'
fi
echo "Firmware: $out"
if [[ -n ${GITHUB_OUTPUT:-} ]]; then
    echo "directory=$out" >> "$GITHUB_OUTPUT"
fi
