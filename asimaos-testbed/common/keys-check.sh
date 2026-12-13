#!/usr/bin/env bash
# Check that the expected real signing-key file names exist for one product. It never reads, prints
# or copies key contents.
#   common/keys-check.sh main /absolute/path/to/asimaos/asimaos-main/build/keys
#   common/keys-check.sh lts /absolute/path/to/asimaos/asimaos-lts/build/keys
set -euo pipefail

product=${1:-}
dir=${2:-}

if [[ ${product} == main || ${product} == asimaos ]]; then
    product=main
elif [[ ${product} == lts || ${product} == asimaos-lts ]]; then
    product=lts
else
    echo "usage: common/keys-check.sh main|lts KEYDIR" >&2
    exit 2
fi

if [[ -z ${dir} || ! -d ${dir} ]]; then
    echo "keys: ${product} key directory is missing: ${dir}" >&2
    exit 1
fi

files=(
    release.key
    release.pub
    secureboot.crt
    secureboot.key
    tpm2-pcr.key
    tpm2-pcr.pub
)

missing=0
for f in "${files[@]}"; do
    if [[ ! -f ${dir}/${f} ]]; then
        echo "keys: ${product} is missing ${f}" >&2
        missing=1
    fi
done

(( missing == 0 )) || exit 1
echo "keys: ${product} key names are present in ${dir}"