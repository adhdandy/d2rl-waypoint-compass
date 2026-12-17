# D2RLoader PluginSDK upstream pin

This directory vendors the minimal build surface needed by this plugin from the
official D2RLoader PluginSDK repository.

- Repository: https://github.com/D2RLoader/PluginSDK
- Commit: `27491caea045acb3b1715ac13a95508c665163be`
- SDK version: `0.4.0` (plugin ABI 5)
- Upstream commit date: 2026-12-01
- License: MIT; see `LICENSE`

The following files are copied byte-for-byte from that commit:

- `include/D2RLPlugin/*.h`
- `cmake/D2RLPluginConfig.cmake`
- `cmake/D2RLPluginEmbedConfig.cmake`
- `cmake/D2RLPluginConfigResource.rc.in`
- `LICENSE`

The local `CMakeLists.txt` is a small integration adapter. It exposes the
`D2RLPlugin::D2RLPlugin` interface target and the official
`d2rlplugin_embed_config` helper without vendoring upstream examples or tests.

Copyright (c) 2026 D2RLoader contributors. The vendored upstream files remain
subject to the included MIT license.
