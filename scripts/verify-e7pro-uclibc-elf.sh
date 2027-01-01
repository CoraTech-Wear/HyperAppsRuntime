#!/bin/sh
set -eu

if [ "$#" -ne 1 ]; then
  echo "Usage: $0 <ELF-file>" >&2
  exit 2
fi

elf=$1
readelf_bin=${READELF:-readelf}
if ! command -v "$readelf_bin" >/dev/null 2>&1; then
  echo "readelf not found: $readelf_bin" >&2
  exit 2
fi

header=$("$readelf_bin" -h "$elf")
printf '%s\n' "$header" | grep -Eq 'Class:[[:space:]]+ELF32' || {
  echo "Expected ELF32: $elf" >&2
  exit 1
}
printf '%s\n' "$header" | grep -Eq 'Data:[[:space:]]+2.s complement, little endian' || {
  echo "Expected little-endian ELF: $elf" >&2
  exit 1
}
printf '%s\n' "$header" | grep -Eq 'Machine:[[:space:]]+ARM' || {
  echo "Expected ARM ELF machine: $elf" >&2
  exit 1
}

attributes=$("$readelf_bin" -A "$elf")
printf '%s\n' "$attributes" | grep -Eq 'Tag_CPU_arch:[[:space:]]+v7' || {
  echo "Expected ARMv7 attributes: $elf" >&2
  exit 1
}
printf '%s\n' "$attributes" | grep -Eq 'Tag_ABI_VFP_args:[[:space:]]+VFP registers' || {
  echo "Expected hard-float VFP ABI: $elf" >&2
  exit 1
}

program_headers=$("$readelf_bin" -l "$elf")
if printf '%s\n' "$program_headers" | grep -q 'Requesting program interpreter'; then
  interpreter=$(printf '%s\n' "$program_headers" |
    sed -n 's/.*Requesting program interpreter: \(.*\)]/\1/p')
  case "$interpreter" in
    /lib/ld-uClibc.so.0|/lib/ld-uClibc.so.1|/lib/ld-uClibc-*.so.0|/lib/ld-uClibc-*.so.1) ;;
    *)
      echo "Unexpected E7Pro uClibc interpreter: $interpreter" >&2
      exit 1
      ;;
  esac
fi

dynamic=$("$readelf_bin" -d "$elf" 2>/dev/null || true)
if printf '%s\n' "$dynamic" | grep -Eq 'glibc_[^ ]+|GLIBC_[^ ]+'; then
  echo "Unexpected glibc version dependency: $elf" >&2
  exit 1
fi
if printf '%s\n' "$dynamic" | grep -Eq 'libc\.so\.6|ld-linux-armhf\.so\.3'; then
  echo "Unexpected glibc dynamic dependency: $elf" >&2
  exit 1
fi

echo "Verified E7Pro uClibc ELF: $elf"
