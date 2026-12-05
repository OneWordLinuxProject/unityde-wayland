# Final QA & Türkçe Raporu (kısmi / dürüst durum)

## Doğrulananlar
- Derleme: 5 modül `-Wall -Wextra` ile temiz derlendi (nux-wayland, bamf-wayland, settings-indicators, unity-shell, compositor-core); `wlr_bridge.c` içindeki kullanılmayan `LockNewSurface` hatası düzeltildi.
- Birim testleri geçti: nux-wayland, bamf matcher, `test_settings_unit` (Türkçe gösterge testi dahil), `test_shell_unit` (Türkçe yerelleştirme + ayar simgesi eşleştirme testi dahil), `test_wm_unit`.
- ASan+UBSan altında derleme ve `--smoke-stress-qa`: Expo/Spread, Dash (5 kapsam)/HUD/Alt+F2, gösterge menüleri/masaüstü sağ tık, LockScreen kilit+PAM açma döngüleri çökmeden tamamlandı.
- GDM3: `install-gdm3-session.sh --dry-run` ve `--destdir` hazırlığı çalıştı; `.desktop` doğrulaması `DesktopNames` anahtarında `desktop-file-validate` hatası veriyor (aşağıda).

## Doğrulanmayanlar / açık sorunlar
- 20 pencere aç/kapa döngüsü: `test_nested_client --stress-cycles 20` çıktısında "[PASS] Completed 20 ..." satırı görülmedi; `bamfdaemon-wayland` "compositor lacks zwlr_foreign_toplevel_manager_v1" hatası logluyor. Neden henüz bulunamadı, bu test KANITLANMADI.
- Türkçe canlı ekran görüntüsü (`--smoke-turkish-demo`) ALINMADI; dişli simge eşleşmesi yalnızca birim testiyle doğrulandı, ekranda doğrulanmadı.
- `session/unity7-wayland.desktop`: `DesktopNames` anahtarı `desktop-file-validate` tarafından hata olarak işaretleniyor (GDM için standart anahtar; doğrulayıcı uyarısı olarak kabul edildi, gerçek GDM'de denenmedi).
- Gerçek GDM3 kurulumu yapılmadı: `sudo ./install-gdm3-session.sh`.
