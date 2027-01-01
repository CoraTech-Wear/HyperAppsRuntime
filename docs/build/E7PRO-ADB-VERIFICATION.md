# E7Pro ADB Native Verification

Status: final-device procedure; not device verified

This procedure is run only after all native development and CI artifacts are complete.

1. Download the Artifact whose `build-info.json` commit SHA matches the tested commit.
2. Verify the binary SHA256 from the Artifact.
3. Confirm an ADB device:

```sh
adb get-state
```

4. Push and start the daemon using an isolated test directory:

```sh
sh scripts/adb-deploy-e7pro.sh /path/to/e7pro-artifact /data/local/tmp/cora-native-test
sh scripts/verify-e7pro-native.sh /data/local/tmp/cora-native-test
```

The scripts do not build on the device and do not overwrite existing firmware paths.

Required evidence:

- exact commit SHA
- Artifact SHA256
- CI run URL
- `uname -a`
- `/proc/cpuinfo`
- firmware and libc identification
- daemon startup and shutdown logs
- Native HAR install/start/IPC/storage test logs
