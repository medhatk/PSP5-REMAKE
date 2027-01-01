<div align="center" dir="rtl">

# PSP5 REMAKE

> **ملاحظة:** مشروع PSP5 REMAKE هو فورك من [psp5](https://github.com/08Weber/psp5) للمطوّر **08Weber**، الذي بنى اللانشر الأصلي. يطوّر هذا الفورك عمله ويحسّنه، ويأخذ الإصلاحات والتحسينات اللازمة من المشروع الأصلي فور صدورها. يعود له كامل الفضل في المشروع الأصلي. كلا المشروعين مرخّصان بموجب GPL-3.0.

**لانشر ألعاب حديث للـ PSP، مبني لـ ARK-4 و ARK-5.**

**العربية** · [English](README.md)

<p align="center">
  <a href="https://github.com/medhatk/PSP5-REMAKE/releases/latest"><img alt="Release" src="https://img.shields.io/github/v/release/medhatk/PSP5-REMAKE?style=for-the-badge&label=Release&color=7F52FF"></a>
  <a href="https://github.com/medhatk/PSP5-REMAKE/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/medhatk/PSP5-REMAKE/total?style=for-the-badge&label=Downloads&color=2ea44f"></a>
  <a href="LICENSE"><img alt="License" src="https://img.shields.io/github/license/medhatk/PSP5-REMAKE?style=for-the-badge&label=License&color=blue"></a>
  <a href="INSTALL.md"><img alt="Platform" src="https://img.shields.io/badge/Platform-PSP--1000%20%7C%202000%20%7C%203000%20%7C%20Go-003791?style=for-the-badge"></a>
  <a href="Makefile"><img alt="Language" src="https://img.shields.io/badge/C-pspdev%20%2B%20psp--cfw--sdk-A8B9CC?style=for-the-badge&logo=c&logoColor=white"></a>
  <a href="https://github.com/medhatk/PSP5-REMAKE/stargazers"><img alt="Stars" src="https://img.shields.io/github/stars/medhatk/PSP5-REMAKE?style=for-the-badge&label=Stars&color=yellow"></a>
</p>

[التنزيل](https://github.com/medhatk/PSP5-REMAKE/releases/latest) · [دليل التثبيت](INSTALL.md) · [البناء من المصدر](#البناء-من-المصدر) · [المشاكل والاقتراحات](https://github.com/medhatk/PSP5-REMAKE/issues) · [الرخصة](#الرخصة)

</div>

---

<div dir="rtl">

**PSP5 REMAKE** لانشر ألعاب هومبرو للـ Sony PSP، مكتوب بـ C ومبني على الكاستم فرم وير ARK-4 و ARK-5. هو فورك من [psp5 بتاع 08Weber](https://github.com/08Weber/psp5)، محتفظ بتخطيط المشروع الأصلي المستوحى من PS5، وبيضيف عليه تبويب Apps، ومركز وسائط بمشغّل MP4 بيتفكّ على هاردوير الجهاز، ومدير ملفات، وتصنيفات، وشاشة استعداد، وقائمة HOME جوّه الألعاب، وقسم إعدادات أكبر بكتير.

التصميم متظبّط على شاشة الـ PSP بمقاس 480×272، وبيشتغل على PSP-1000 و PSP-2000 و PSP-3000 و E1000 Street و PSP Go. تقدر تشغّله كتطبيق هومبرو عادي، أو تحطه Custom Launcher بتاع ARK عشان الجهاز يقلع عليه على طول. خطوات التثبيت كلها في [INSTALL.md](INSTALL.md).

PSP5 REMAKE مشروع غير رسمي من متابعين، والواجهة شغل أصلي، ومش تابع ولا معتمد من Sony.

---

## لقطات الشاشة

<p align="center">
  <img src="docs/screenshots/games.png" width="49%" alt="الألعاب">
  <img src="docs/screenshots/apps.png" width="49%" alt="التطبيقات">
</p>
<p align="center">
  <img src="docs/screenshots/library.png" width="49%" alt="المكتبة">
  <img src="docs/screenshots/media.png" width="49%" alt="الوسائط">
</p>
<p align="center">
  <img src="docs/screenshots/music.png" width="49%" alt="الموسيقى">
  <img src="docs/screenshots/settings.png" width="49%" alt="الإعدادات">
</p>
<p align="center">
  <img src="docs/screenshots/control-center.png" width="49%" alt="مركز التحكّم">
  <img src="docs/screenshots/standby.png" width="49%" alt="شاشة الاستعداد">
</p>

> الصور دي متصوّرة على PPSSPP بألعاب وتطبيقات وموسيقى وصور تجريبية. شاشة Console Information فيها بيانات محاكاة والـ MAC address متغطي. التوافق والتشغيل لازم يتأكدوا على جهاز PSP حقيقي.

---

## المميزات

- **شاشة إقلاع:** كلمة **PSP** بيضاء فوق موجة غبار متحركة بلون من السماوي للكوبالت، مع شرايط ضوء طايرة على أسود، وصوت هادي مُولّد برمجيًا. الألعاب والتطبيقات بتتمسح في الخلفية وهي شغالة، فبتدخل على اللانشر على طول من غير شاشة تحميل ولا وقفة سودة. بتظهر مع تشغيل الجهاز ومع الرجوع من النوم، مش مع الرجوع من لعبة. أي زر بيتخطاها بعد ما المسح يخلص، وتقدر تقفلها من الإعدادات.
- **4 تبويبات:** **Games** و **Apps** و **Library** و **Media**، بتتنقل بينهم بـ **L** و **R**. كبسولة "اللي بيشتغل دلوقتي" ومؤشر البطارية والساعة بيفضلوا ظاهرين في الشريط العلوي المشترك.
- **Games:** الألعاب المثبّتة واللي لعبتها آخر مرة في صف واحد، واللعبة المختارة بتظهر كبيرة جوّه إطار رفيع فاتح وصورتها بتطلع في الخلفية ورا كل حاجة. الـ UMD اللي في الدرايف بيظهر أول واحد وبيتحدّث على طول مع إدخال أو إخراج الأسطوانة. دوس Square عشان تثبّت اللعبة في المقدمة أو تعمل Move وترتّب المثبّتة بالترتيب اللي يعجبك، أو شغّل *Settings → Customization → All games on Games screen* عشان تشوف كل الألعاب في الصف. ودوس Square على أي لعبة عشان تشوف Information (حجم الملف، حجم الفولدر، DISC ID، النسخة، وآخر مرة لعبتها)، أو تدير Saved Data بتاعها، أو تحذف ملف لعبة ISO/CSO/ZSO/DAX مع رسالة تأكيد.
- **Library:** كل اللي عندك في شبكة واحدة: ألعاب PSP (ISO و CSO و ZSO و DAX)، وألعاب PSN و PS1، والهومبرو. دوس Square عشان تثبّت لعبة في صف Games، أو ترتّب بالاسم أو بأحدث إضافة.
- **Apps:** تطبيقات وأدوات الهومبرو ليها تبويب لوحدها، بنفس شكل الكروت وصور الخلفية والاختيارات، عشان قايمة ألعابك تفضل نضيفة.
- **مركز الوسائط:** تلات كروت: Music و Pictures و Videos.
  - **Music:** بيفتح على شبكة أغلفة ألبومات وفولدرات لملفات MP3 و M4A و M4B (AAC) في `ms0:/MUSIC`، و`ef0:/MUSIC` على PSP Go، بما فيها الفولدرات الفرعية. بيفضل شغال في الخلفية وإنت بتتفرّج على ألعابك. SELECT بيبدّل بين Albums و Folders، و Triangle بيفتح قايمة التراكس بصور مصغّرة، ولما تدوس يمين بعد الشبكة هتدخل على كارت "اللي بيشتغل دلوقتي" وتشغّل أو توقف أو تنقّل أو تسحب للتقديم. الأغلفة بتتجاب من التاجات المدمجة أو من `cover.jpg` / `folder.jpg`.
  - **Pictures:** تصفّح صور JPEG و PNG و BMP و TIFF و GIF (بما فيها تشغيل صور GIF المتحركة) من `PICTURE` أو `PSP/PHOTO` أو `PSP/SCREENSHOT` مجمّعة في كروت مجلدات بعدّاد الصور وتاج التخزين `ms0:`/`ef0:`. Cross بيفتح المجلد أو يعرض الصورة ملء الشاشة، ويمين/شمال و L/R بيتنقلوا بين صور المجلد، و Circle بيرجع خطوة لورا، و Cross في ملء الشاشة بيحط الصورة خلفية.
  - **Videos:** مشغّل MP4 بيتفكّ على هاردوير الجهاز. ملفات MP4 العادية في `VIDEO` أو `PSP/VIDEO` أو `MP_ROOT` بتتفكّ على الـ PSP بترميز H.264 (AVC) عن طريق الـ Media Engine وصوت AAC، وبإخراج RGB565. بيفتكر وقفت فين وبيعرض تكملة، ويمين وشمال بيتقدّموا 10 ثواني. أفلام UMD Video في `ISO/VIDEO` وأسطوانات UMD Video بتتعرّف، ولما تختار واحدة بيطلب تأكيد قبل ما يعمل mount للـ ISO عن طريق ARK ويحوّلك للـ XMB عشان تشغّل الفيلم.
- **البحث:** كيبورد على الشاشة شمال والألعاب المطابقة يمين، وبيتحدّثوا وإنت بتكتب.
- **تشغيل الألعاب:** Cross بيشغّل اللعبة بنفس طريقة قايمة ARK، فالتحديثات والـ ISOs المعدّلة وألعاب PS1 كلها بتشتغل. و PSP5 REMAKE بيقفل نفسه بالكامل قبل ما اللعبة تبدأ، فاللعبة بتاخد الجهاز كله.
- **الإعدادات:** متظبّطة زي صفحات إعدادات PS5 بشريط جانبي بيتحرّك. فيه قسم **Customization** بيظهر أو يخفي تبويبات الشريط العلوي وأقسام الوسائط، وبيعيد تعيين أزرار Triangle و START و SELECT، وبيشغّل أو يقفل تأكيد التشغيل، وأنيميشن الشحن، وقائمة HOME جوّه اللعبة، و Reduce Motion، وتأثيرات الخلفية (Waves أو Watermark أو Off)، ومستوى صوت الواجهة، و**أصوات الواجهة المخصّصة** (*Custom UI Sounds* لاستبدال الأصوات المدمجة بملفات `.wav` داخل `PSP5/sounds/`). وقسم **System** فيه السطوع والصوت وتعيين تأكيد Cross/Circle واللغة وصيغة التاريخ والوقت ونظام 12/24 ساعة وفرق التوقيت الصيفي، وصفحة Console Information كاملة (الموديل، الاسم، نسخة ARK، الـ MAC، الرام الفاضية، وحالة البطارية وحرارتها وفولتها)، وخيارات الكاستم فرم وير بتاعة ARK، وتشغيل وإيقاف البلجنز. وقسم **Power and USB** فيه وضع USB ومدير الملفات و Auto Standby و**الاستعداد عند إغلاق السلايدر في PSP Go** (*Standby on slider close*) وإطفاء الشاشة والنوم التلقائي وإعادة التشغيل والإطفاء والخروج للـ XMB وقايمة الريكفري.
- **الثيمات:** *Settings → Theme* فيه ألوان أغلفة PS5 (Midnight Black و Cosmic Red و Nova Pink و Starlight Blue و Galactic Purple و Volcanic Red و Cobalt Blue و Sterling Silver وألوان Chroma)، وثيم PlayStation 30th Anniversary الرمادي الكلاسيكي وثيم 30th Anniversary Dark، وشكل PS1 و PS2 و PS3 و PS4. وقّف على أي ثيم تشوف معاينته ودوس Cross عشان تطبّقه. وتقدر كمان تقفل صور الألعاب في الخلفية عشان الثيم يبان، أو تحط خلفية من أي JPEG أو PNG أو BMP في `PICTURE`.
- **اللغات:** PSP5 REMAKE بيمشي على لغة النظام: إنجليزي وألماني وفرنسي وإسباني وإيطالي وهولندي وبرتغالي وروسي وياباني. والسويدي موجود كمان وتختاره من *Settings → System → Language*، لأن الـ PSP نفسه مابيعرضهوش.
- **مركز التحكّم:** زرار HOME بيفتح لوحة بستايل PS5 فيها تشغيل الموسيقى، وسكرين شوت، ونوم، وشاشة الاستعداد، و USB، ومدير الملفات، والإعدادات، والـ XMB، وإعادة التشغيل، والإطفاء. و *Settings → Power and USB* كمان بيقدر يشغّل Auto Standby بعد 1 أو 3 أو 5 دقايق، أو يدخل شاشة الاستعداد تلقائيًا عند إغلاق سلايدر PSP Go (*Standby on slider close*)، أو يطفي الشاشة، أو ينوّم الجهاز بعد فترة سكون.
- **شاشة الاستعداد:** ساعة دائمة مع التاريخ وهالة تقدّم الشحن وصورة ألبوم معتّمة في الخلفية وسطوع بيتخفّض لوحده ويرجع زي ما كان عند الخروج، مع تحكّم كامل في الوسائط. SELECT بينقلك لوضع Pocket اللي بيطفي الشاشة ويسيب الموسيقى والصوت والمؤقت شغالين، و Triangle بيفتح قايمة الطاقة: Screen Off و Sleep و Shut down ومؤقت نوم 15 أو 30 أو 60 دقيقة.
- **مدير الملفات:** تتصفّح `ms0:` و`ef0:`، وتعلّم على الملفات بـ Square، وتنسخ أو تنقل أو تعيد تسمية أو تحذف أو تعمل فولدرات من قايمة Triangle. صور JPEG و PNG و BMP بتتعاين وتتحط خلفية. والملفات المتعارضة بتتحل بـ Replace أو Merge أو Skip أو Auto-rename، مع خيار Apply to all. والنقل بيعرض تقدّم وينفع يتلغي، والحذف بيأكد الأول.
- **التصنيفات:** حط ألعابك في فولدرات جوّه `ISO/` أو `PSP/GAME/` ودوس SELECT تختار واحد، مثل `ISO/Racing` أو `PSP/GAME/GBA`. و`bg.png` اللي في الفولدر بيظهر وراه في قايمة الاختيار، والتصنيف الشغال بيظهر في اسم التبويب، وبادئات `g_` و `s_` و `CAT_` اللي بتستخدمها بلجنز التصنيفات مدعومة وبتتشال من العرض.
- **قائمة HOME جوّه الألعاب:** بلجن كيرنل اختياري (`PSP5/psp5_home.prx`) بيسجّل نفسه تحت `game` runlevel في `PLUGINS.TXT` من غير أي كتابة على `flash0`. لما تدوس HOME جوّه لعبة PSP أو هومبرو بيجمّد خيوط اللعبة ويكتم صوت الهاردوير ويعرض كارت بشكل الثيم الشغال، فيه Resume Game و Exit to PSP5 و Quit Game وتحكّم مباشر في السطوع ومستوى الصوت العام.
- **معاينات الألعاب:** شغّل *Settings → Customization → Game previews* وفيديو `ICON1.PMF` بتاع اللعبة هيشتغل جوّه الكارت وموسيقاها `SND0.AT3` هتشتغل في الخلفية، للألعاب اللي فيها الحاجات دي. مقفول افتراضيًا.
- **مؤشرات الصوت والشحن:** لما تدوس أزرار الصوت بيطلع شريط بستايل PS5 فوق، ولما تحط الشاحن بيظهر أنيميشن هالة في النص بحلقة بطارية بتتملى وبرق ونغمة مُولّدة. الاتنين بيحترموا Reduce Motion وينفع تقفلهم من الإعدادات.
- **بيفضل سريع:** بيتحمّل بس الكروت اللي حوالين اختيارك، في الخلفية، وكل الصور بتتخزّن كتكسشرات جاهزة، فبعد أول تشغيل بيفتح في لمح البصر تقريبًا.
- **بيفضل آمن:** PSP5 REMAKE مابيكتبش على `flash0` أبدًا، ودوس SELECT وإنت بتشغّل الجهاز بيرجّعك للـ XMB العادي على طول. ولو تشغيل ما كمّلش، اللي بعده بيبقى تشغيل آمن من غير شاشة إقلاع ولا موسيقى ولا UMD، ولو ده كمان ما كمّلش بيودّي الجهاز للـ XMB.

---

## التنزيل والتثبيت

محتاج PSP عليه **ARK-4 أو ARK-5** وكابل USB. مش عارف عندك أنهي ARK؟ دوس **SELECT** في الـ XMB وشوف قايمة ARK: بتكتب *ARK 4.x* أو *ARK 5.x*.

| جهازك | نزّل الملف ده من [Releases](https://github.com/medhatk/PSP5-REMAKE/releases/latest) |
| :--- | :--- |
| PSP-1000 أو 2000 أو 3000 أو E1000 Street مع **ARK-5** | `psp5-remake-vX.Y.Z-ARK5.zip` |
| PSP-1000 أو 2000 أو 3000 أو E1000 Street مع **ARK-4** | `psp5-remake-vX.Y.Z-ARK4.zip` |
| **PSP Go** مع **ARK-5** | `psp5-remake-vX.Y.Z-PSPGo-ARK5.zip` |
| **PSP Go** مع **ARK-4** | `psp5-remake-vX.Y.Z-PSPGo-ARK4.zip` |

فك الضغط، وبعدين:

1. على الـ PSP افتح *Settings → USB Connection* ووصّل الكابل. الجهاز هيظهر كدرايف على الكمبيوتر.
2. انقل **فولدر `PSP`** من الـ zip على الدرايف ده، ووافق على دمج الفولدرات لو سألك.
3. اعمل eject للدرايف وافصل الكابل، وشغّل **PSP5 REMAKE** من *Game → Memory Stick → PSP5 REMAKE*، أو *Game → System Storage → PSP5 REMAKE* على PSP Go.

أول تشغيل بياخد لحظة وهو بيلاقي ألعابك. بعد كده بيفتح بسرعة.

**اختياري: بدّل Custom Launcher بتاع ARK.** انقل `VBOOT.PBP` من فولدر `ARK_LAUNCHER` في الـ zip إلى `PSP/SAVEDATA/ARK_01234/`، بعد ما تعيد تسمية `VBOOT.PBP` اللي موجود هناك لـ `VBOOT_ARKMENU.PBP` عشان قايمة ARK تفضل نسخة احتياطية. وبعدين افتح Settings، وادخل *System* وشغّل *Boot into PSP5 REMAKE*، وأعد تشغيل الجهاز. ولو حبيت ترجع للـ XMB بعدين: Settings → *Power and USB* → *Exit to XMB*.

**ألعابك تتحط فين:**

| إيه | الفولدر |
| :--- | :--- |
| ألعاب PSP (`.iso` و `.cso` و `.zso` و `.dax`) | `ISO` |
| هومبرو وألعاب PSN و PS1 | `PSP/GAME` |
| موسيقى (`.mp3` و `.m4a` و `.m4b`) | `MUSIC`، والفولدرات الفرعية عادي |
| فيديو MP4 | `VIDEO` أو `PSP/VIDEO` أو `MP_ROOT` |
| صور (`.jpg` و `.jpeg` و `.png` و `.bmp` و `.gif` و `.tif` و `.tiff`) | `PICTURE` أو `PSP/PHOTO` أو `PSP/SCREENSHOT` |
| أفلام UMD Video (`.iso`) | `ISO/VIDEO` |

على PSP Go بيدوّر في التخزين الداخلي وفي Memory Stick Micro. التفاصيل الكاملة والتحديث والأغلفة وحل المشاكل في [INSTALL.md](INSTALL.md).

---

## الأزرار

| الزر | بيعمل إيه |
| :--- | :--- |
| شمال / يمين أو الذراع | التنقّل بين الألعاب. استمر ضاغط تتحرّك أسرع. |
| فوق / تحت | التنقّل بين الصفوف في المكتبة |
| L / R | التبديل بين Games و Apps و Library و Media |
| Cross | تشغيل اللعبة المختارة أو فتح الوسيط المختار |
| Circle | رجوع |
| Square | اختيارات: تثبيت، تحريك، ترتيب، Information، Saved Data، حذف (ISO/CSO/ZSO/DAX)، خلط في الموسيقى، مسح حرف في البحث |
| Triangle | البحث افتراضيًا (قابل للتغيير)، قايمة التراكس في الموسيقى، قايمة الطاقة في شاشة الاستعداد |
| START | إعدادات سريعة افتراضيًا (قابل للتغيير) |
| SELECT | التصنيفات افتراضيًا (قابل للتغيير)، Albums و Folders في الموسيقى، وضع Pocket في شاشة الاستعداد |
| HOME | مركز التحكّم، أو قائمة HOME جوّه اللعبة لو مفعّلة |
| زرار Note، أو L + R + START | سكرين شوت، بيتحفظ PNG في `PICTURE/PSP5` |

لو حصلت مشكلة، دوس **SELECT** وإنت بتشغّل الجهاز وهتوصل للـ XMB العادي. و **L + R + START + تحت** بيقفل أي لعبة شغالة دايمًا، وده مدمج في ARK نفسه.

---

## البناء من المصدر

PSP5 REMAKE مكتوب بـ C ومبني بـ [pspdev](https://github.com/pspdev/pspdev) و [psp-cfw-sdk](https://github.com/pspdev/psp-cfw-sdk)، اللي بيوفّر هيدرات ومكتبات ARK.

```sh
make
```

ده بيطلع نسخة ARK-5. ولنسخة ARK-4:

```sh
make ARK=4
```

على ويندوز المشروع بيتبني جوّه WSL: `tools/setup-wsl.sh` بيثبّت التولشين و `tools/build.sh` بيطلع `dist/PSP/GAME/PSP5/EBOOT.PBP`. و `tools/build.sh ark4` بيعمل نفس الحاجة لـ ARK-4، والنسختين بيشتغلوا على PSP Go كمان. وفيه GitHub Actions workflow (`.github/workflows/build.yml`) بيبني المشروع مع كل push.

---

## التقنيات المستخدمة

| الطبقة | التقنية |
| :--- | :--- |
| **اللغة** | C، بيتحول لـ PRX لفرم وير 6.60 |
| **التولشين** | [pspdev](https://github.com/pspdev/pspdev) و [psp-cfw-sdk](https://github.com/pspdev/psp-cfw-sdk) |
| **المنصة** | ARK-4 و ARK-5، عن طريق `psp-cfw-sdk` وملفات إعدادات ARK نفسها |
| **الرسومات** | PSP GU عبر `libgu`، مع تكسشرات مُولّدة وواجهة مرسومة بالكود |
| **الصوت** | `pspmp3` و `pspaudiocodec` و `pspatrac3`، أصوات واجهة مدمجة مع إمكانية استبدالها بملفات `.wav` في `PSP5/sounds/` |
| **الفيديو** | فك H.264 عن طريق الـ Media Engine، وصوت AAC، وقراءة حاوية MP4 |
| **المكتبات** | intraFont و libpng و libjpeg و libcisoread و LZ4 و zlib |
| **المخرج** | `EBOOT.PBP` بأيقونة وخلفية من `res/` |

---

## التوافق

- **الأجهزة:** PSP-1000 و PSP-2000 و PSP-3000 و E1000 Street و PSP Go، مع ARK-4 أو ARK-5.
- **PSP Go:** النسخ موجودة، بس التشغيل ماتأكدش على جهاز PSP Go حقيقي.
- **PS Vita:** مش مدعوم.
- الإعدادات المتاحة بتختلف حسب الموديل ونسخة ARK. مثلًا PSP-1000 مفيهوش رام زيادة ولا شحن USB، و ARK-4 بيعرض اختيارات أقل لسرعة المعالج.
- التوافق مع كل موديل وكل نسخة ARK وكل تركيبة ميزات ماتختبرش. اذكر موديل PSP ونسخة ARK بالظبط في أي بلاغ توافق.

---

## شكر وتقدير

- [psp5 بتاع 08Weber](https://github.com/08Weber/psp5): المشروع اللي PSP5 REMAKE متفرّع منه.
- [psp5-authentic](https://github.com/xioonae/psp5-authentic): مرجع وإلهام لعدد من الميزات.
- فريقا [ARK-5](https://github.com/PSP-Arkfive) و [ARK-4](https://github.com/PSP-Archive/ARK-4): تشغيل الألعاب وحفظ الإعدادات بيتم بنفس طريقة arkMenu، ومكتبات ARK بتتستخدم عبر psp-cfw-sdk.
- [pspdev](https://github.com/pspdev) على التولشين و PSPSDK والحزم.
- intraFont و libpng و zlib و LZ4 و libcisoread.

---

## الرخصة

صادر تحت **GNU General Public License v3.0**. شوف [`LICENSE`](LICENSE).

PSP5 REMAKE مشروع غير رسمي من متابعين، من [medhatk](https://github.com/medhatk)، ومبني على psp5 بتاع 08Weber. مش تابع ولا معتمد من Sony Interactive Entertainment. و"PSP" و"PS5" و"PlayStation" علامات تجارية لـ Sony Interactive Entertainment Inc.

---

## روابط وتواصل

<p align="center" dir="rtl">
  <a href="https://github.com/medhatk"><img alt="GitHub" src="https://img.shields.io/badge/GitHub-medhatk-181717?style=for-the-badge&logo=github&logoColor=white"></a>
  <a href="https://www.linkedin.com/in/medhat-karam"><img alt="LinkedIn" src="https://img.shields.io/badge/LinkedIn-Medhat%20Karam-0A66C2?style=for-the-badge&logo=linkedin&logoColor=white"></a>
  <a href="https://www.instagram.com/medhatkaram7.7/"><img alt="Instagram" src="https://img.shields.io/badge/Instagram-medhatkaram7.7-E4405F?style=for-the-badge&logo=instagram&logoColor=white"></a>
  <a href="https://www.facebook.com/medhat.karam.549/"><img alt="Facebook" src="https://img.shields.io/badge/Facebook-Medhat%20Karam-1877F2?style=for-the-badge&logo=facebook&logoColor=white"></a>
  <a href="https://portfolio-medhat-karam-qdsm.vercel.app"><img alt="Portfolio" src="https://img.shields.io/badge/Portfolio-Medhat%20Karam-000000?style=for-the-badge&logo=vercel&logoColor=white"></a>
  <a href="mailto:medhatkaram76@outlook.com"><img alt="Email" src="https://img.shields.io/badge/Email-medhatkaram76%40outlook.com-0078D4?style=for-the-badge&logo=microsoftoutlook&logoColor=white"></a>
</p>

## دعم المشروع

<p align="center" dir="rtl">
  <a href="https://paypal.me/Medhtkaram"><img alt="Donate with PayPal" src="https://img.shields.io/badge/Donate-PayPal-00457C?style=for-the-badge&logo=paypal&logoColor=white"></a>
</p>

PSP5 REMAKE مجاني ومفتوح المصدر. لو بيفيدك وحابب تدعم استمرار تطويره، أي تبرع بيفرق.

</div>
