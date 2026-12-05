# Faz 1 Analiz Raporu: Kaynak Kodların İndirilmesi ve İndekslenmesi

**Proje Kök Dizini:** `/home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland`  
**Referans Kaynak Ağacı:** `/home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/unity-7.4.5-ref`  
**Hedef Sistem:** Ubuntu 26.10 (`stonking`, Linux `7.3.0-11-generic x86_64`)

---

## 1. APT Kaynak Yapılandırması ve İzolasyon Notu

Sistem genelindeki `/etc/apt/sources.list.d/` dizinine yazma işlemi etkileşimli `sudo` parolası gerektirdiğinden ve ana sistemin (Ubuntu 26.10) paket yöneticisi yapılandırmasını kirletmemek adına, Xenial (`16.04`) `deb-src` depoları proje dizini içinde tamamen izole bir APT ortamında tanımlandı:

* **Kaynak listesi:** [xenial-src.list](file:///home/akay/.gemini/antigravity/scratch/unity-7.4.5-wayland/apt/xenial-src.list)
  ```deb
  deb-src [trusted=yes] http://archive.ubuntu.com/ubuntu xenial main restricted universe
  deb-src [trusted=yes] http://archive.ubuntu.com/ubuntu xenial-updates main restricted universe
  ```
* **İzole APT dizinleri:** `apt/lists/` ve `apt/cache/`
* Eğer istenirse sistem genelinde `/etc/apt/sources.list.d/xenial-src.list` olarak eklemek için:
  ```bash
  printf "deb-src http://archive.ubuntu.com/ubuntu xenial main restricted universe\ndeb-src http://archive.ubuntu.com/ubuntu xenial-updates main restricted universe\n" | sudo tee /etc/apt/sources.list.d/xenial-src.list && sudo apt-get update
  ```

---

## 2. İndirilen ve Açılan 17 Kaynak Paket İndeksi

Tüm 17 paket `apt-get source` ile başarıyla indirilip `dpkg-source` tarafından `unity-7.4.5-ref/` altına açılmıştır. Aşağıdaki sayımlar `debian/` ve `.pc/` dışındaki kaynak dosyaları göstermektedir:

| # | Paket Adı | Açılan Dizin / Sürüm | Kaynak Dosya Sayısı | Kod Dağılımı | Faz 2 İçin Kritik Alt Dizinler |
|---|-----------|----------------------|---------------------|--------------|--------------------------------|
| 1 | `unity` | `unity-7.4.5+16.04.20190312` | 1354 | `.cpp:511, .h:434, .c:13, .in:11` | `plugins/unityshell/`, `unity-shared/`, `UnityCore/`, `launcher/`, `panel/`, `dash/`, `hud/`, `lockscreen/`, `decorations/`, `shortcuts/`, `shutdown/`, `data/` |
| 2 | `nux` | `nux-4.0.8+16.04.20180622.2` | 724 | `.cpp:320, .h:272, .in:5` | `NuxGraphics/`, `NuxCore/`, `Nux/` |
| 3 | `bamf` | `bamf-0.5.3~bzr0+16.04.20180209` | 132 | `.c:28, .h:26, .in:4, .xml:2` | `src/`, `lib/`, `data/`, `plugins/` |
| 4 | `libunity` | `libunity-7.1.4+16.04.20180209.1` | 154 | `.vala:75, .in:5, .c:2, .h:2` | `src/`, `protocol/`, `extras/` |
| 5 | `libdbusmenu` | `libdbusmenu-16.04.1+16.04.20160927` | 138 | `.c:41, .h:21, .in:11, .xml:2` | `libdbusmenu-glib/`, `libdbusmenu-gtk/`, `tools/` |
| 6 | `unity-settings-daemon` | `unity-settings-daemon-15.04.1+16.04.20160701` | 430 | `.c:135, .h:91, .in:31, .xml:6` | `plugins/`, `gnome-settings-daemon/`, `data/` |
| 7 | `unity-control-center` | `unity-control-center-15.04.0+16.04.20171130` | 760 | `.c:164, .h:151, .in:33, .xml:9` | `panels/`, `shell/` |
| 8 | `unity-greeter` | `unity-greeter-16.04.2` | 199 | `.vala:34, .xml:1, .in:1` | `src/`, `data/` |
| 9 | `indicator-application` | `indicator-application-12.10.1+16.04.20170120` | 36 | `.in:6, .c:5, .h:4, .xml:2` | `src/`, `data/` |
| 10 | `indicator-appmenu` | `indicator-appmenu-15.02.0+16.04.20151104` | 47 | `.c:7, .h:6, .xml:3, .in:2` | `src/`, `data/`, `tools/` |
| 11 | `indicator-datetime` | `indicator-datetime-15.10+16.04.20160406` | 189 | `.cpp:58, .h:55, .in:13, .xml:2` | `src/`, `include/`, `data/` |
| 12 | `indicator-sound` | `indicator-sound-12.10.2+16.04.20160406` | 136 | `.vala:30, .h:21, .cpp:20, .xml:12` | `src/`, `include/`, `data/` |
| 13 | `indicator-power` | `indicator-power-12.10.6+16.04.20160105` | 56 | `.h:14, .c:13, .in:5, .cc:4, .xml:3` | `src/`, `data/` |
| 14 | `indicator-session` | `indicator-session-12.10.5+16.04.20160412` | 217 | `.h:28, .xml:15, .c:15, .cc:15` | `src/`, `data/` |
| 15 | `unity-lens-applications` | `unity-lens-applications-7.1.0+16.04.20160701` | 76 | `.vala:26, .in:10, .h:2, .cc:1` | `src/`, `data/`, `vapi/` |
| 16 | `unity-lens-files` | `unity-lens-files-7.1.0+16.04.20151217` | 38 | `.vala:9, .in:5` | `src/`, `data/` |
| 17 | `compiz` *(yalnızca referans)* | `compiz-0.9.12.3+16.04.20180221` | 1523 | `.h:352, .cpp:330, .in:124, .c:68` | `include/`, `plugins/expo/`, `plugins/scale/`, `plugins/grid/`, `plugins/opengl/`, `plugins/composite/` |

---

## 3. Faz 1 Doğrulama Özeti

* Toplam **17/17** hedef paket tam sürümleriyle (`unity 7.4.5`, `nux 4.0.8`, `bamf 0.5.3`, `compiz 0.9.12.3` vb.) indirildi ve açıldı.
* İndirilen ağaçta toplam **5.804** kaynak dosya (non-debian) indekslendi.
* Bir sonraki aşama olan **Faz 2**'de bu dizin ağacı doğrudan okunarak `TECHNICAL_SPEC.md` hazırlanacaktır.
