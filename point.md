# DeAI Master - Plugin Audio Mastering Otomatis untuk FL Studio

## Ringkasan Proyek
Plugin VST3 mastering otomatis untuk FL Studio agar musik hasil generator AI (Suno/Udio dll.) terdengar lebih natural dan profesional. Satu tombol Analyze mengatur seluruh rantai efek otomatis.

## Status Terakhir
(2026-12-12) Kode sumber versi 0.1.0 selesai ditulis (JUCE 8.0.6, C++17). Lolos cek sintaks (g++ -fsyntax-only) dan uji logika limiter + biquad secara terpisah. BELUM dikompilasi menjadi .vst3 dan BELUM diuji di FL Studio.

## Keputusan Penting
- Pengguna ingin hasil seperti plugin profesional dengan proses otomatis -> format dipilih: plugin VST3 (kode sumber JUCE/C++).
- Build Windows lewat GitHub Actions (tanpa instal di PC) atau CMake + Visual Studio lokal.
- UI plugin berbahasa Inggris; dokumentasi berbahasa Indonesia.
- Analisis otomatis memakai aturan heuristik (bukan model terlatih); angka referensi harus disetel dengan telinga.

## Progress Selesai
- Rancangan rantai efek.
- DSPUtils.h (biquad RBJ, helper dB).
- PluginProcessor (14 parameter + bypass, rantai efek lengkap, analisis otomatis, meter).
- PluginEditor (14 knob, tombol Analyze, bypass, meter peak/LUFS/GR).
- CMakeLists.txt, workflow GitHub Actions (Windows), README.
- Uji: sintaks bersih; limiter tidak melewati ceiling; EQ peak -6 dB akurat.

## Tugas Berikutnya
- Pengguna build via GitHub Actions / lokal dan melaporkan error bila ada.
- Uji di FL Studio dengan lagu AI nyata; setel angka heuristik (referensi presence/air, ambang width, transient).
- Pertimbangkan: true-peak limiter, preset genre, build macOS (AU/VST3), tampilan spektrum.

## Kendala dan Solusi
### Kendala
- Lingkungan chat tidak bisa membuat .vst3 Windows (tidak ada Windows/CMake).
- "Rasa AI" tidak bisa dihapus total oleh satu proses; hasil bergantung pada lagu.
### Solusi
- Kode + workflow GitHub Actions agar .vst3 dibangun otomatis di server Windows.
- Parameter bisa diatur manual dan Analyze bisa diulang.

## File yang Digunakan
- DeAIMaster/CMakeLists.txt
- DeAIMaster/Source/DSPUtils.h
- DeAIMaster/Source/PluginProcessor.h / .cpp
- DeAIMaster/Source/PluginEditor.h / .cpp
- DeAIMaster/.github/workflows/build.yml
- DeAIMaster/README.md
- point.md

## Prompt Penting
- "buatkan plugin audio mastering otomatis agar tidak terdengar musik AI, untuk FL Studio"
- "saya ingin seperti plugin profesional dan di-generate otomatis"

## Informasi Teknis
- Framework: JUCE 8.0.6 (FetchContent), C++17, format VST3, stereo only.
- Parameter (id): inGain, harshFreq, deHarsh, deAir, lpFreq, warmth, width, bassMono, transient, saturation, glue, makeup, target, ceiling, bypass.
- Rantai: HPF 25 Hz -> warmth shelf 140 Hz -> dynamic EQ (4 kHz dan 11 kHz) -> LP 24 dB/oct -> M/S (bass mono + width) -> transient shaper -> saturasi 2x oversampling -> glue comp (threshold relatif level rata-rata) -> makeup -> limiter lookahead 2 ms (latensi dilaporkan ke host).
- Default: target -14 LUFS, ceiling -1 dB, lpFreq 18 kHz, bassMono 100 Hz.
- Analisis: 20 detik sinyal di atas gate -60 dBFS; ukur energi band 120 Hz/1k/4k/11k, rasio side/mid, crest factor, LUFS pasca-rantai.
- Output build: build/DeAIMaster_artefacts/Release/VST3/DeAI Master.vst3

## Riwayat Perubahan
- 2026-12-12: proyek dimulai; kode sumber v0.1.0 ditulis; cek sintaks + uji limiter/EQ; README dan point.md diperbarui.
