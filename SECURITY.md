# Security Policy & Official Provenance

## Official Domains & Repositories

The **only official websites and download mirrors** for **KuroCat** (open-source, MIT License, created by **chanke17**) are:

- **Official Website (CN / EN)**: https://kurocat.cc/ and https://kurocat.cc/en/ (ICP registered: `京ICP备2025127017号-4`)
- **Official Direct Download Center**: https://kurocat.cc/download/
- **Official Skin Workshop & Plugin Market**: https://workshop.kurocat.cc/
- **Official Source Repositories**: https://github.com/chanke17/KuroCat and https://github.com/chanke17/KuroCat-Workshop

## Disambiguation from Same-Name Projects

`chanke17/KuroCat` (`kurocat.cc`, pure-native Swift / Win32 C++17 / GTK3, ~1.7 MB single binary, zero Electron/Tauri) is **completely independent of and unaffiliated with** other same-name projects on GitHub or the web (such as Rust/Tauri 3D apps at `qianyiai/KuroCat` / `kurocat.org` / `.net` / `.com.cn`). `kurocat.cc` is not an impersonation or repackage site.

## Deterministic CI Builds & SHA-256 Verification (`v1.8.3`)

Every binary distributed on `https://kurocat.cc/download/` is built deterministically by public GitHub Actions workflows from open-source code and matches the official GitHub Release (`https://github.com/chanke17/KuroCat/releases/latest`) and `SHA256SUMS.txt` byte-for-byte:

| Asset | Size (Bytes) | SHA-256 |
| :--- | ---: | :--- |
| `KuroCat-macOS-universal.zip` | 2,124,252 | `f5ce112130f1ba6ec4af09a5d4d364a185566827d13ef8ae0aa1b421f62c348a` |
| `KuroCat-Windows-x64.exe` | 1,763,328 | `e8e2d9ef0ed8a115e0c885201fe6939aa00e2018a6ef07989aad6a929baeb4ae` |
| `KuroCat-Linux-amd64.deb` | 487,512 | `8d2a9465bd45ef8322cfa536603f01fec40458f86385d904d3d93321c71f720d` |
| `KuroCat-Linux-x86_64.tar.gz` | 604,635 | `37144bf21e8d7ea7de7813fe9396d762fbae76d637f70429e619786809effdb5` |
| `KuroCat-Linux-arm64.deb` | 424,252 | `5ef113a23b5da4a7ad7a7aa3b282c683301600968a8f715612d1baa665e66226` |
| `KuroCat-Linux-arm64.tar.gz` | 557,037 | `700fa1a346a4cfa52024396f65fa441de9877ce8027f51703c5a7aeb548042c5` |

Verify on Windows (PowerShell):
```powershell
Get-FileHash .\KuroCat-Windows-x64.exe -Algorithm SHA256
```

## Note on Heuristic Scanner False Positives (e.g. Gridinsoft)

`kurocat.cc` was registered on `2026-11-25` (with ICP filing completed). Automated scanners such as Gridinsoft flagged the young `.cc` domain on `2026-11-30` due to heuristic rules around newly registered domains serving unsigned native `.exe` binaries that use standard desktop-pet keyboard/mouse animation hooks (`SetWindowsHookEx` / `Raw Input` on Windows, `CGEventTap` on macOS, `evdev` on Linux). All input is processed strictly in local RAM with zero keystroke logging or network upload, and password fields automatically pause animation.

## Reporting a Vulnerability

Please report security issues privately via GitHub Security Advisories at https://github.com/chanke17/KuroCat/security/advisories/new.
