# UniteFx

Windows **Audio Processing Object (APO)** that can mix host audio into a capture (microphone) stream via shared memory IPC.

Built as a native x64 COM DLL (`UniteFx.dll`) plus small host tools.

> **Note:** Loading an unsigned/self-signed APO into `audiodg` on modern Windows usually requires a trusted Authenticode signature (or temporary test-signing / `DisableProtectedAudioDG` for experiments). Installing system APOs affects all apps — test carefully.

## Features

- Stream / CompositeFX attach to a capture endpoint (Soundpad-compatible CLSID **0AC3** for mic install)
- Shared-memory inject protocol (`Global\UniteFxMappingObject1.8.0` + id)
- Optional mic gain / voice mute via `HKLM\SOFTWARE\Leppsoft\UniteFx\`
- Tools: `EndpointAttach`, `CaptureHold`, `InjectTest`

## Layout

```
include/   headers
src/       APO + COM factory
tools/     EndpointAttach, InjectTest, CaptureHold
Install.ps1
Sign-Dev.ps1   # local self-sign (dev / test-signing only)
PROTOCOL.md
```

### CLSIDs

| CLSID | Role |
|-------|------|
| `{27384E53-9860-0AC1-9519-C60EBCAA2C71}` | UniteFx |
| `{27384E53-9860-0AC2-9519-C60EBCAA2C71}` | UniteFxAggregate |
| `{27384E53-9860-0AC3-9519-C60EBCAA2C71}` | UniteFx (capture / alt) |

## Build

Requires **MSVC** (VS 2022+) and **Windows 10/11 SDK**.

```powershell
msbuild UniteFx.vcxproj /p:Configuration=Release /p:Platform=x64
```

Output: `build\bin\Release\UniteFx.dll`

Also build tools (from `Install.ps1` or manually with `cl` after `vcvars64`).

## Install (admin)

1. Enable mic **audio enhancements** (Sound properties → Advanced → “Enable audio enhancements”).
2. Register + attach:

```powershell
.\Install.ps1 install 0
```

Or, if COM is already registered:

```powershell
.\build\bin\Release\EndpointAttach.exe install 0
```

`EndpointAttach` preflights `CoCreate(0AC3)` and writes CompositeFX **13/15** as `0AC3` + OEM (e.g. Realtek) so the mic graph is not left broken.

## Verify

```powershell
.\build\bin\Release\CaptureHold.exe 0
# other window:
.\build\bin\Release\InjectTest.exe 0 sine
```

Log: `%ProgramData%\Leppsoft\UniteFx\UniteFx.log`

## Uninstall

```powershell
.\Install.ps1 uninstall 0
# or
.\build\bin\Release\EndpointAttach.exe uninstall 0
```

## License

MIT — see [LICENSE](LICENSE).
