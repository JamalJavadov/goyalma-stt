# GöyAlma Speech to Text

Azərbaycan dilində lokal diktə. Apple silicon və macOS 14 və ya daha yeni versiya üçün.

## İstifadə

1. DMG-ni aç, tətbiqi Applications qovluğuna köçür və oradan başlat. Lokal quruluş ad hoc imzalıdır. Apple notariat təsdiqi yoxdur.
2. Menyu sətrində mikrofon işarəsinə sağ klik et. Avtomatik yazı üçün **Accessibility icazəsi** seç və macOS parametrlərində tətbiqi aktivləşdir. Təkcə panoya kopyalamaq üçün bu icazəni verməyə ehtiyac yoxdur.
3. Kursoru mətn sahəsinə qoy, mikrofona sol klik et. İlk dəfə mikrofon icazəsini ver. “Dinləyirəm” görünəndə danış.
4. Space bas və ya işarəyə yenidən klik et. Mətn hazır olanda sistem panosuna köçürülür. Əvvəlki pano məzmunu əvəz olunur. Tətbiq eyni pəncərəni, fokuslanmış sahəni və seçimi yoxlaya bilirsə, avtomatik yazı üçün ⌘V göndərir. Əks halda özün ⌘V bas. Bəzi redaktorlar avtomatik yapışdırmanı məhdudlaşdırır.

Yazını silmək üçün dinləmə vaxtı sağ kliklə **Ləğv et** seç. Bir yazı ən çox 10 dəqiqədir. Mac açılanda başlatmaq seçimi sağ klik menyusundadır.

## Privacy and limits

The app processes 16 kHz mono audio in memory. The installed app needs no network, server, account or model download. Space is reserved only while recording. No keyboard stream is captured. The clipboard can be visible to clipboard managers and Universal Clipboard. Avoid dictating secrets. Known secure fields are blocked when accessible. Accessibility permission is optional and powerful. With it enabled, focus checks reduce the risk of pasting elsewhere but cannot make paste atomic. Verify text before sending, especially names, numbers and mixed languages. The explicit command-line audio test below prints its transcript.

## Build on Apple silicon

Use Xcode command line tools, CMake, librsvg (rsvg-convert), Python 3.11+ and NumPy. Allow about 10 GB of free space. Run from a clean checkout.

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

## Credits

- [Whisper Turbo AZ](https://huggingface.co/hasan0v/whisper-turbo-az) by hasan0v, based on LocalDoc, Apache 2.0. Converted from FP32 safetensors to FP16 GGML.
- [Whisper](https://github.com/openai/whisper) by OpenAI, MIT. Shared tokenizer and mel filters from [the Turbo GGML conversion](https://huggingface.co/ggerganov/whisper.cpp).
- [whisper.cpp](https://github.com/ggml-org/whisper.cpp) by the ggml authors, MIT. Statically linked with Metal and Accelerate.
- GöyAlma application code is MIT licensed. Model weights and installers are excluded from Git.
