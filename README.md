# DeAI Master — plugin mastering otomatis untuk FL Studio (VST3)

Plugin mastering untuk musik hasil generator AI (Suno/Udio dan sejenisnya). Satu tombol **ANALYZE & AUTO-MASTER** menganalisis lagu lalu mengatur seluruh rantai efek secara otomatis. Semua knob tetap bisa diubah manual.

## Rantai efek
1. Input gain + high-pass 25 Hz
2. Warmth (low shelf 140 Hz)
3. De-Harsh dan De-Air: EQ dinamis yang hanya meredam area 3-7 kHz dan ~11 kHz saat terlalu menonjol
4. Low-pass 24 dB/oct (buang artefak codec di atas ~16-18 kHz)
5. Bass Mono + Stereo Width (mid/side)
6. Transient shaper
7. Saturasi tape/tube (oversampling 2x)
8. Glue compressor (otomatis menyesuaikan level lagu)
9. Makeup gain menuju Target LUFS
10. Limiter lookahead (ceiling bawaan -1 dB) + meter peak/LUFS

Latensi dilaporkan otomatis ke FL Studio (kompensasi delay aktif).

## Cara mendapatkan file .vst3 (pilih salah satu)

### A. Lewat GitHub (tanpa install apa pun di PC)
1. Buat repository baru di github.com, unggah seluruh isi folder ini (termasuk folder `.github`).
2. Buka tab **Actions**. Build Windows berjalan otomatis (sekitar 5-10 menit).
3. Setelah hijau, buka run tersebut, unduh artifact **DeAIMaster-VST3-Windows**.

### B. Build di PC Windows
1. Pasang Visual Studio 2022 (workload "Desktop development with C++"), CMake, dan Git.
2. Di folder ini jalankan:
   ```
   cmake -B build
   cmake --build build --config Release
   ```
3. Hasil: `build\DeAIMaster_artefacts\Release\VST3\DeAI Master.vst3`

## Pemasangan di FL Studio
1. Salin `DeAI Master.vst3` ke `C:\Program Files\Common Files\VST3\`.
2. FL Studio: **Options > Manage plugins > Find installed plugins**.
3. Pasang di slot **terakhir** pada Master mixer.

## Cara pakai
1. Mainkan bagian lagu yang paling keras (chorus), tekan **ANALYZE & AUTO-MASTER**.
2. Setelah 20 detik sinyal (atau tekan STOP & APPLY), parameter diatur otomatis.
3. Cek dengan telinga. Ulangi Analyze bila perlu (gain menyesuaikan Target LUFS).
4. Saat export, pasang plugin ini di Master dan render seperti biasa.

## Catatan jujur
- Aturan analisis otomatis bersifat **heuristik**, bukan hasil pelatihan data. Angka referensinya perlu diuji dan disetel pada lagu-lagu nyata.
- Limiter belum mengukur true peak antar-sampel; ceiling -1 dB memberi ruang aman untuk streaming.
- Belum diuji di FL Studio sungguhan: kode lolos cek sintaks terhadap JUCE 8.0.6 dan logika limiter/EQ diuji terpisah.
