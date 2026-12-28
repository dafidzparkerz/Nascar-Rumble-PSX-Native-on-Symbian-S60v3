# NASCAR Rumble untuk S60v3 (E72, E63) – v1.0

Port native: program gamenya diterjemahkan ke kode ARM, bukan emulator.

## Pasang
1. Pasang `dist/NascarRumble_S60v3.sisx` (Nokia E6: `NascarRumble_E6_640x480.sisx`).
2. Di kartu memori buat folder `Data\rumble`.
3. Salin `Rumble.cdz` (119 MB, dibuat dari disc sendiri: `python3 tools/cdz/pack.py "NASCAR Rumble.bin" Rumble.cdz`) ke `E:\Data\rumble\`. File `NASCAR Rumble.bin` yang asli juga bisa, tapi jauh lebih besar. Cukup salah satu.
4. Buka **NASCAR Rumble** → PLAY GAME.

## Tombol
| Tombol HP | Tombol PS1 | Di balapan |
|---|---|---|
| Panah | D-pad | setir |
| OK, S atau 5 | X | gas (pilih menu) |
| A | Kotak | rem |
| T | R2 | pakai power-up |
| R | R1 | kaca spion (tahan) |
| W | L1 | ganti tampilan speedometer |
| Q | L2 | ganti kamera |
| E | Segitiga | kembali di menu |
| D | Bulat | |
| Soft key kiri | Start | pause, lewati film |
| Spasi | | simpan / muat state |
| Tombol panggil | | FPS |

Fungsi tombol PS1 bisa diganti di Game Options → Controller Config. Tombol HP diganti di Key Settings pada launcher.

## Launcher
- **Vibration**: getar saat tabrakan. Tidak jalan kalau charger terpasang atau getar dimatikan di profil HP.
- **Dithering** OFF: lebih cepat. ON: warna lebih halus.
- **3D Reso** AUTO: 320x240, turun sendiri di balapan kalau HP tidak kuat. Bisa dikunci ke 320, 256 atau 192. Tulisan dan speedometer tetap tajam.

Game dibatasi 30 gambar per detik. Kecepatan balapan tetap benar walau FPS turun.

## Simpanan
Game Options → Load and Save → MEMORY CARD. Isinya ada di `Data\rumble\card`, state di `Data\rumble\states`. State hanya cocok dengan versi program yang membuatnya.

## Perubahan v1.0
- Isinya sama dengan v0.4.

## Perubahan v0.4
- Potongan hijau, biru atau hitam di mobil dan bintik hijau di lintasan (muncul di v0.3) sudah hilang.
- Balapan lebih ringan: cat mengkilap, asap, bayangan, dan poligon di tepi layar.

## Perubahan v0.3
- Film pembuka tidak lagi tersendat (sebabnya suara film yang terlambat dilayani).
- Balapan lebih ringan. Mobil lawan memakai model sederhana lebih cepat, dan tekstur kecil sedikit lebih kasar.

## Belum bisa
Mode 2 Players: butuh dua stik.

## Kalau ada masalah
Kirim `Data\rumble\log.txt` (dan `crash.txt` kalau ada).
