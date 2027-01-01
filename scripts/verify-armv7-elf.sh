#!/bin/sh
set -eu

if [ "$#" -ne 1 ]; then
  echo "Usage: $0 <ELF-file>" >&2
  exit 2
fi

elf=$1
readelf_bin=${READELF:-arm-linux-gnueabihf-readelf}

if ! command -v "$readelf_bin" >/dev/null 2>&1; then
  echo "readelf not found: $readelf_bin" >&2
  exit 2
fi

header=$("$readelf_bin" -h "$elf")
printf '%s\n' "$header" | grep -Eq 'Class:[[:space:]]+ELF32' || {
  echo "Expected ELF32 output: $elf" >&2; exit 1;
}
printf '%s\n' "$header" | grep -Eq 'Data:[[:space:]]+2.s complement, little endian' || {
  echo "Expected little-endian ELF: $elf" >&2; exit 1;
}
printf '%s\n' "$header" | grep -Eq 'Machine:[[:space:]]+ARM' || {
  echo "Expected ARM ELF machine: $elf" >&2; exit 1;
}

attributes=$("$readelf_bin" -A "$elf")
printf '%s\n' "$attributes" | grep -Eq 'Tag_CPU_arch:[[:space:]]+v7' || {
  echo "Expected ARMv7 CPU attributes: $elf" >&2; exit 1;
}
printf '%s\n' "$attributes" | grep -Eq 'Tag_ABI_VFP_args:[[:space:]]+VFP registers' || {
  echo "Expected hard-float VFP argument ABI: $elf" >&2; exit 1;
}

if printf '%s\n' "$("$readelf_bin" -l "$elf")" | grep -q 'Requesting program interpreter'; then
  interpreter=$(printf '%s\n' "$("$readelf_bin" -l "$elf")" |
    sed -n 's/.*Requesting program interpreter: \(.*\)]/\1/p')
  case "$interpreter" in
    /lib/ld-linux-armhf.so.3) ;;
    *)
      echo "Unexpected ARM dynamic loader: $interpreter" >&2
      exit 1
      ;;
  esac
fi

dynamic=$("$readelf_bin" -d "$elf" 2>/dev/null || true)
undefined=$("$readelf_bin" -Ws "$elf" 2>/dev/null || true)
version_info=$("$readelf_bin" --version-info "$elf" 2>/dev/null || true)

glibc_refs=$(printf '%s\n%s\n' "$undefined" "$version_info" |
  grep -E '@{1,2}GLIBC_[0-9]' || true)
if [ -n "$glibc_refs" ]; then
  echo "GLIBC_VERSIONED_SYMBOLS_FOUND: $elf" >&2
  printf '%s\n' "$glibc_refs" >&2
  if [ "${REJECT_GLIBC_VERSIONED_SYMBOLS:-0}" = "1" ]; then
    echo "Rejected: target policy forbids glibc-versioned symbol references" >&2
    exit 1
  fi
  echo "WARNING: this ELF is not validated for uClibc; use a matching Buildroot sysroot" >&2
else
  echo "No GLIBC-versioned symbol references detected: $elf"
fi

printf '%s\n' "$undefined" | grep -E ' (accept4|pipe2|pthread_|clock_|syscall)(@|$)' |
  sed 's/^/Target-sensitive symbol: /' || true

echo "Verified ARMv7 EABI5 hard-float ELF structure: $elf"
echo "NOTE: ELF structure checks do not prove libc or device runtime compatibility."
