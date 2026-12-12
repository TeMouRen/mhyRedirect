# Upstream source

This directory contains adapted source from:

- Project: `khang06/mhynot2`
- URL: https://github.com/khang06/mhynot2
- Snapshot: repository `master`, downloaded on 2026-07-25

The complete downloaded snapshot is retained locally at:

`../../../../mhynot2-upstream/mhynot2-master`

## Integrated parts

The emulator backend, protocol structures, packet cryptography, and MT19937-64
implementation are compiled directly into `version.dll`. The integration uses the
redirect patch's existing Microsoft Detours library for API hooks and its existing
configuration and logging systems.

## Deliberately excluded

- The separate `mhynot2.dll` loader model
- MinHook and the MinGW `libwinpthread-1.dll` runtime
- The launcher/injector path
- Console allocation and message boxes
- PEB unlinking and in-memory image wiping
- Driver/service deletion and process termination hooks

The upstream repository snapshot did not contain an explicit top-level license file.
Review upstream licensing before redistributing adapted source or binaries.