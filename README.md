# GöyAlma Speech to Text

Azərbaycan dilində lokal diktə. Apple silicon (macOS 14+) və AVX2 dəstəkli x64 kompüterlər (Windows 10 2004 və ya daha yeni versiya, Windows 11) üçün.

## Windows

[Buraxılışlardan](https://github.com/JamalJavadov/goyalma-stt/releases) Windows-Setup.exe faylını endir və aç. Quraşdırıcı imzasızdır, Windows xəbərdarlıq göstərə bilər. SHA-256 dəyərini yoxla. Ən azı 8 GB RAM və 2 GB boş disk sahəsi tövsiyə olunur. Proqram cari istifadəçi üçün quraşdırılır.

Kursoru mətn sahəsinə qoy. Saatın yanındakı göy alma ikonuna kliklə (gizli ikonlar menyusuna da bax). Və ya Alt + Space bas. “Dinləyirəm” görünəndə danış. Space, qısayol və ya ikinci kliklə bitir. Başqa proqram Space düyməsini tutursa, ikonla bitir. Mətn hazır olanda qısa bildiriş səsi çalınır və mətn panoya köçürülür. Redaktor avtomatik yazını dəstəkləmirsə, Ctrl+V bas. Sağ kliklə avtomatik yazını söndürə və ya yazını ləğv edə bilərsən. Proqram ilk dəfə açılanda əsas pəncərə görünür. Sonra onu sağ klik → **Ayarlar…** ilə və ya proqramı yenidən açmaqla göstərə bilərsən. Orada qısayolu söndürə və iki düyməsini seçə bilərsən: 1-ci düymə Alt, Ctrl, Shift və ya Win, 2-ci düymə Space, hərf, rəqəm və ya F1–F12. Səs və mətn serverə göndərilmir. Windows-un pano tarixçəsində mətn qala bilər.

## macOS

1. DMG-ni aç, tətbiqi Applications qovluğuna köçür və oradan başlat. Lokal quruluş ad hoc imzalıdır. Apple notariat təsdiqi yoxdur.
2. İlk açılışda əsas pəncərə görünür. **İcazələr** bölməsində Mikrofon və Accessibility üçün **İcazə ver** bas, macOS parametrlərində tətbiqi aktivləşdir. Pəncərəni sonra sağ klik → **Ayarlar…** ilə açırsan. Təkcə panoya kopyalamaq üçün bu icazəni verməyə ehtiyac yoxdur. 1.3.0-dan başlayaraq icazə yeniləmələrdən sonra da qalır. Köhnə versiyadan keçəndə tətbiq köhnə icazəni bir dəfə sıfırlayır və yenidən soruşur.
3. Kursoru mətn sahəsinə qoy, mikrofona sol klik et və ya ⌥ Option + Space bas. İlk dəfə mikrofon icazəsini ver. “Dinləyirəm” görünəndə danış.
4. Space və ya qısayolu bas, ya da işarəyə yenidən klik et. Mətn hazır olanda qısa bildiriş səsi çalınır və mətn sistem panosuna köçürülür. Əvvəlki pano məzmunu əvəz olunur. Tətbiq eyni pəncərəni, fokuslanmış sahəni və seçimi yoxlaya bilirsə, avtomatik yazı üçün ⌘V göndərir. Əks halda özün ⌘V bas. Bəzi redaktorlar avtomatik yapışdırmanı məhdudlaşdırır.

Qısayolu dəyişmək üçün sağ klik et və **Ayarlar…** seç. Orada qısayolu söndürə və iki düyməsini seçə bilərsən: 1-ci düymə ⌥ Option, ⌃ Control, ⌘ Command və ya ⇧ Shift, 2-ci düymə Space, hərf, rəqəm və ya F1–F12. Seçilmiş birləşməni başqa proqram tutursa, pəncərə bunu qırmızı yazı ilə göstərir. Qısayol üçün əlavə icazə lazım deyil.

Yazını silmək üçün dinləmə vaxtı sağ kliklə **Ləğv et** seç. Bir yazı ən çox 10 dəqiqədir. Mac açılanda başlatmaq seçimi sağ klik menyusundadır.

## Privacy and limits

The app processes 16 kHz mono audio in memory. The installed app needs no network, server, account or model download. Space is reserved only while recording. The start shortcut (default ⌥ Option + Space on macOS, Alt + Space on Windows) is a system hot key registered for that one combination. No keyboard stream is captured. The clipboard can be visible to clipboard managers and Universal Clipboard. Avoid dictating secrets. Known secure fields are blocked when accessible. Accessibility permission is optional and powerful. With it enabled, focus checks reduce the risk of pasting elsewhere but cannot make paste atomic. Verify text before sending, especially names, numbers and mixed languages. The explicit command-line audio test below prints its transcript.

## Build on Apple silicon

Use Xcode command line tools, CMake, librsvg (rsvg-convert), Python 3.11+, NumPy and dmgbuild (`pip install dmgbuild`). Allow about 10 GB of free space. Run from a clean checkout.

```sh
bash engine.sh
python3 model.py
bash build.sh
bash package.sh
```

The DMG is in build/. The app includes the converted model. CI compiles and signs a model-free test bundle and tests audio boundaries. To check full inference locally, supply a 16 kHz mono WAV.

```sh
"build/GöyAlma Speech to Text.app/Contents/MacOS/GoyAlmaSTT" --test sample.wav
```

The conversion pins the weights, vocabulary, filter bank and final model by SHA-256. A digest failure stops the build. Remove the affected cached input and retry after checking its source. To uninstall, quit from the menu, remove the app and revoke its permissions.

Every window can be opened with sample values, without touching settings or the microphone. Add a file name to save it as a picture. States: `window`, `window-first`, `window-conflict`, `window-off`, `listening`, `working`, `done`, `copied`, `silent`, `secure`, `menu`. On Windows, `GoyAlmaSTT.exe --preview <folder>` writes all of them.

```sh
"build/GöyAlma Speech to Text.app/Contents/MacOS/GoyAlmaSTT" --preview listening listening.png
```

## Build on Windows x64

Use Visual Studio 2022 with Desktop development with C++, CMake, PowerShell 7, Python 3.11+ with NumPy and Unicode NSIS 3. Run the following from the repository root. The model conversion must produce the exact pinned digest in both clients.

```powershell
./windows/build.ps1
python model.py
$nsis = "${env:ProgramFiles(x86)}\NSIS"
python windows/make_nsis_lang.py $nsis build/lang
& "$nsis\makensis.exe" -INPUTCHARSET UTF8 windows/installer.nsi
```

The output is in build/. The app uses CPU inference. Run the installed executable with --verify-model to check model integrity and perform synthetic inference without capturing the microphone. The installer supports silent installation with /S. Quit from the tray before updating or uninstalling.

## Credits

- [Whisper Turbo AZ](https://huggingface.co/hasan0v/whisper-turbo-az) by hasan0v, based on LocalDoc, Apache 2.0. Converted from FP32 safetensors to FP16 GGML.
- [Whisper](https://github.com/openai/whisper) by OpenAI, MIT. Shared tokenizer and mel filters from [the Turbo GGML conversion](https://huggingface.co/ggerganov/whisper.cpp).
- [whisper.cpp](https://github.com/ggml-org/whisper.cpp) by the ggml authors, MIT. Statically linked with Metal and Accelerate.
- GöyAlma application code is MIT licensed. Model weights and installers are excluded from Git.
