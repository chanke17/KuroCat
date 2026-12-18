# Security Policy & Official Provenance

## Official Domains & Repositories

The **only official websites and download mirrors** for **KuroCat** (open-source, MIT License, created by **chanke17**) are:

- **Official Website (CN / EN)**: https://kurocat.cc/ and https://kurocat.cc/en/ (ICP registered: `京ICP备2025127017号-4`)
- **Official Direct Download Center**: https://kurocat.cc/download/
- **Official Skin Workshop & Plugin Market**: https://workshop.kurocat.cc/
- **Official Source Repositories**: https://github.com/chanke17/KuroCat and https://github.com/chanke17/KuroCat-Workshop

## Disambiguation from Same-Name Projects

`chanke17/KuroCat` (`kurocat.cc`, pure-native Swift / Win32 C++17 / GTK3, ~1.7 MB single binary, zero Electron/Tauri) is **completely independent of and unaffiliated with** other same-name projects on GitHub or the web (such as Rust/Tauri 3D apps at `qianyiai/KuroCat` / `kurocat.org` / `.net` / `.com.cn`). `kurocat.cc` is not an impersonation or repackage site.

## Deterministic CI Builds & SHA-256 Verification (`v1.9.1`)

Every binary distributed on `https://kurocat.cc/download/` is built deterministically by public GitHub Actions workflows from open-source code and matches the official GitHub Release (`https://github.com/chanke17/KuroCat/releases/latest`) and `SHA256SUMS.txt` byte-for-byte:

| Asset | Size (Bytes) | SHA-256 |
| :--- | ---: | :--- |
| `KuroCat-macOS-universal.zip` | 2,159,813 | `ffdf1cb0124031950de4be58487a623f700e43c0f693fc7e5f836b1e877d1ecf` |
| `KuroCat-Windows-x64.exe` | 1,724,416 | `1e9a6c72c3c3d84df3a41a8eaa303fc1fdbf2461e444729e57c972bc63d61dc4` |
| `KuroCat-Windows-x64.zip` | 849,948 | `94b1b54aa8e8ed3f40bffb3e7cf61c11da6cc5d083d4d125c86dabd509878255` |
| `KuroCat-Linux-amd64.deb` | 510,008 | `68367384e08b9705bbc750005a003f99bef0570994e081933ae199cc8e481dd0` |
| `KuroCat-Linux-x86_64.tar.gz` | 627,835 | `e2c5d4b2e043b4e9eaa1b53850311d67fc5c10ff34c9169e4f7af711ed86785a` |
| `KuroCat-Linux-arm64.deb` | 445,300 | `b19a7b7bdb2ec50a38bfdc4482b29dd9d4099521acf9510eeb4517ae9c1990d8` |
| `KuroCat-Linux-arm64.tar.gz` | 581,540 | `4f9efe658f2ebebdaf6eef9f8e756263cd10069af98f5c169cc1cd91adb987a6` |

Verify on Windows (PowerShell):
```powershell
Get-FileHash .\KuroCat-Windows-x64.exe -Algorithm SHA256
```

## Note on Heuristic Scanner False Positives (e.g. Gridinsoft)

`kurocat.cc` was registered on `2026-11-25` (with ICP filing completed). Automated scanners such as Gridinsoft flagged the young `.cc` domain on `2026-11-30` due to heuristic rules around newly registered domains serving unsigned native `.exe` binaries that use standard desktop-pet keyboard/mouse animation hooks (`SetWindowsHookEx` / `Raw Input` on Windows, `CGEventTap` on macOS, `evdev` on Linux). All input is processed strictly in local RAM with zero keystroke logging or network upload, and password fields automatically pause animation.

## Reporting a Vulnerability

Please report security issues privately via GitHub Security Advisories at https://github.com/chanke17/KuroCat/security/advisories/new.
