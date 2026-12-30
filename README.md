# KILL EFEK RAWA RONTOK 3.0
Created by Rawarontek

**Paket ini berisi source code. File ASI belum dibuat dan kode belum pernah dikompilasi atau diuji di game.**

## Build (Windows)
1. Pasang Visual Studio 2022 (Desktop development with C++, termasuk CMake) dan Git.
2. Buka "Developer Command Prompt", jalankan `build.bat` (butuh internet: Dear ImGui 1.91.5, MinHook 1.3.3).

## Instalasi
Salin ke folder GTA SA 1.0 US:
- `build\Release\KillEfekRawaRontok.asi`
- folder `RawaRontok`
- ASI Loader (mis. Ultimate ASI Loader) jika belum ada.

Menu: CTRL+K, /kefek, /rawarontek, /killeffects. Esc menutup.

## Keterbatasan
- Efek adalah overlay 2D hasil proyeksi 3D: tidak terhalang tembok/karakter.
- Karakter terangkat berupa figur hologram, bukan salinan model ped.
- "Hanya kill saya" memakai penyerang terakhir di memori. Di SA-MP sinkronisasi bisa membuatnya tidak terpicu; matikan opsi itu (semua kematian di sekitar memicu efek).
- Perintah chat dibaca dari ketikan. CTRL+K lebih andal. Jika chat ditutup tanpa Esc/Enter, ketik ulang dari "/".
- Kursor menu, urutan hook dengan SA-MP, dan mod D3D9 lain perlu diuji. Sebagian server melarang mod ASI: cek aturan server.
- Hanya exe 1.0 US; versi lain membuat plugin tidak aktif.
