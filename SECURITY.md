# Security Policy & Official Provenance

## Official Domains & Repositories

The **only official websites and download mirrors** for **KuroCat** (open-source, MIT License, created by **chanke17**) are:

- **Official Website (CN / EN)**: https://kurocat.cc/ and https://kurocat.cc/en/ (ICP registered: `京ICP备2025127017号-4`)
- **Official Direct Download Center**: https://kurocat.cc/download/
- **Official Skin Workshop & Plugin Market**: https://workshop.kurocat.cc/
- **Official Source Repositories**: https://github.com/chanke17/KuroCat and https://github.com/chanke17/KuroCat-Workshop

## Disambiguation from Same-Name Projects

| Domain / Repository | Project & Architecture | Trust Status |
| :--- | :--- | :--- |
| **`kurocat.cc`** / **`workshop.kurocat.cc`** / **`chanke17/KuroCat`** | **This project (official pure-native original)**: Swift / Win32 GDI+ C++ / GTK3 Cairo (`~1.6–2.1 MB`, zero Electron/Tauri, MIT, ICP `京ICP备2025127017号-4`) | Official & Safe (verify `SHA256SUMS.txt`) |
| `kurocat.org` / `qianyiai/KuroCat` | Independent same-name project (Rust + Tauri v2) | Completely unaffiliated (no fork or ownership relation) |
| `kurocat.net` | **High-risk unfiled copycat site** | **DO NOT DOWNLOAD** — unrelated to KuroCat |

## Official Release Builds & SHA-256 Verification (`v1.10.0`)

Every release binary matches the official GitHub Release (`https://github.com/chanke17/KuroCat/releases/tag/v1.10.0`) and `SHA256SUMS.txt` byte-for-byte. For `v1.10.0` (commit `36de899`), all 6 Windows & Linux assets were compiled on public GitHub Actions (`run #51075929045`); due to GitHub `macos-latest` arm64 runner capacity timeouts, `KuroCat-macOS-universal.zip` was built locally from the exact `v1.10.0` tag commit using the identical `.github/workflows/build.yml` + `./build.sh` flow and signed with the same stable `KuroCat Code Signing` certificate:

| Asset | Size (Bytes) | SHA-256 |
| :--- | ---: | :--- |
| `KuroCat-macOS-universal.zip` | 2,209,039 | `e73bd87c2dab677e4cf760d37a84b6835ffddb33e6af7204569a155a58bf762a` |
| `KuroCat-Windows-x64.exe` | 1,772,032 | `1fa880ecb6f641f0ee297c0a9aff52f9f026106393dba5f19e73f53a99dc8baa` |
| `KuroCat-Windows-x64.zip` | 873,492 | `9cd12997178128d1f5a35f8cf4d4da94ad1a1cbb8f43afdd6cb4c4dba4514210` |
| `KuroCat-Linux-amd64.deb` | 525,116 | `4d6509ac0feffc3571ba20ccde90eafbcc0f7e3117802c810c8cfad427defd8e` |
| `KuroCat-Linux-x86_64.tar.gz` | 648,900 | `3dec4fdea1a93726699a2eddbaec1a888c02b741c8a7d8c6604bb61c046726e7` |
| `KuroCat-Linux-arm64.deb` | 458,728 | `db1dc76a73803c077722787d14769382162cbef42cf270bc674d4f158e68be90` |
| `KuroCat-Linux-arm64.tar.gz` | 598,399 | `d442ac7d8e064474de6ae8482973740146794a62b1947c9bccbd6c92b7124497` |

Verify on Windows (PowerShell):
```powershell
Get-FileHash .\KuroCat-Windows-x64.exe -Algorithm SHA256
```

## Note on Heuristic Scanner False Positives (e.g. Gridinsoft)

`kurocat.cc` was registered on `2026-11-25` (with ICP filing completed). Automated scanners such as Gridinsoft flagged the young `.cc` domain on `2026-11-30` due to heuristic rules around newly registered domains serving unsigned native `.exe` binaries that use standard desktop-pet keyboard/mouse animation hooks (`SetWindowsHookEx` / `Raw Input` on Windows, `CGEventTap` on macOS, `evdev` on Linux). All input is processed strictly in local RAM with zero keystroke logging or network upload, and password fields automatically pause animation.

## Reporting a Vulnerability

Please report security issues privately via GitHub Security Advisories at https://github.com/chanke17/KuroCat/security/advisories/new.
