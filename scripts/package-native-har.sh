#!/bin/sh
set -eu

if [ "$#" -ne 3 ]; then
  echo "Usage: $0 <source-directory> <binary-file> <output-directory>" >&2
  exit 2
fi

source_dir=$1
binary_file=$2
output_dir=$3

test -f "$source_dir/manifest.txt"
test -x "$binary_file"
mkdir -p "$output_dir/bin"
cp "$binary_file" "$output_dir/bin/cora-native-demo"
cp "$source_dir/manifest.txt" "$output_dir/manifest.txt"
chmod 0700 "$output_dir/bin/cora-native-demo"
echo "Packaged Native HAR directory: $output_dir"
