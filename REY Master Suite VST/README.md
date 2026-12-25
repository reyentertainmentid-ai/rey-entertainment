# REY Master Suite VST3 (tahap 1 + 2)

Plugin VST3 untuk FL Studio (Windows). Tampilannya memakai ulang UI web REY Master Suite (`ui/index.html`), mesin suaranya ditulis ulang di C++ (JUCE).

## Tahap 4 (baru)
- Noise Reduction (mode kedua Gate: 8 band + LEARN NOISE), Reverb (4 mode, konvolusi), meter Loudness (LUFS/LRA/True Peak, dihitung di keluaran akhir)
- Semua modul sekarang punya mesin suara
- MIDI: CC105 = ON/OFF modul yang terbuka. MIDI & meter loudness hanya aktif di instance yang jendelanya sedang terbuka.

## Tahap 3
- De-Esser, Multiband (4 pita, crossover LR4), Chorus (4 mode), Delay (3 mode, tail 6 detik)
- Sisa "segera hadir": Noise Reduction (mode kedua Gate), Reverb, Loudness

## Controller MIDI
- Plugin menerima MIDI CC dari host. CC 109-120 membuka modul 01-12, CC 21-25 (K2-K6) mengatur knob modul yang terbuka (sama seperti versi web, termasuk pickup).
- Di FL Studio: buka pengaturan plugin (ikon roda gigi) -> bagian MIDI -> pilih Input port yang sama dengan port controller Master Suite. Pakai port terpisah dari keyboard biasa.

## Tahap 2
- Noise Gate (mode Gate), Saturation (5 gaya, Punish, oversampling 4x), Air & Presence, Stereo Imager (Width + Mono Bass)
- Noise Reduction (mode kedua Gate), De-Esser, Multiband, Chorus, Delay, Reverb, Loudness: masih "segera hadir"
- Saturation dan Air menambah latency tetap 38 sampel (dilaporkan ke FL Studio, waktu tidak bergeser saat ON/OFF)

## Sudah ada di tahap 1
- EQ 8 band (Bell, Low/High Shelf, Low/High Cut, Notch), kurva dan analyzer
- Compressor, Limiter (lookahead 2 ms, latency dilaporkan ke host)
- Meter master (peak, RMS), spektrum
- Semua knob bisa diotomasi di FL Studio, pengaturan tersimpan bersama project

Modul lain (Gate, De-Esser, Multiband, Saturation, Air, Chorus, Imager, Delay, Reverb, Loudness) tampil sebagai "segera hadir" dan menyusul per tahap.

## Cara build (tanpa instal apa pun di komputer)
1. Unggah folder `REY Master Suite VST` dan folder `.github` ke akar repositori.
2. Buka tab **Actions** di GitHub, pilih **Build REY Master Suite VST3**, klik **Run workflow**.
3. Setelah selesai (sekitar 10-15 menit pertama kali), unduh artifact **REY-Master-Suite-VST3**.
4. Salin folder `REY Master Suite.vst3` ke `C:\Program Files\Common Files\VST3`.
5. Di FL Studio: Options > Manage plugins > Find installed plugins, lalu pasang di slot mixer.

Butuh Microsoft WebView2 Runtime (sudah ada di Windows 11 dan Windows 10 yang diperbarui).

## Struktur
- `ui/index.html`: UI (dibuat dari web app oleh `tools/make_ui.py`; jangan diubah manual, ubah sumbernya lalu buat ulang)
- `Source/Dsp.h`: EQ, Compressor, Limiter
- `Source/Params.h`: daftar parameter (ID harus sama dengan yang dikirim UI)
- `Source/PluginProcessor.*`: pemrosesan audio
- `Source/PluginEditor.*`: jendela WebView dan jembatan UI-C++
