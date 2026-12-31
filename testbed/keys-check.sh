#!/usr/bin/env bash
# Check that the expected real signing-key file names exist for one flavour. It never reads, prints
# or copies key contents.
#   testbed/keys-check.sh main|cosmic /absolute/path/to/repository/build/keys
set -euo pipefail

product=${1:-}
dir=${2:-}

if [[ ${product} == main || ${product} == asimaos ]]; then
    product=main
elif [[ ${product} == cosmic || ${product} == asimaos-cosmic || ${product} == lts || ${product} == asimaos-lts ]]; then
    product=cosmic
else
    echo "usage: testbed/keys-check.sh __PRODUCT__ KEYDIR" >&2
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