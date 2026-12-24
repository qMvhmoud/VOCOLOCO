# بناء VOCOLOCO Study من الكود المصدري

[English](compile.md) · [تثبيت النسخة الجاهزة](README.md#install)

ستحتاج إلى **CMake بإصدار 3.22 أو أحدث**. عند بناء الإضافة لأول مرة، ينزّل CMake إطار JUCE 8.0.8 ويتحقق من بصمة SHA-256 ثم يحتفظ بالملفات داخل مجلد البناء. الإعدادات المسبقة وصور الواجهة الثلاث عشرة مضمّنة في المشروع، ولن تحتاج إلى برنامج التثبيت الأصلي.

ينشئ كل سكربت نسخة Release ويشغّل الاختبارات باستخدام CTest. يتوقف السكربت إذا فشلت أي خطوة. تبقى الملفات على جهازك، ويمكنك تثبيت الإضافة يدويًا بعد نجاح البناء.

ابدأ بتنزيل المشروع والدخول إلى مجلده.

```sh
git clone https://github.com/qMvhmoud/VOCOLOCO.git
cd VOCOLOCO
```

## البناء على macOS

ثبّت Xcode أو أدوات سطر الأوامر الخاصة به، ثم ثبّت CMake. إذا كنت تستخدم Homebrew، يمكنك تشغيل `brew install cmake`. افتح تطبيق Terminal وشغّل الأمر التالي.

```sh
./compile.sh
```

إذا نزّلت الكود في ملف ZIP، يمكنك استخدام `sh compile.sh`. تعمل النسخة الافتراضية على معالجات Apple Silicon وIntel وتستهدف macOS 11 والإصدارات الأحدث. لتسريع البناء على جهاز Apple Silicon، يمكنك بناء نسخة خاصة به باستخدام `./compile.sh -DCMAKE_OSX_ARCHITECTURES=arm64`.

ستجد الملفات في `build/macos/VocoStudy_artefacts/Release/`. تحتوي مجلدات `VST3` و`AU` و`Standalone` على حزم `.vst3` و`.component` و`.app` بالترتيب. عند استخدام Makefiles، يوقّع السكربت الحزم محليًا بعد اكتمال بنائها. هذا التوقيع لا يتضمن توثيقًا من Apple.

## البناء على Windows بمعمارية x64

ثبّت Visual Studio 2022 أو Build Tools 2022 واختر **Desktop development with C++** مع مترجم MSVC لمعمارية x64 وحزمة Windows SDK. تأكد من إمكانية تشغيل `cmake` و`ctest` من سطر الأوامر. افتح **Command Prompt** داخل مجلد المشروع ثم شغّل الأمر التالي.

```bat
compile.bat
```

إذا كنت تستخدم PowerShell، شغّل `.\compile.bat`. ستجد الملفات داخل المجلد التالي.

```text
build\windows\VocoStudy_artefacts\Release\
```

يحتوي مجلد `Standalone` على التطبيق المستقل `VOCOLOCO Study.exe`. لتثبيت الإضافة، انسخ مجلد `VOCOLOCO Study.vst3` بأكمله من مجلد `VST3` مع كل محتويات مجلد `Contents`.

## البناء دون اتصال بالإنترنت والاختبارات

إذا كانت لديك نسخة محلية من JUCE 8.0.8، مرّر مسار المجلد الرئيسي إلى السكربت. استخدم مجلد بناء جديدًا عند تغيير المترجم أو مصدر JUCE.

```sh
./compile.sh -DJUCE_SOURCE_DIR="/path/to/JUCE"
```

```bat
compile.bat "-DJUCE_SOURCE_DIR=C:\dev\JUCE"
```

لبناء محرك معالجة الصوت وحده واختباره على أي من النظامين، استخدم الأوامر التالية. يكفي توفر CMake ومترجم يدعم C++17، ولن تحتاج إلى تنزيل JUCE.

```sh
cmake -S . -B build/core -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

عند بناء الإضافة، تشمل الاختبارات أيضًا حفظ حالة الإضافة واستعادتها وقراءة ملفات XML ومعالجة الصوت ورسم الصفحات الست والتنقل بين الإعدادات والبحث بالعربية وتغيير حجم الواجهة وتحريك المقابض دون فتح نافذة. لاختبار ملفات الإعدادات المسبقة البالغ عددها 813، شغّل `python3 tools/export_chains.py` مرة واحدة على macOS مع مترجم يدعم C++17. تأكد أولًا من عدم وجود `Presets/` أو `Presets.zip` داخل مجلد المشروع. أعد تشغيل سكربت البناء ليشمل الاختبار الإضافي.

## كيف بنينا إصدار Windows على جهاز Mac

استخدمنا طريقة تجريبية لبناء نسخة Windows على macOS. لم نجرّب سكربت Visual Studio على جهاز Windows فعلي. لتكرار التجربة، أضف أدوات [LLVM-MinGW 20261215](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215) بنسخة UCRT، وNinja وWine إلى متغير `PATH`. خصّص بيئة Wine منفصلة وثبّت فيها خطّي Bitstream Vera Sans وArial بالوزنين العادي والعريض لاختبار الواجهة. استخدمنا CMake 3.31.6 وWine 11.23.

```sh
cmake -S . -B build/win-cross -G Ninja --toolchain tools/windows-x64.cmake \
  -DVOCO_PLUGIN=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_CROSSCOMPILING_EMULATOR=wine
cmake --build build/win-cross --parallel 4
ctest --test-dir build/win-cross --output-on-failure
```

يفتح Wine إضافة VST3 الخاصة بنظام Windows لإنشاء ملف بياناتها ويشغّل برامج الاختبار. ستجد النتائج داخل `build/win-cross/VocoStudy_artefacts/Release/`. لا يدعم JUCE 8.0.8 مترجم MinGW رسميًا. يضيف [ملف التوافق](tools/llvm-mingw.h) إعدادات Windows x64 ومعرّفات COM وبعض الثوابت الناقصة وفقًا لتوثيق Microsoft الخاص [بموضع مؤشر النص](https://learn.microsoft.com/en-us/windows/win32/api/uiautomationcore/ne-uiautomationcore-caretposition) و[التشبّع في Direct2D](https://learn.microsoft.com/en-us/windows/win32/api/d2d1effects/ne-d2d1effects-d2d1_saturation_prop). عطّلنا في هذه النسخة دعم ملفات Windows Media الذي لا تحتاج إليه الإضافة.
