#!/bin/sh
set -eu

if [ "$#" -ne 2 ]; then
  echo "Usage: $0 <artifact-directory> <device-test-directory>" >&2
  exit 2
fi

artifact=$1
device_dir=$2

test -f "$artifact/bin/hyperapps-runtime"
test -f "$artifact/build-info.json"
adb get-state
adb shell "mkdir -p '$device_dir'"
adb push "$artifact/bin/hyperapps-runtime" "$device_dir/hyperapps-runtime"
adb push "$artifact/build-info.json" "$device_dir/build-info.json"
adb push "$artifact/manifest.json" "$device_dir/manifest.json"
adb shell "chmod 0700 '$device_dir/hyperapps-runtime'"
echo "Pushed artifact to $device_dir"
