# YS Proxy-Free Patch - 2.8

Source for the CN 2.8 single-DLL patch. The generated `version.dll` provides:

- selective URL redirection without a system proxy;
- dual RSA public-key replacement for the 2.8 login flow;
- an optional integrated Win11 compatibility backend for the legacy client.

## Configuration

Use `source/config.sample.json` as the release `config.json` and change
`redirect_url` to the target server. Set `parameters.win11_compatibility` to
`true` when the legacy-client compatibility backend is required, or `false` to
load only URL redirection and RSA hooks.

## Build

Build `source/redirect28.sln` with `Release|x64` in Visual Studio. The DLL is
written to `source/bin/Release-x64/version.dll`. The solution also builds the
configuration and RSA regression tests.

Release packages contain only `version.dll` and `config.json`.

## Scope

This project is intended for local or private-server research. It does not
install a kernel driver or configure a Windows system proxy.

Project-owned code is distributed under the Apache License 2.0. Third-party
source and licenses are documented in `THIRD_PARTY_NOTICES.md`.
