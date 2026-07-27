# Genshin 2.8 proxy-free patch source

This tree builds the current single `version.dll` implementation for the CN 2.8 client.
It contains URL redirection, dual RSA key replacement, and the optional integrated
Win11 compatibility backend.

Build `redirect28.sln` with `Release|x64`. The DLL is written to
`bin/Release-x64/version.dll`. The same solution also builds the configuration and RSA
regression tests under `bin/Release-x64/tests`.

Copy `config.sample.json` as `config.json` when preparing a release package. Set
`parameters.win11_compatibility` to `true` for the integrated compatibility backend or
`false` for URL redirection and RSA hooks only.
