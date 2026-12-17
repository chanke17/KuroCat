# Security Policy & Official Provenance

## Official Domains & Repositories

The **only official websites and download mirrors** for **KuroCat** (open-source, MIT License, created by **chanke17**) are:

- **Official Website (CN / EN)**: https://kurocat.cc/ and https://kurocat.cc/en/ (ICP registered: `京ICP备2025127017号-4`)
- **Official Direct Download Center**: https://kurocat.cc/download/
- **Official Skin Workshop & Plugin Market**: https://workshop.kurocat.cc/
- **Official Source Repositories**: https://github.com/chanke17/KuroCat and https://github.com/chanke17/KuroCat-Workshop

## Disambiguation from Same-Name Projects

`chanke17/KuroCat` (`kurocat.cc`, pure-native Swift / Win32 C++17 / GTK3, ~1.7 MB single binary, zero Electron/Tauri) is **completely independent of and unaffiliated with** other same-name projects on GitHub or the web (such as Rust/Tauri 3D apps at `qianyiai/KuroCat` / `kurocat.org` / `.net` / `.com.cn`). `kurocat.cc` is not an impersonation or repackage site.

## Deterministic CI Builds & SHA-256 Verification (`v1.9.0`)

Every binary distributed on `https://kurocat.cc/download/` is built deterministically by public GitHub Actions workflows from open-source code and matches the official GitHub Release (`https://github.com/chanke17/KuroCat/releases/latest`) and `SHA256SUMS.txt` byte-for-byte:

| Asset | Size (Bytes) | SHA-256 |
| :--- | ---: | :--- |
| `KuroCat-macOS-universal.zip` | 2,161,205 | `9aa6503839d483f752916e0dc06f84ba105a4d2d9b8742df7395fe9b25d9cd63` |
| `KuroCat-Windows-x64.exe` | 1,724,416 | `ca864cf31102a7dc67ef0fc71a2914fa59d9d169cf62738f35805ef2a307bd4b` |
| `KuroCat-Windows-x64.zip` | 849,953 | `da60f772595f6ab9cb9489723dc2acc867b58d7f9215ebb420e557b7d9745ca0` |
| `KuroCat-Linux-amd64.deb` | 509,944 | `626d27602679f5f73fadc858f89689645673ccadea7d515bacc93d0b97a9e30c` |
| `KuroCat-Linux-x86_64.tar.gz` | 627,828 | `b843cf061aaaa80915cbd34321c0c2ae5e2750d099c8684be5447cf1f25a64a7` |
| `KuroCat-Linux-arm64.deb` | 445,324 | `c5007c4627a8370b42a545c2eba6beb28d289472ba875b676840be97bf4b030c` |
| `KuroCat-Linux-arm64.tar.gz` | 581,534 | `3a03ae213a25cfe736365c7ab1fe72c37d15fa0dc622c49462712484c9c54beb` |

Verify on Windows (PowerShell):
```powershell
Get-FileHash .\KuroCat-Windows-x64.exe -Algorithm SHA256
```

## Note on Heuristic Scanner False Positives (e.g. Gridinsoft)

`kurocat.cc` was registered on `2026-11-25` (with ICP filing completed). Automated scanners such as Gridinsoft flagged the young `.cc` domain on `2026-11-30` due to heuristic rules around newly registered domains serving unsigned native `.exe` binaries that use standard desktop-pet keyboard/mouse animation hooks (`SetWindowsHookEx` / `Raw Input` on Windows, `CGEventTap` on macOS, `evdev` on Linux). All input is processed strictly in local RAM with zero keystroke logging or network upload, and password fields automatically pause animation.

## Reporting a Vulnerability

Please report security issues privately via GitHub Security Advisories at https://github.com/chanke17/KuroCat/security/advisories/new.
