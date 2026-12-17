# Security Policy & Official Provenance

## Official Domains & Repositories

The **only official websites and download mirrors** for **KuroCat** (open-source, MIT License, created by **chanke17**) are:

- **Official Website (CN / EN)**: https://kurocat.cc/ and https://kurocat.cc/en/ (ICP registered: `京ICP备2025127017号-4`)
- **Official Direct Download Center**: https://kurocat.cc/download/
- **Official Skin Workshop & Plugin Market**: https://workshop.kurocat.cc/
- **Official Source Repositories**: https://github.com/chanke17/KuroCat and https://github.com/chanke17/KuroCat-Workshop

## Disambiguation from Same-Name Projects

`chanke17/KuroCat` (`kurocat.cc`, pure-native Swift / Win32 C++17 / GTK3, ~1.7 MB single binary, zero Electron/Tauri) is **completely independent of and unaffiliated with** other same-name projects on GitHub or the web (such as Rust/Tauri 3D apps at `qianyiai/KuroCat` / `kurocat.org` / `.net` / `.com.cn`). `kurocat.cc` is not an impersonation or repackage site.

## Deterministic CI Builds & SHA-256 Verification (`v1.8.4`)

Every binary distributed on `https://kurocat.cc/download/` is built deterministically by public GitHub Actions workflows from open-source code and matches the official GitHub Release (`https://github.com/chanke17/KuroCat/releases/latest`) and `SHA256SUMS.txt` byte-for-byte:

| Asset | Size (Bytes) | SHA-256 |
| :--- | ---: | :--- |
| `KuroCat-macOS-universal.zip` | 2,145,973 | `6d4c248eb08f903fe381900098cd1314f0061451c51565d415e6f8e0e61b00d7` |
| `KuroCat-Windows-x64.exe` | 1,783,808 | `6e8f822355490190e32a727d57d99274c8be1d0f2ede97336cb4357f61393010` |
| `KuroCat-Linux-amd64.deb` | 495,264 | `bad36e4639aea93131e584d0b1dcfe1dacfe02db4ee007fd47a091423e356a2d` |
| `KuroCat-Linux-x86_64.tar.gz` | 612,573 | `9c3103e0ed39f7987e2d6ba411e55d2f4b23c97da5e952d3b9b2e268180accba` |
| `KuroCat-Linux-arm64.deb` | 430,888 | `31b5c322c56b9d082a2635d7c437d1c6d4fd5060f41be9c6b27281db5b55ba89` |
| `KuroCat-Linux-arm64.tar.gz` | 565,901 | `d4f6833c090deac601e000e528342311b9a89f2438c407efafe2c41d3044f62d` |

Verify on Windows (PowerShell):
```powershell
Get-FileHash .\KuroCat-Windows-x64.exe -Algorithm SHA256
```

## Note on Heuristic Scanner False Positives (e.g. Gridinsoft)

`kurocat.cc` was registered on `2026-11-25` (with ICP filing completed). Automated scanners such as Gridinsoft flagged the young `.cc` domain on `2026-11-30` due to heuristic rules around newly registered domains serving unsigned native `.exe` binaries that use standard desktop-pet keyboard/mouse animation hooks (`SetWindowsHookEx` / `Raw Input` on Windows, `CGEventTap` on macOS, `evdev` on Linux). All input is processed strictly in local RAM with zero keystroke logging or network upload, and password fields automatically pause animation.

## Reporting a Vulnerability

Please report security issues privately via GitHub Security Advisories at https://github.com/chanke17/KuroCat/security/advisories/new.
