#!/bin/sh
set -eu

if [ "$#" -ne 1 ]; then
  echo "Usage: $0 <device-test-directory>" >&2
  exit 2
fi

device_dir=$1
adb get-state
adb shell "uname -a"
adb shell "cat /proc/cpuinfo"
adb shell "if [ -r /etc/os-release ]; then cat /etc/os-release; fi"
adb shell "ldd '$device_dir/hyperapps-runtime' 2>&1 || true"
adb shell "cd '$device_dir' && chmod 0700 hyperapps-runtime && ./hyperapps-runtime --help"
adb shell "cd '$device_dir' && timeout 5 ./hyperapps-runtime --runtime-root '$device_dir/runtime' --socket-path '$device_dir/runtime/daemon.sock' 2>&1"
