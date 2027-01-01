# تقرير المراجعة الشاملة لمشروع PSP5 REMAKE (`v1.1.7`)

> **الإصدار المفحوص:** فرع `psp5_enhance` بعد المطابقة الكاملة مع `main` عند الكوميت **`5c99a32`** (تاج **`v1.1.7`**).  
> **النطاق:** فحص سطري شامل لكامل قاعدة الكود: `src/`، و`src/video/`، وبلجن النواة `home_plugin/`، ونظام البناء `Makefile`، وخط CI (`.github/workflows/build.yml`)، والسكربتات (`tools/`)، والاختبارات (`tools/tests/`)، والتوثيق (`README.md`, `README.ar.md`, `INSTALL.md`, `AGENTS.md`).  
> **حجم الكود:** ~69,719 سطرًا إجماليًا (~46,000 سطر C/Assembly فعلي بعد استبعاد رؤوس الأصول المدمجة مثل `deck_sounds.h` و`home_prx_data.h` و`font_data.h`).  
> **نتائج اختبارات الاستضافة المنفّذة محليًا:**
> - `sh tools/tests/home_vol/run.sh`: **نجح بالكامل (6/6 اختبارات PASS)** مع `-Wall -Wextra -Werror`.
> - `tools/tests/m4a/run.sh`: **فشل التجميع (Broken Build)** بسبب عدم تحديث الاختبار بعد تغيير توقيع `m4a_read_tags()` وإضافة `u16` في `v1.1.0+`.

---

## 1. الملخص التنفيذي (Executive Summary)

تطور **PSP5 REMAKE `v1.1.7`** بشكل كبير مقارنة بالإصدارات الأولى؛ حيث أضاف بلجن نواة خفيفًا لقائمة HOME داخل الألعاب (`home_plugin/psp5_home.prx`) مع تحكم مباشر بالصوت والسطوع، وعارض صور متدفق عالي الدقة مع دعم **GIF المتحرك** و**TIFF** (`src/image.c` بحجم 3,601 سطرًا)، ودعم الأصوات المخصصة (`<data_dir>/sounds/*.wav` في `src/sound.c`)، وتفعيل فك ترميز H.264 العتادي عبر Media Engine وGPU YUV في مشغل الفيديو (`VIDEO_OPEN_OPTIONS_DEFAULT`)، وحذف ألعاب ISO، وتصفح الصور بالمجلدات، وشبكة أغلفة الموسيقى والفنانين، ووضع Standby مع إغلاق منزلق PSP Go.

مع هذا التوسع السريع، كشفت المراجعة السطرية العميقة عن **مشاكل حرجة حقيقية تؤثر على سلامة بيانات المستخدم (فقدان ملفات أو مسح `PLUGINS.TXT` بالكامل)، واستقرار النواة والتطبيق (Use-After-Free وسباقات خيوط وثغرات ذاكرة في H.264/MP4/AAC/home_plugin)، وذاكرة PSP-1000 المحدودة (~17 MB Heap)، وتعارض ترخيصي قانوني (GPL-3.0) مع أصوات Steam Deck**.

### ملخص النتائج حسب الأولوية

| الأولوية | التصنيف | العدد | أبرز الأثر المباشر |
|---|---|---:|---|
| **P0 — حرج (Critical)** | فقدان بيانات، كراش حتمي، مسح إعدادات، ثغرات ذاكرة، ترخيص | **11** | مسح `PLUGINS.TXT` بالكامل عند ≥96 سطرًا، فقدان بيانات صامت عند نقل المجلدات (`files.c`)، Use-After-Free في `loader.c` و`preview.c`، كراش `qsort` في `savedata.c`، كراش NULL في `settings.c`، كسر `collect_search_cached` بعد حذف ISO، كسر إقلاع PSP Go، ثغرات ذاكرة في محرك الفيديو (`h264dec`/`h264rec`/`mp4`/`mpegps`/`aac`)، ومخاطرة ترخيص GPL-3.0 لأصوات Steam Deck |
| **P1 — عالٍ (High)** | أعطال وظيفية مؤثرة، أمان بلجن النواة، تسرب موارد، OOM | **14** | أخطاء بلجن النواة `home_plugin` (تخطي ألعاب `"Infinity"`، حرق القائمة على VRAM دون استعادة، حد 128 خيطًا، مهلة `module_stop`)، زر التأكيد معكوس في نافذة تأكيد التشغيل ومشغل الفيديو، قفل Standby بلا ARK، تسرب 4 MB + خيط لـ GIF عند إخفاء التبويب، مسح الخلفية عند ≥48 صورة، فشل حذف Read-Only، غياب `logs_init()`، تقطع MP3 44% بعد M4A، وتسرب قنوات الصوت وذروة RAM في PSP-1000 |
| **P2 — متوسط (Medium)** | أداء، بطارية، توطين، اختبارات مكسورة، CI/CD وتوثيق | **14** | كسر اختبارات `m4a` وعدم تشغيل أي اختبار في CI، `Makefile` لا يعيد بناء `home_plugin`، إطفاء شاشة Standby/السطوع/PSP Go، ثغرات TIFF/BMP/GIF، أخطاء موسيقى وفيديو وملفات، ترجمات ناقصة وخطأ EN↔NL، وتضارب `README.md`/`README.ar.md` |
| **P3 — منخفض وتحسينات (Low)** | إعادة هيكلة، كود وملفات ميتة، نظافة المستودع | **6** | تضخّم `src/ui.c` إلى **8,517 سطرًا**، فك `PIC0.PNG` (~256 KB) بلا عرض في كل اختيار لعبة، ملفات `.h` مطابقة لـ `.c` حرفيًا، أصول ميتة (~187 KB)، 22 سلسلة ميتة، وملفات ثنائية متتبعة في Git |

### ما تم تحسينه بالفعل في `v1.1.7` (مقارنة بـ `v1.0.5`)
- إصلاح قراءة قناع الأخضر في BMP RGB565 (`src/image.c:244`) وإضافة `sceKernelDcacheWritebackRange` لـ SPS/PPS في `src/video/hwavc.c:219`.
- استبدال تحميل الخلفيات في الذاكرة الكاملة بالمحمّل المتدفق ذي الميزانية الثابتة `4 MB` (`img_load_file`)، وإضافة اختبارات استضافة شاملة للتحكم بالصوت (`tools/tests/home_vol/run.sh`).
- تفعيل مسار فك الفيديو العتادي + GPU YUV (`VIDEO_OPEN_OPTIONS_DEFAULT`) مع تخطي حجز إطار RGB غير المستخدم عند تفعيل YUV.
- إتاحة البحث `TAB_SEARCH` عبر اختصار Triangle، وحذف `docs/README.sv.md` القديم، وإضافة فحص `$PSPDEV/bin` في `tools/build.sh`.

---

## 2. المشاكل الحرجة — أولوية قصوى `P0` (Critical)

> **يجب إصلاح جميع هذه البنود قبل الإصدار التالي (`v1.1.8` / `v1.2.0`).**

---

### P0-1. مسح كامل ملف `PLUGINS.TXT` عند ≥96 سطرًا + ترك بلجن نواة تالف مُفعّلًا على القرص (`homeplugin` / `plugins.c`)
- **الموقع:** [`src/plugins.c:13-15, 68-92, 136, 150-161, 182-244`](src/plugins.c#L182-L244)، [`src/homeplugin.c:194-221, 246-256`](src/homeplugin.c#L194-L256)
- **السبب الجذري:**
  1. **مسح كامل لـ `PLUGINS.TXT`:** في `plugins_set_entry()` (`src/plugins.c:218-243`) إذا كان لدى المستخدم ملف `PLUGINS.TXT` يحوي `96` سطرًا (`MAX_LINES`) ولم يكن `psp5_home.prx` ضمن أول `48` إضافة (`MAX_PLUGINS`)، يتخطى الكود الشرط `s_files[0].count < MAX_LINES` ثم يفتح نفس `PLUGINS.TXT` بـ **`PSP_O_TRUNC`** ويكتب فيه سطرًا واحدًا فقط — **ماسحًا جميع إضافات المستخدم بالكامل!**
  2. **قص صامت وغياب فحص أخطاء الكتابة:** `load_file()` تقرأ حدًا أقصى `18,431` بايت و96 سطرًا وتقتطع ما بعدها بصمت عند الحفظ؛ و`plugins_save()` لا تفحص أي قيمة إرجاع من `sceIoWrite()` وتُرجع `1` حتى عند امتلاء الذاكرة.
  3. **ترك `psp5_home.prx` مبتورًا ومُفعّلًا:** `homeplugin_deploy_prx()` (`src/homeplugin.c:202-221`) تكتب فوق `psp5_home.prx` مباشرةً بـ `PSP_O_TRUNC` ولا تحذف الملف التالف عند فشل الكتابة، والأسوأ أن `homeplugin_sync()` (`src/homeplugin.c:253-255`) **تتجاهل قيمة الإرجاع** وتُفعّله في `PLUGINS.TXT` — ما قد يجمّد الجهاز عند تشغيل أول لعبة!
  4. **تحميل مكرر لبلجن النواة:** إذا وُجد `psp5_home.prx` في أكثر من `PLUGINS.TXT` (`ARK_01234` و`SEPLUGINS`)، يُفعّل الكود كل النسخ فيُحمّل ARK البلجن مرتين، كما يفرض runlevel `"game"` فوق أي تخصيص للمستخدم في كل إقلاع.
- **التعديل المطلوب:**
  - تخصيص الأسطر ديناميكيًا في `plugins.c` (أو رفض الحفظ عند القص/OOM)، وفحص جميع عمليات `sceIoWrite()`، والكتابة الذرّية عبر ملف `.tmp` ثم الاستبدال (لكل من `PLUGINS.TXT` و`psp5_home.prx`).
  - حذف الملف الجزئي عند فشل `homeplugin_deploy_prx()` وفحص عودتها داخل `homeplugin_sync()`، وتعطيل الإدخالات المكررة عند التفعيل.

---

### P0-2. فقدان بيانات صامت عند نقل المجلدات (`OP_MOVE`) في مدير الملفات عند نقص الذاكرة
- **الموقع:** [`src/files.c:213-243`](src/files.c#L213-L243) (`read_dir`)، [`src/files.c:598-638`](src/files.c#L598-L638) (`process_item`)
- **السبب الجذري:**  
  عند فشل `realloc()` داخل `read_dir()` يقوم الكود بـ `break` ويُرجع عددًا جزئيًا موجبًا `n` بدلاً من `-1`. وبما أن حجم `FileEntry` يبلغ ~392 بايت ويُحتفظ به عوديًا حتى عمق 16، فحدوث OOM على PSP-1000 أثناء نقل مجلد كبير يجعل `process_item()` ينسخ الملفات الأولى فقط، يرى `r == R_OK`، ثم ينفّذ `delete_tree(src, ...)` **فيحذف الملفات الأصلية غير المنسوخة نهائيًا بلا أي تنبيه**.
- **التعديل المطلوب:**  
  عند فشل `realloc()` في `read_dir()` يجب تحرير `list` وإغلاق الدليل وإرجاع `-1` (`free(list); sceIoDclose(d); *out = NULL; return -1;`)، واستخدام بنية عمل خفيفة في عمليات النسخ/الحذف بدل `FileEntry` الخاصة بالواجهة.

---

### P0-3. اقتصاص صامت للمسارات في مدير الملفات (`join` / `unique_dest` / `delete_tree`)
- **الموقع:** [`src/files.c:129-133, 250-283, 351, 534-540, 611, 1057-1115`](src/files.c#L129-L133)
- **السبب الجذري:**  
  الدالة `join()` تتجاهل ناتج `snprintf()`؛ أي مسار يتجاوز 511 بايت يُقتطع بصمت ويُمرّر مباشرة إلى `sceIoRemove()` / `sceIoRmdir()` / `sceIoRename()`، ما قد يحذف ملفًا أو مجلدًا مختلفًا يتطابق مع البادئة المقتطعة أو يفسد `unique_dest()`.
- **التعديل المطلوب:**  
  تعديل `join()` لتُرجع `int` (`return n >= 0 && n < size;`) وفحصها في جميع مواضع الاستدعاء وإيقاف العملية بـ `R_FAILED` عند تجاوز الطول.

---

### P0-4. Use-After-Free وانهيار NULL Pointer بين `loader_thread` و`ui_relist()`
- **الموقع:** [`src/loader.c:51-76, 161-177, 229`](src/loader.c#L51-L76)، [`src/ui.c:988-1036, 1205, 1256, 3412`](src/ui.c#L988-L1036)، [`src/main.c:936`](src/main.c#L936)
- **السبب الجذري:**  
  تستدعي 4 مواضع حيّة الدالة `ui_relist()` دون إيقاف `loader_thread` (تغيير `hide_dupes`/`all_games`، التثبيت والترتيب `resort`، النقل بين Games/Apps، وتبديل الفئة). تقوم `ui_relist()` بـ `free(v->idx); v->idx = NULL;` بينما يقرأ `loader_thread` القيمة `v->count` ثم يفهرس `v->idx[p]` بلا أي قفل (كراش فوري عند المقاطعة). كما تفتقر حقول `IconSlot` لحواجز الذاكرة (`__sync_synchronize()`) ولا تفحص `loader_start()` فشل `calloc()` لـ `s_slots` و`s_keep`.
- **التعديل المطلوب:**  
  حماية `s_view` بواسطة Semaphore أو استدعاء `loader_set_view(NULL)` مع مزامنة قبل `free(v->idx)`، إضافة `__sync_synchronize()` حول `state`، وفحص `calloc()` في `loader_start()` و`loader_focus()`.

---

### P0-5. Use-After-Free لخامات معاينة الفيديو (`preview.c`) وتضارب `s_bound` عبر الخيوط (`gfx.c`)
- **الموقع:** [`src/preview.c:395-420, 551-574`](src/preview.c#L395-L420)، [`src/gfx.c:35, 72-78, 219-231`](src/gfx.c#L72-L78)، [`src/loader.c:135`](src/loader.c#L135)، [`src/art.c:389`](src/art.c#L389)، [`src/image.c:486-490`](src/image.c#L486)
- **السبب الجذري:**
  1. `stop_players()` في خيط `psp5_preview` تنام 50 ms عشوائيًا ثم تستدعي `tex_free(s_tex[i])` مباشرةً. أي تعليق للخيط الرئيسي >50 ms (لقطة شاشة PNG، تحميل خط CJK، I/O) يجعل الخيط الرئيسي وجهاز GU يقرآن من خامة محرّرة (UAF).
  2. `tex_free()` تعدّل المتغير غير الذرّي `s_bound` من خيوط خلفية (`preview`, `loader`, `art`, `ntx_load`) بالتوازي مع `bind()` على الخيط الرئيسي.
- **التعديل المطلوب:**  
  تأجيل تحرير خامات `s_tex[]` إلى الخيط الرئيسي بعد `gfx_end()` (أو قفل الإطار بـ Semaphore)، ومنع تعديل `s_bound` من خارج الخيط الرئيسي.

---

### P0-6. سباق بيانات حي أثناء `qsort()` في مدير ملفات الحفظ (Savedata) يسبب سلوكًا غير معرّف / كراش
- **الموقع:** [`src/savedata.c:309-336, 653-666, 699, 1064-1069`](src/savedata.c#L653-L702)
- **السبب الجذري:**  
  يعدّل خيط القياس الخلفي `measure_thread` الحقول `s_all[idx].measured` و`size_bytes` (64-bit غير ذرّي على MIPS 32-bit) و`status` بالتوازي مع تنفيذ `qsort(..., cmp_save_idx)` على الخيط الرئيسي في وضع الترتيب بالحجم (`SAVE_SORT_SIZE`). تغيّر `measured` أثناء الفرز يكسر شرط الترتيب الصارم (Strict Weak Ordering) في `qsort` ويؤدي لتجاوز حدود المصفوفة أو انهيار التطبيق.
- **التعديل المطلوب:**  
  أخذ لقطة (Snapshot) محلية لقيم `(measured, size_bytes)` قبل استدعاء `qsort()` أو حماية تحديثات `s_all` بقفل Semaphore.

---

### P0-7. كراش `NULL` Pointer في الإعدادات عند فتح قائمة فرعية فارغة (`c->count == 0`)
- **الموقع:** [`src/settings.c:41, 426-434, 845-882`](src/settings.c#L845-L882)
- **السبب الجذري:**  
  عندما تكون قائمة فرعية فارغة (`c->count == 0`، مثل `SUB_STORAGE` عند `sys_ms_is_ef() == 1 && sys_model() != 4`)، يكون `c->items[0]` مصفّرًا أي `type == 0 == IT_TOGGLE` و`value == NULL`. الضغط على زر التأكيد ينفّذ `*it->value = !*it->value` → **انهيار فوري**.
- **التعديل المطلوب:**  
  تغليف منطق العناصر في `settings_update()` بشرط `if (c->count > 0)` (والسماح فقط بالرجوع عند كون القائمة فارغة) وفحص `it->value != NULL`.

---

### P0-8. كاش البحث `collect_search_cached()` لا يُبطَل بعد حذف ISO أو تبديل UMD → قراءة خارج الحدود أو تشغيل لعبة خاطئة
- **الموقع:** [`src/ui.c:3231-3246, 994-1132, 7047`](src/ui.c#L3231-L3246)، [`src/main.c:1076`](src/main.c#L1076)
- **السبب الجذري:**  
  تخزن `s_search_hits[]` فهارس `EntryList` وتفحص صلاحية الكاش بمقارنة `(ui->list, v->count, cat, query)`. بعد حذف ISO (`#13`) خارج فئة Library النشطة (أو عند ظهور نسخة مكررة بديلة بفضل `g_hide_dupes`، أو تبديل قرص UMD بآخر)، يبقى `v->count` ومؤشر `ui->list` متطابقين، فيعيد البحث فهارس قديمة مزاحة بـ `+1` (حتى `idx == ui->list->count` → **OOB Read** في `draw_search()` وتشغيل لعبة خاطئة أو بيانات تالفة في `main.c:1076`).
- **التعديل المطلوب:**  
  إضافة عدّاد أجيال `s_list_gen` يُزاد في `ui_init()` و`ui_relist()` و`ui_relist_removed()` (وتصفير `s_search_list_cached = NULL`) وربط كاش البحث وكاش عناوين Library به.

---

### P0-9. خلل إعادة التشغيل الذاتي على PSP Go (`ef0:`) يسبب Safe Start كاذبًا ومسح الكاش في كل تشغيل من XMB
- **الموقع:** [`src/system.c:63-86`](src/system.c#L63-L86) (`sys_set_root`)، [`src/main.c:567-594`](src/main.c#L567-L594)
- **السبب الجذري:**  
  عند التشغيل من XMB على الذاكرة الداخلية لـ PSP Go (`apitype 0x152`)، يستدعي `sys_set_root()` إعادة التشغيل في وضع `0x141` باستخدام مخزن محلي على المكدس `char ef_self[256]` ويعود فورًا إلى `main()`. النتيجة: فساد مؤشر `argp` بعد العودة، واستمرار `main()` إلى `start_begin()` التي تنشئ `ef0:/PSP5/starting` قبل قتل العملية، فتقلع النسخة الجديدة في وضع **Safe Start** وتمسح الكاش وتعطّل الموسيقى والأنيميشن وUMD!
- **التعديل المطلوب:**  
  جعل `ef_self` متغيرًا `static char`، والدخول في حلقة انتظار `for (;;) sceKernelDelayThread(100000);` عند نجاح `sctrlKernelLoadExecVSHWithApitype(...) >= 0`.

---

### P0-10. ثغرات ذاكرة وتكرار لانهائي في محرك الفيديو (`H.264` / `MP4` / `MPEG-PS` / `AAC`) وفك `BMP`/`PNG`/`ISO`
رغم تحديثات `v1.1.2` على مسار الفيديو العتادي، ما زالت الثغرات الجوهرية التالية قائمةً بالكامل في `v1.1.7`:
1. **فهرسة سالبة وفيض اقتصاص في `h264dec.c`** ([`src/video/h264dec.c:218-297, 851-924, 1177-1356`](src/video/h264dec.c#L218-L297)): تحويل `(int)get_ue(b)` ينتج أعدادًا سالبة تتجاوز كل فحوص الحد الأعلى فقط (`> 7`, `> 15`, `>= nref`, `>= d->nmb`) → **Heap Underflow** في `d->sps[]`/`d->pps[]`/`d->rl[]`/`d->slice_of[]`، مع فيض `2 * (crop_l + crop_r)` وغياب فحص نطاق `log2_max_poc` (`4..16`) و`mbw <= 0`.
2. **تغيير الدقة أثناء البث (In-band SPS) → Heap Overflow** ([`src/video/h264dec.c:270`](src/video/h264dec.c#L270)، [`src/video/video.c:1470-1510, 1860`](src/video/video.c#L1470)): `parse_sps` يسمح حتى `1024×512` أو `512×1024` بعد فتح الجلسة، فتكتب `soft_publish()` خارج `v->fbuf`/`v->ybuf`.
3. **خطأ `y < 16` في إعادة بناء كتل `16×8`** ([`src/video/h264rec.c:389-397`](src/video/h264rec.c#L389-L397)): عند `w == 16 && !fx && !fy` تنسخ `luma_qpel()` 16 صفًا بدل `h` (8 صفوف)، ما يفسد كتل `16×8` ويقرأ 5 صفوف خارج `d->scratch`.
4. **قص 32-bit موقّع `(long)sz` واستدعاء عودي بلا حد في `mp4.c`** ([`src/video/mp4.c:76-184, 309-339`](src/video/mp4.c#L76-L184)): أي صندوق `>= 2 GB` يصبح سالبًا على PSP 32-bit فيسبب **تكرارًا لانهائيًا وقراءة خارج الكومة** (ويكسر ملفات MP4 الشرعية >2 GB بسبب `ftell` 32-bit)، كما أن `parse_desc()` (`mp4.c:103-135`) بلا حد عمق فتفيض مكدس `64 KB`.
5. **فيض عددي في طول NAL في `mpegps.c` و`unit.c`** ([`src/video/mpegps.c:67-93`](src/video/mpegps.c#L67-L93)، [`src/video/unit.c:48-92`](src/video/unit.c#L48-L92)): `pos + l` و`n + sc + len` يفيضان عند `nal_size == 4` فيمران من فحص الحدود إلى `memcpy` بحجم ~2 GB.
6. **قراءة خارج حدود `g_pow43` في `aac.c`** ([`src/video/aac.c:73, 645-681`](src/video/aac.c#L645-L681)): تراكم 4 نبضات (`+60`) على `8191` يصل إلى `8251` بينما حجم `g_pow43` هو `8208` فقط (قراءة 176 بايت خارج المصفوفة).
7. **فيض لوحة الألوان في `decode_bmp` (`image.c:228`)، و`png_read_mem` (`image.c:34`)، و`zlib_inflate`/`find_dir_sector` في `iso.c`** ([`src/image.c:34, 216, 228`](src/image.c#L216-L231)، [`src/iso.c:23, 29, 38-43, 101-104`](src/iso.c#L16-L105)): `14 + dib + 256*4` يفيض في 32-bit، و`s.avail_in = dst_len + 1024` يقرأ خارج مخزن CSO، و`pos += SECTOR` يلتف إلى تكرار لانهائي عند `dir_size > 0xFFFFF800` مع `sceIoLseek32` الموقّعة.
- **التعديل المطلوب:** استخدام `uint32_t`/`uint64_t` وصيغة الطرح في كل فحوص الحدود، تصحيح `y < h` في `h264rec.c:393`، إضافة حد عمق `depth <= 8` في `mp4.c:parse_desc()`، توسيع وفحص `g_pow43` في `aac.c`، وتقييد الأبعاد عند تغير SPS و`dir_size` في `iso.c`.

---

### P0-11. تعارض قانوني وترخيصي (GPL-3.0) مع تضمين أصوات Steam Deck وأيقونات غير موثّقة الترخيص
- **الموقع:** [`src/deck_sounds.h`](src/deck_sounds.h) (**2.1 MB** / 16,966 سطرًا / ~410 KB في الثنائي)، [`tools/make_sounds.py`](tools/make_sounds.py)، `Deck-UI_Sound/`، `RESOURCE-ICONS/*.png`، [`README.md:52, 176`](README.md#L52)، [`README.ar.md:52, 176`](README.ar.md#L52)
- **السبب الجذري:**
  1. يصرّح كل من `README.md` و`README.ar.md` بأن أصوات الواجهة *"مولّدة برمجيًا بالكامل"* (`synthesized in code`)، بينما يحتوي `src/deck_sounds.h` على 25 ملفًا صوتيًا تجاريًا مستخرجًا من **SteamOS / Steam Deck (حقوق ملكية Valve)** ومستبعدًا من Git في `.gitignore` (ما يتعارض مع رخصة **GPL-3.0** وشرط *Corresponding Source* ويضيف ~410 KB دائمة إلى RAM و`EBOOT.PBP`).
  2. يحتوي المجلد المتتبع `RESOURCE-ICONS/` على 5 أيقونات PNG تحمل معرفات مواقع تجارية (`game_9534510.png`, `playstation-logotype_1443.png`...) دون ملف ترخيص أو إسناد.
- **التعديل المطلوب:**  
  استبدال `deck_sounds.h` بأصوات مولّدة برمجيًا أو أصوات حرة مرخّصة CC0/MIT مع إرفاق مصدرها وترخيصها، وإزالة `RESOURCE-ICONS/` من المستودع أو توثيق رخصتها، وتحديث `README.md` و`README.ar.md`.

---

## 3. المشاكل عالية الأولوية — `P1` (High)

---

### P1-1. مشاكل خطيرة في بلجن النواة `home_plugin/psp5_home.prx` (يعمل في Kernel Mode داخل كل لعبة!)
- **الموقع:** [`home_plugin/main.c:167-169, 218-236, 340-356, 487-504, 622-654, 838-851, 966-1007`](home_plugin/main.c#L340-L356)
- **المشاكل المُتحقّق منها:**
  1. **تخطي ألعاب شرعية بالخطأ (`main.c:344-354`):** تفحص `should_skip_init_path()` تطابقًا جزئيًا لأسماء مثل `"INFINITY"`, `"RECOVERY"`, `"CIPL"`, `"VBOOT"` في مسار الإقلاع؛ هذا يعطّل قائمة HOME تلقائيًا في ألعاب PSP حقيقية شهيرة مثل ***Phantasy Star Portable 2 Infinity*** أو أي لعبة تحوي هذه الكلمات!
  2. **الكتابة المباشرة فوق VRAM اللعبة بلا حفظ/استعادة + غياب فحص حدود VRAM (`main.c:622-652`):** ترسم القائمة مباشرةً فوق مخزن الإطار الحي للعبة دون نسخ المنطقة المتأثرة واستعادتها عند `Resume Game`، ما يترك بطاقة القائمة والخلفية الداكنة "محروقتين" فوق الشاشة في الألعاب ثنائية الأبعاد/الروايات البصرية/قوائم التوقف التي لا تعيد رسم كامل الشاشة. كما لا يتحقق الكود من أن `addr + stride * h * bpp <= 0x44200000` (قد يتجاوز نهاية الـ 2 MB VRAM!)، ولا يفرّغ D-cache قبل التحويل من `0x04000000` (مخبّأ) إلى `0x44000000` (غير مخبّأ).
  3. **حد 128 خيطًا إجماليًا في `pause_user_threads()` (`main.c:487-504`):** `SCE_KERNEL_TMID_Thread` يعيد جميع خيوط النظام والنواة واللعبة معًا. إذا تجاوز مجموع خيوط الجهاز 128 (مع إضافات أو شبكات)، تبقى خيوط اللعبة الزائدة **تعمل وترسم فوق القائمة**!
  4. **إنهاء غير آمن في `module_stop()` وإهمال فشل `sceKernelStartThread` (`main.c:966-1007`):** تنتظر `module_stop()` مدة 500 ms فقط ثم تستدعي `sceKernelDeleteThread()`؛ إذا كان الخيط عالقًا في قراءة UMD أو حلقة القائمة قد يبقى خيط نواة شاردًا يشير لكود مُزال، وإذا فشل `sceKernelStartThread` يعلق التوقف 500 ms بلا داعٍ.
  5. **قص `PARAM.SFO` فوق 2 KB + التفاف 32-bit في `sfo_find_str()` (`main.c:64, 167-169, 232`):** حجم `s_sfo_buf[2048]` يقطع ملفات `PARAM.SFO` الكبيرة متعددة اللغات، و`key_tbl + koff` / `data_tbl + doff` قد تلتف في 32-bit على SFO تالف.
  6. **تعلّق السطوع على البطارية (`main.c:651, 742`):** `brightness_max = 3` حتى على البطارية (حيث أقصى مستوى 2)، فلا يلتف ولا يعكس الحد الحقيقي.
- **التعديل المطلوب:** مطابقة أسماء مجلدات/ملفات أدق في `should_skip_init_path()` (فقط مسارات CFW/homebrew لا `disc0:` أو مطابقة كاملة لاسم المجلد)، فحص حدود VRAM وD-cache flush (ومحاولة حفظ/استعادة أو التنبيه)، رفع حد الخيوط إلى 256، التحقق من عودة `sceKernelWaitThreadEnd` و`sceKernelStartThread`، وزيادة `s_sfo_buf` إلى 4 KB مع فحص `koff`/`doff` ضد الالتفاف.

---

### P1-2. زر التأكيد (`X`/`O`) معكوس في نافذة تأكيد التشغيل ومشغل الفيديو ووضع USB
- **الموقع:** [`src/ui.c:3797-3814, 7686-7689`](src/ui.c#L3797-L3814)، [`src/video/videoplay.c:614, 634, 650, 659`](src/video/videoplay.c#L614-L663)، [`src/main.c:366`](src/main.c#L366)
- **المشكلة:**
  1. في نافذة تأكيد إطلاق اللعبة (`draw_launch_confirm`) يُرسَم `[○] Play` عندما `ui->confirm_circle == 1`، بينما `ui.c:3802-3803` تثبّت `confirm = PSP_CTRL_CROSS; cancel = PSP_CTRL_CIRCLE;` — فيضغط المستخدم `○` للتشغيل فُتلغى النافذة، ويضغط `✕` للإلغاء فتعمل اللعبة!
  2. في مشغل الفيديو (`videoplay.c`) ونافذة الاستئناف `"Continue from %s?"`، الأزرار ثابتة على `CROSS`/`CIRCLE` دون احترام `sys_confirm_is_circle()`.
- **التعديل المطلوب:** احترام `ui->confirm_circle` / `sys_confirm_is_circle()` في نافذة تأكيد الإطلاق ومشغل الفيديو وتلميح الخروج من USB.

---

### P1-3. احتجاز دائم في شاشة Standby عند غياب خطاف HOME النواتي (بدون ARK أو فشل `sys_home_init`)
- **الموقع:** [`src/ui.c:7928-7932`](src/ui.c#L7928-L7932)، [`src/main.c:295-303, 559, 866-875`](src/main.c#L559)
- **المشكلة:** `read_pad()` تجرد `PSP_CTRL_HOME` من وضع المستخدم وتعتمد فقط على `sys_home_buttons()`. عندما لا يعمل خطاف النواة (PPSSPP أو فشل إيجاد NID)، لا يمكن أن يُسجَّل `PSP_CTRL_HOME` أبدًا، وإذا دخل التطبيق إلى Standby (يدويًا أو عبر Auto Standby) **يُحتجز المستخدم للأبد بلا زر لفك القفل**.
- **التعديل المطلوب:** إتاحة زر بديل لفك القفل (`START` أو زر الرجوع) مع إظهاره في التلميح عندما لا يكون `sys_home_buttons()` متاحًا.

---

### P1-4. تسرب 4 MB RAM وخيط `psp5_gif` وخامات GU عند إخفاء تبويب الصور/الميديا أثناء عرض GIF
- **الموقع:** [`src/ui.c:775-798`](src/ui.c#L775-L798) (`ui_ensure_visible_tab`)
- **المشكلة:** عند إخفاء Pictures أو Media من Settings أثناء فتح GIF متحرك أو صورة في `TAB_PICTURES`، تعيد `ui_ensure_visible_tab()` تصفير `pic_viewing`/`pic_folder` **دون استدعاء `pic_clear_tex(ui)`** — فيبقى كائن `GifPlayer` (حتى **4 MB RAM** + خيط `psp5_gif` + Semaphore + خامتا GU) عالقًا ومسرّبًا لبقية الجلسة بلا سبيل للوصول إليه! كما لا تُحرّر `ui->vid_thumb` عند مغادرة أو إخفاء `TAB_VIDEO`.
- **التعديل المطلوب:** استدعاء `pic_clear_tex(ui)` وتحرير `ui->vid_thumb` داخل `ui_ensure_visible_tab()` وعند مغادرة `TAB_VIDEO`.

---

### P1-5. عدم استدعاء `logs_init()` و`logs_flush()` مطلقًا في محرك الفيديو
- **الموقع:** [`src/video/MIGRATION.md:9-13`](src/video/MIGRATION.md#L9-L13)، [`src/video/logs.c:199-258, 354-370`](src/video/logs.c#L199-L258)، [`src/video/video.c`](src/video/video.c)، [`src/main.c`](src/main.c)
- **المشكلة:** رغم التفعيل الكامل لمشغل الفيديو في `v1.1.7`، ما زالت `logs_init()` و`logs_flush()` غير مستدعتين في أي مكان؛ فيبقى `s_thread == -1` وتُنفَّذ كتابات السجل (بما فيها كتابة كل 10 ثوانٍ أثناء العرض) متزامنةً على الخيط الرئيسي مع سباق ملفات بين `main`/`psp5_vload`/`psp5_vdec` وتعطل استرداد الكراش `recover()` وغياب `logs_term()` قبل وضع USB.
- **التعديل المطلوب:** استدعاء `logs_init()` عند بدء `main.c`، وإضافة `logs_term()` واستدعاء `logs_flush()` في `app_stop()` قبل USB/Files/Launch، وحماية `logs_note()`/`logs_fail()` بقفل.

---

### P1-6. أخطاء مدير الملفات وحذف ISO وSavedata مع الملفات المحمية Read-Only وتسرب `.psp5bak_N`
- **الموقع:** [`src/files.c:304-318, 454-489, 598-643, 681-684, 1148-1160`](src/files.c#L681-L684)، [`src/scan.c:483-507`](src/scan.c#L483-L507)، [`src/savedata.c:379-431, 1015-1030`](src/savedata.c#L379-L431)
- **المشكلة:**
  1. `OP_DELETE` في مدير الملفات (`files.c:682`) يمرّر **`retry_ro = 0`**، أي أنه لا يحاول إزالة Read-Only أبدًا أثناء الحذف!
  2. `clear_readonly()` في كل من `files.c` و`scan.c` تعدّل `FIO_CST_MODE` فقط دون مسح بت FAT Read-Only (`st.st_attr &= ~0x01` عبر `FIO_CST_ATTR`).
  3. عمليات الاستبدال الذرّي (`files.c:464, 486, 1156`) تستدعي `sceIoRemove(bak)` مباشرةً، فتترك ملفات `.psp5bak_N` (بأحجام تصل لعدة جيجابايت) مسرّبة على كرت الذاكرة عند استبدال ملف Read-Only.
  4. `OP_MOVE` + `ACT_MERGE` (`files.c:608`) تترك الملفات في حالة انقسام (Split-Brain) عند الإلغاء أو امتلاء المساحة، وتُبقي الحافظة `s_clip` بمسارات نُقلت بالفعل عند وجود `skipped_any`.
  5. `savedata.c:delete_tree_safe()` لا تزيل Read-Only إطلاقًا (حذف جزئي يفسد ملف الحفظ دون إعادة مسح القائمة)، ولا تفحص اقتصاص `snprintf` في أسطر `298, 424, 542-543`.
- **التعديل المطلوب:** توحيد دالة `clear_readonly()` بـ `FIO_CST_MODE | FIO_CST_ATTR`، تمرير `retry_ro = 1` لـ `OP_DELETE` والتنظيف، استخدام `remove_file_retry(bak)`، وإضافتها مع فحص قص المسارات في `savedata.c`.

---

### P1-7. مسح صامت لخلفية المستخدم عند ≥48 صورة + تعلّق تدوير السطوع على البطارية
- **الموقع:** [`src/settings.c:188-203, 293-317, 697-704, 858-875`](src/settings.c#L188-L203)، [`src/ui.c:3474-3486, 3611-3617, 8024-8040`](src/ui.c#L3611-L3617)
- **المشكلة:**
  1. إذا كان في `PICTURE/` 48 صورة أو أكثر (`MAX_WALLS`) وكانت `g_wallpaper` هي الصورة #49+ أو من `PSP/PHOTO`/`SCREENSHOT`/مدير الملفات، تبقى `s_wall_sel == 0`، وعند تغيير أي إعداد آخر في Settings **تُمسح `g_wallpaper` إلى `""` صمتًا**.
  2. على طاقة البطارية يرفض PSP مستوى السطوع 4 (`index 3`) ويعيد `2`، فتدور Settings وQuick Settings بين `2 → 3 → 2` للأبد دون الالتفاف إلى المستوى 1.
- **التعديل المطلوب:** حجز خانة إضافية دائمًا لـ `g_wallpaper` (أو تتبّع `s_wall_dirty`)؛ وفحص `scePowerIsPowerOnline()` أو الالتفاف إلى `0` عندما يعيد `sys_set_brightness()` نفس المستوى السابق أثناء الزيادة.

---

### P1-8. تشغيل مقطع موسيقي خاطئ عند الضغط على Play من Quick Settings / Control Center / Standby
- **الموقع:** [`src/ui.c:3630, 3687, 8050, 8121`](src/ui.c#L3630)
- **المشكلة:** تمرر المواضع الأربعة الفهرس `ui->music_sel` مباشرةً إلى `music_play(ui->music_sel)`، بينما `ui->music_sel` فهرس نسبي داخل عرض الألبوم/الفنان/المجلد المختار وليس الفهرس الأصلي للمكتبة (عكس `update_music()` التي تحوّله عبر `music_view_track()`).
- **التعديل المطلوب:** تحويل الفهرس عبر `music_view_track(ui, ui->music_sel)` في جميع المواضع الأربعة.

---

### P1-9. سباق إغلاق خطير في `app_stop()` + سباق `HOME` Popup أثناء السكون + إهمال Sleep/Wake للفيديو
- **الموقع:** [`src/main.c:72-81, 221-284, 579-585, 620-637, 803-820`](src/main.c#L269-L284)، [`src/umd.c:207-232`](src/umd.c#L207-L232)، [`src/system.c:790-861`](src/system.c#L790-L861)
- **المشكلة:**
  1. في `app_stop()` تُستدعى `umd_stop()` (تحذف `s_lock`) ثم `music_term()` (تصفّر `s_scanning = 0`) **قبل** `ui_free()` التي توقف `media_thread` — ما يسبب سباق استخدام Semaphore محذوف في `umd_video()` بل ويوقظ `media_thread` ليبدأ مسح الصور والفيديوهات في منتصف إغلاق التطبيق!
  2. إذا قاطع `power_callback` الخيط الرئيسي بين فحص `s_sleeping` واستدعاء `read_pad()`، تعيد `sys_home_buttons()` تعطيل نافذة HOME النظامية لحظة دخول الجهاز في السكون، كما تتسابق 3 خيوط على `s_popup_off` بلا قفل.
  3. عند تعطيل أنيميشن الإقلاع (`g_boot_anim == 0`) أو في Safe Start، يتخطى الكود `sleep_and_wake()` بالكامل فلا تُستدعى `videoplay_sleep()`/`videoplay_woke()` ولا إيقاف الموسيقى أثناء السكون (مما يكسر مقبض MP4 وMedia Engine بعد الاستيقاظ).
- **التعديل المطلوب:** إيقاف `media_thread` (`ui_media_stop()`) في بداية `app_stop()` قبل `umd_stop()` و`music_term()`؛ إضافة علم `s_home_suspended` ومزامنة `set_popup()`؛ واستدعاء `videoplay_sleep/woke` وإيقاف الموسيقى دائمًا بغض النظر عن `g_boot_anim`.

---

### P1-10. تقطّع 44% في MPEG-2 MP3 بعد M4A + أعطال دورة حياة وحدات الصوت والـ ME (مفعّلة الآن في `v1.1.7`!)
- **الموقع:** [`src/music.c:996-1015`](src/music.c#L996-L1015)، [`src/video/video.c:253-268, 1120-1138`](src/video/video.c#L253-L268)، [`src/video/meboot.c:88-98`](src/video/meboot.c#L88-L98)، [`src/video/hwavc.c:86-104, 135, 304-325`](src/video/hwavc.c#L304-L325)
- **المشكلة:**
  1. `music.c:997`: بعد تشغيل M4A (1024 عيّنة)، يعيد مشغل MP3 استخدام حجز 1024 لإطارات MPEG-2 MP3 (576 عيّنة) ويحشو 448 عيّنة صمت في كل إطار (44% تقطيع).
  2. الآن بعد تفعيل `VIDEO_OPEN_OPTIONS_DEFAULT` افتراضيًا في `v1.1.7` أصبحت مشاكل المسار العتادي حيّة في الإنتاج:
     - `hwavc_decode()` (`hwavc.c:304, 322`) تفحص `info->height <= 512` دون مقارنته بارتفاع `v->frame` المخصّص (`v->h`) → **Heap Overflow** إذا تجاوز ارتفاع H.264 ارتفاع الحاوية!
     - `hwavc.c:135` تحجز `s_ddr = memalign(0x400000, 0x200000)` (**2 MB بمحاذاة 4 MB**) ولا تحررها أبدًا حتى إغلاق التطبيق — كارثية على PSP-1000.
     - `meboot.c:88` لا تصفر `s_cur` بعد السكون فتتخطى إعادة إقلاع ME.
     - `hwlib_down()` لا تُرجع خطأ إذا فشل إيقاف `mpeg_vsh.prx` فينتقل `hw_to_old_route()` لتحميل `MPEGBASE` فوقها (خطر كراش نواة).
     - `video.c:253` تحتفظ بـ `s_modules = 1` بعد إلغاء تحميل وحدات AV في `app_stop()`.
- **التعديل المطلوب:** استدعاء `src_release()` عند تبديل الترميز في `music.c`؛ تمرير `max_h` إلى `hwavc_decode()`؛ إبطال `s_modules` عند `app_stop()` و`meboot` `s_cur` عند الاستيقاظ؛ وفحص نتيجة `hwlib_down()`.

---

### P1-11. تسرب دائم لقنوات الصوت العتادية + Deadlock عند فشل `sceKernelStartThread`
- **الموقع:** [`src/sound.c:206, 538-541`](src/sound.c#L538-L541)، [`src/loader.c:175-177`](src/loader.c#L175-L177)، [`src/umd.c:202-204`](src/umd.c#L202-L204)، [`src/system.c:793-795`](src/system.c#L793-L795)
- **المشكلة:** `sound_term()` تستدعي `sceAudioChRelease()` بلا حلقة إعادة محاولة (تسرب دائم من أصل 8 قنوات عند `SCE_AUDIO_ERROR_OUTPUT_BUSY`)، وتُهمل قيمة إرجاع `sceKernelStartThread()` في 4 وحدات ما يسبب **Deadlock** في `sceKernelWaitThreadEnd()` عند الإغلاق.
- **التعديل المطلوب:** إضافة حلقة retry لـ `sceAudioChRelease()` وحذف الخيط وتصفير `s_thread = -1` فور فشل `sceKernelStartThread()`.

---

### P1-12. ذروة RAM خطيرة على PSP-1000 (18 MB في `preview.c`، و`au[0..1]`/`MAX_MOOV` في الفيديو، و`malloc` بلا فحص في `aac.c`)
- **الموقع:** [`src/preview.c:24, 196-221, 424-446, 544-549`](src/preview.c#L424-L446)، [`src/video/video.c:1257-1259`](src/video/video.c#L1257-L1259)، [`src/video/mp4.c:8`](src/video/mp4.c#L8)، [`src/video/aac.c:142-143, 232`](src/video/aac.c#L142-L143)
- **المشكلة:**
  1. `preview.c:read_media()` تنسخ ملفات حتى 6 MB إلى مخزن ثانٍ بمحاذاة 64 بايت مع بقاء `s_vid` مخصصًا → **ذروة حتى 18 MB** على Heap مساحته 17 MB! كما أن `preview_pause(1)` غير متزامن قبل النوم، وتوجد حلقة لانهائية على ملفات PMF ذات البايتات المتبقية `< 2048 B` (`preview.c:218`)، وكسر صوت `SND0.AT3` الأحادي (`preview.c:127`).
  2. في `video.c` تُحجز `v->au[0..1]` (حتى 648 KB) حتى عندما لا تُستخدم في الوضع البرمجي/العتادي الحديث، و`MAX_MOOV = 16 MB` مفرط لـ PSP-1000، و`aac.c:142-143, 232` لا تفحص فشل `malloc()` إطلاقًا (كراش NULL فوري).
- **التعديل المطلوب:** القراءة مباشرة في `memalign(64, ...)` داخل `art_read_part()`، تقليل `MAX_MEDIA` و`MAX_MOOV` على PSP-1000، فحص `malloc()` في `aac.c`، وإصلاح `preview.c` (`s_vid_end - s_vid_pos < PACKET` وقنوات `sceAtracGetChannel`).

---

### P1-13. أخطاء `LoadExec` (`param.size` ومؤشر مكدس في `sys_recovery`) + سباقات `video.c` و`videomem.c` و`music.c`
- **الموقع:** [`src/launch.c:126-173`](src/launch.c#L126-L173)، [`src/system.c:343-355`](src/system.c#L343-L355)، [`src/video/video.c:214-244, 510, 2064`](src/video/video.c#L214-L244)، [`src/video/videomem.c:21-48`](src/video/videomem.c#L21-L48)، [`src/music.c:69, 530, 1131`](src/music.c#L530)
- **المشكلة:**
  - `launch_homebrew()`, `launch_psn()`, `launch_pops()`, `sys_recovery()` لا تعيّن `param.size = sizeof(param)`، و`sys_recovery()` تمرر `char path[200]` محليًا على المكدس لـ `LoadExec`.
  - حقول غير `volatile` وتمزّق 64-bit `double` (`a_base`) بين خيوط `video.c`؛ واستدعاء `videomem.c` من خيطين بلا قفل مع `strtok()` وكتابة غير ذرّية `PSP_O_TRUNC`؛ وقراءة `s_want_path` في `music.c` بلا `control_lock()`.
  - تجاوز قراءة كومة في `video.c:838-851, 1221-1238` (فيض `ep_off + n * 10` واختيار تدفق `0xE0` مختلف).

---

### P1-14. أخطاء `arkcfg.c` و`scan.c` و`gfx.c` (`NULL` عند OOM)
- **الموقع:** [`src/arkcfg.c:167, 200, 270-325`](src/arkcfg.c#L161-L210)، [`src/scan.c:52-56, 236-286, 315-338`](src/scan.c#L236-L286)، [`src/gfx.c:219-231, 559-592, 825-832`](src/gfx.c#L219-L231)
- **المشكلة:**
  - `arkcfg_load()` تضع `\0` عند `buf[size]` بدل `buf[n]` عند القراءة الجزئية (قراءة ذاكرة كومة غير مهيأة إلى `SETTINGS.TXT` و`flash1:/SETTINGS.TXT`)، و`OutBuf` (8 KB) يقتطع بصمت عند امتلاء `s_extra[64]`، كما تدمّر `arkcfg_save()` قيم `runlevel` وتكتب دون فحص `sys_has_ark()`.
  - `scan.c` تطرح إزاحات PBP بلا فحص (طغيان سالب ~4 GB)، وتحمّل `list.bin` دون ضمان إنهاء السلاسل بـ `\0`، و`pack_time()` بها UB عند `year < 1980`.
  - `gfx.c` (`bind()`, `nine_slice()`, `gfx_dot()`) لا تفحص `NULL` لـ `s_disc`/`s_soft`/`s_ring`.

---

## 4. المشاكل متوسطة الأولوية — `P2` (Medium)

### P2-1. كسر اختبارات `m4a` وغياب الاختبارات الآلية في CI + عدم إعادة بناء `home_plugin` عند `make`
- **المواقع:** [`tools/tests/m4a/test.c:66`](tools/tests/m4a/test.c#L66)، [`tools/tests/m4a/inc/psptypes.h`](tools/tests/m4a/inc/psptypes.h)، [`.github/workflows/build.yml`](.github/workflows/build.yml)، [`Makefile`](Makefile)، [`tools/build.sh:46`](tools/build.sh#L46)، [`tools/setup-wsl.sh`](tools/setup-wsl.sh)
- **المشكلة:**
  1. `tools/tests/m4a/run.sh` **لا يُجمّع حاليًا** (ينقصه تعريف `u16` والتوقيع الجديد ذو 12 معاملًا لـ `m4a_read_tags()`).
  2. `.github/workflows/build.yml` لا يشغّل `sh tools/tests/home_vol/run.sh` ولا `sh tools/tests/m4a/run.sh`، و`setup-wsl.sh` تحمّل `pspdev` دون تحقق SHA256.
  3. تشغيل `make` مباشرةً (كما يوصي `README.md`) **لا يعيد بناء `home_plugin/psp5_home.prx` ولا يحدّث `src/home_prx_data.h`** (يحدث ذلك فقط داخل `tools/build.sh`)، كما ينسى `tools/build.sh clean` حذف `dist-test/`.
  4. العلامتان `-Wno-stringop-truncation -Wno-format-truncation` في `Makefile:8` أخفتا ثغرات قص المسارات في `files.c` و`savedata.c` و`scan.c`.

### P2-2. أخطاء Standby Screen وPSP Go Slider (`#14`) واستنزاف البطارية
- **الموقع:** [`src/main.c:541-693, 711-717`](src/main.c#L541-L645)، [`src/ui.c:8024-8040, 8249-8290`](src/ui.c#L8024-L8040)
- **المشكلة:**
  - `standby_mode()` تعيد `orig_br` دون قيد عند الخروج فتُلغي أي تعديل يدوي للسطوع أجراه المستخدم بـ L/R داخل Standby، وتومض الشاشة للسطوع الكامل في **Pocket Mode** لحظة انتهاء مؤقت النوم قبل `sys_suspend()` مباشرة!
  - عند خروج سنة RTC عن `1980..2043` يُرجع `dt_now() == 0` فتختفي الساعة تمامًا في Standby (بعكس الشريط العلوي).
  - فتح منزلق PSP Go أثناء `sb_dark` يخرج دون تصفير `ui->seek_dir = ui->seeking = 0`.
  - الرسم المستمر عند 60 FPS في شاشة Standby (دون تقييد 100 ms المخطط في `STANDBY_SCREEN_PLAN.md`) يستهلك البطارية سريعًا.

### P2-3. عيوب عارض الصور المتدفق وGIF وTIFF (`src/image.c`)
- **الموقع:** [`src/image.c:1108, 1194, 1720, 1854, 1906, 1919, 2457, 2751-2789`](src/image.c#L2751-L2789)، [`src/ui.c:2941-3001`](src/ui.c#L2941-L3001)
- **المشكلة:**
  1. **GIF ساكن يطلق تحذير GIF متحرك:** `gif_player_open()` تفحص الأبعاد (`> 480×272`) والحجم (`> 2 MB`) **قبل** التأكد من أن `frame_count >= 2`، فتُظهر إشعار `"Static frame: GIF over ..."` حتى على صور GIF الثابتة (إطار واحد)!
  2. `p->finished` في `GifPlayer` (`image.c:2457`) غير `volatile` رغم مشاركته بين `gif_worker_thread` والخيط الرئيسي، وحساب `work_ram` يهمل مكدس الخيط (`32 KB`).
  3. في `load_tiff_file()` (`image.c:1906, 1919`): إذا غطّت الشرائح أقل من `sh` صفًا تبقى بقية `out->px` غير مهيأة (`malloc` بدل `calloc`)؛ و`tag 258` يقرأ `ba[0]` فقط متجاهلاً القنوات ذات الأعماق المختلطة؛ و`fseek(..., (long)off)` (`image.c:1194, 1720`) يفيض على 32-bit؛ و`bmp_extract_mask()` (`image.c:1108`) يفيض `v * 255u` على أقنعة 32-bit عريضة.
  4. في `ui.c:2999`: انتهاء مسح خلفي `media_poll()` (مثل التقاط سكرين شوت أو UMD) يستدعي `pic_clear_tex(ui)` دون شرط فيعيد تشغيل الـ GIF المفتوح من الإطار 0 ويقفز الفهرس بدل مطابقة المسار، ولا يبطل `ui->vid_thumb`.

### P2-4. أخطاء واجهة حذف ISO (`#13`) واختصارات التخصيص والموسيقى
- **الموقع:** [`src/ui.c:1048-1132, 1317-1333, 2012-2139, 3768-3796, 3919-3926, 6298, 7810`](src/ui.c#L1317-L1333)، [`src/scan.c:446`](src/scan.c#L446)، [`src/savedata.c:196`](src/savedata.c#L196)
- **المشكلة:**
  - قائمة الخيارات (`draw_menu`) تبقى مجمدة بعتامة 100% خلف نافذة تأكيد حذف ISO ثم تومض بصفوف فارغة بعد الإغلاق (`ui->menu_anim` لا يُصفّر).
  - `strstr(rel, "..")` في `scan.c:446` و`savedata.c:196` ترفض ملفات شرعية تحوي نقطتين متتاليتين (مثل `Wait...What.iso` أو `SAVE..01`)، وفي `savedata.c` تقطع الحذف في منتصف المجلد.
  - بعد حذف ISO لا تُحدّث ملفات `pins.txt`/`order.txt`/`played.txt`/`tabs.txt`/`lastplayed.txt` وكاش الصور، ويُسقط `loader_stop()` طلب غلاف الألبوم الجاري.
  - اختصار `SELECT -> Music` (`ui.c:3920`) يتجاوز إخفاء تبويب Music/Media!
  - عدم تناسق عصا الأنالوج والتلميح السفلي عند التركيز على لوحة الموسيقى (`music_panel_focus`).

### P2-5. قصور وتجربة استخدام في Settings وUSB وFile Manager وInfo وSavedata
- **المواقع:**
  - [`src/main.c:339-343, 476-496, 820, 901-967, 945, 993`](src/main.c#L339-L343): زر `HOME` مُبتلع تمامًا في شاشات `in_info` و`in_savedata`؛ الخروج (`s_running = 0`) من USB/Files يعيد تشغيل `app_start()` بالكامل قبل الخروج؛ `usb_mode()` تعكس `gfx_term()` قبل `font_term()` عند الفشل؛ إطلاق `.pbp` من مدير الملفات يخطئ تصنيف PS1/PSN ولا يكتب `home.cfg`؛ وفحص `ef0:` في `launch.c:57` حساس لحالة الأحرف.
  - [`src/settings.c:489, 604, 714, 861`](src/settings.c#L489): تكرار `USB Mode` في كل من `CAT_SYSTEM` و`CAT_POWER`؛ تأخر مزامنة `g_ingame_home` بـ 0.35s عند التبديل من Plugins؛ وعدم حجب إعدادات CFW عند `!sys_has_ark()`.
  - [`src/files.c:88-100, 804, 860, 886, 1305, 1680`](src/files.c#L804): سباقات `W.current`/`W.done` بلا حواجز، و`qsort(NULL, 0)` (UB)، وتلف UTF-8 ذي 4 بايت في OSK وقطع UTF-8 عند 76 بايت في عارض النص، وغياب `font_ensure_cjk()` في مدير الملفات، وإسقاط العناصر المحددة بعد 64 (`MAX_CLIP`) بصمت.
  - [`src/savedata.c:719, 1064-1069`](src/savedata.c#L1064): قفزات التمرير المتكررة وفقدان `BG.updated` خارج `MODE_LIST`.
  - [`src/boot.c:236`](src/boot.c#L236) و[`src/osd.c:120-137`](src/osd.c#L120-L137): `boot_run()` تستمر بالرسم إذا تفعّل السكون أثناء الاستيقاظ؛ و`osd_capture()` لا تستخدم fallback الساعة لـ PSP-1000/ARK-4 فتكتب فوق الصور بعد 100 لقطة.

### P2-6. مشاكل الأداء في `gfx.c` و`scan.c` و`videoplay.c` و`music.c`
- **المواقع:** [`src/gfx.c`](src/gfx.c)، [`src/scan.c:67-174`](src/scan.c#L67-L174)، [`src/video/videoplay.c:100-116, 289-295`](src/video/videoplay.c#L100-L116)، [`src/video/video.c:506, 2118`](src/video/video.c#L2118)، [`src/music.c`](src/music.c)، [`src/m4a.c`](src/m4a.c)
- **المشكلة:**
  - `gfx_video_frame()` ترسم الفيديو كشريحة واحدة 480px بدل شرائح 64px (هدر كاش GE 8 KB)؛ و`scan.c` تبحث `O(N²)` في `from_cache()` وتقرأ أدلة ISO 6 مرات لكل لعبة جديدة ولا تحفظ الكاش بعد حذف الألعاب فقط.
  - `videoplay.c`: توقف إجباري 500 ms عند الفتح حتى مع توقف الموسيقى، رفض MP4 الصامت، حجب `HOME` أثناء التشغيل (`videoplay_hold()` غير مستخدمة)، تجمد عند `duration == 0`، انحراف الصوت عند تخطي إطار AAC، و`path[160]` في `scan_vid_dir()`.
  - `music.c` / `m4a.c` / `mp4.c`: عدم فحص `sceIoLseek32 < 0`، فيض `m4a_seek` (`first + spc` وحلقة `O(n)` عند `fixed_size`) و`mp4.c` (`sync_before` قد تعيد `-1`)، حشو صفري قبل أول إطار MP3، علامات ID3v2.4 في `read_tags()`، قص HE-AAC SBR، وعدم عمل `music_play_path()` خارج `MUSIC/` بعد المسح.
  - `sound.c:280`: الاعتماد على نوم 20 ms في `sound_free_custom()` بدل مصافحة صريحة مع `audio_thread`.

### P2-7. مشاكل التوطين (`lang.c`) وتناقضات التوثيق (`README.md` / `README.ar.md` / `tools/covers.py`)
- **المواقع:** [`src/lang.c:76, 560-561`](src/lang.c#L76)، [`src/settings.c:95, 135, 629`](src/settings.c#L629)، [`src/ui.c:4523-4528, 7416`](src/ui.c#L4523-L4528)، [`README.md`](README.md)، [`README.ar.md`](README.ar.md)، [`tools/covers.py`](tools/covers.py)
- **المشكلة:**
  - `S_USB_USBNET` مترجمة للإنجليزية فقط (1/10)؛ `S_STANDBY` إنجليزية في اللغات العشر؛ `"About PSP"`, `"Auto"`, `"1 min".."30 min"` ورسائل رفض الصور/GIF مكتوبة بالإنجليزية مباشرةً رغم وجود `S_CAT_INFO` و`S_AUTO`!
  - كاش عرض التبويبات العلوية (`nav_lang_cached != names[0]` في `ui.c:4523`) يفشل عند التبديل بين الإنجليزية والهولندية لأن `"Games"` مشتركة ويدمجها GCC في `.rodata`، فتُقص كلمة `"Bibliotheek"`.
  - التوثيق متخلف عن `v1.1.7`: `README.md` و`README.ar.md` لا يذكران **الأصوات المخصصة** ولا **دعم GIF وTIFF** ولا **PSP Go slider standby**، ويشيران إلى قسم ملغى (*Settings → PSP5 REMAKE → Language*)؛ كما أن `README.ar.md` ينقصها توثيق حذف ISO وتصفح الصور بالمجلدات وشريط الصوت في قائمة HOME؛ و`tools/covers.py` لا تدعم `.dax` ولا فئات `PSP/GAME/<cat>/<game>`.

---

## 5. التحسينات منخفضة الأولوية والديون التقنية — `P3` (Low & Architecture)

### P3-1. تفكيك الملف العملاق `src/ui.c` (**8,517 سطرًا**) وتوحيد الدوال المكررة
- تضخّم `src/ui.c` من 5,683 سطرًا في `v1.0.5` إلى **8,517 سطرًا** في `v1.1.7`، مما جعل تداخل الحالات سببًا متكررًا لأخطاء `C5`, `H1`, `H3`, `H11`, `M1`, `M6`.
- **التحسين:** تقسيمه إلى `ui_bar.c`، `ui_games.c`، `ui_music.c`، `ui_media.c`، `ui_overlays.c`، `ui_standby.c`، مع توحيد الدوال المكررة (`fmt_size` المكررة 4 مرات، `clear_readonly` المكررة مرتين، `pack_time_dt`، `strip_marks`، `br_build`/`qs_build_brightness`، `OPT_CLOCK`، و`sceImpose` بين `osd.c` و`system.c`).

### P3-2. إزالة إهدار RAM/I/O لـ `PIC0.PNG` (`ui->logo_cur`) والكود والملفات الميتة والمكررة
1. **إهدار حيّ في كل اختيار لعبة:** الدالة `draw_details()` (`src/ui.c:5120`) أصبحت **غير قابلة للوصول (Dead Code)** بعد التصميم الجديد، ومع ذلك ما زالت `loader.c:88` و`ui.c:1490` تقرآن وتفكّان وتخزنان **`PIC0.PNG` (~256 KB)** في كل حركة مؤشر دون عرضه أبدًا!
2. **ملفات مطابقة حرفيًا:** [`src/video/h264rec.h`](src/video/h264rec.h) (525 سطرًا) == `h264rec.c`، و[`src/video/h264lf.h`](src/video/h264lf.h) (342 سطرًا) == `h264lf.c` — تُحذف النسختان `.h`.
3. **أصول وكود ميت (~187 KB):** `src/welcome.h` (29 KB) + `res/WELCOME.JPG` + `tools/make_welcome.ps1`، و`src/logo.h` (158 KB) + `logo_texture`/`logo_draw`/`logo_free`، و`draw_row()`/`draw_details()`/`card_geometry()`، و8/10 حالات من `draw_cc_glyph()`، و`g_control_center`/`config_has_cc_shortcut()` المقفلة على `1`، و**22 سلسلة ميتة** في `lang.h`/`lang.c`، ودوال `mp4.c` الصوتية غير المستخدمة.

### P3-3. نظافة المستودع (Git Hygiene) وتحديث المستندات الداخلية
- إزالة الملفات الثنائية غير اللازمة من تتبع Git: `artifacts/games-redesign.png` (**1.1 MB**)، و26 صورة في `test-out/`، و`RESOURCE-ICONS/`، ومجلد `TEST_VIDEO/` الفارغ.
- تحديث [`src/video/MIGRATION.md`](src/video/MIGRATION.md) (التي ما زالت تدّعي أن `videoplay.c` غير مبنيّ ويستخدم `Texture`).

### P3-4. تحسينات دفاعية ثانوية
- [`src/loader.c:325`](src/loader.c#L325): حماية LRU eviction في `loader_cover_get` من طرد غلاف مرسوم في نفس الإطار (`last_used != stamp`).
- [`src/config.c:55-177`](src/config.c#L55): تحليل `psp5.cfg` سطرًا بسطر بدل `strstr()` غير المثبتة، وتقييد `n` قبل `sceIoWrite()`.
- [`src/main.c:755, 1063`](src/main.c#L755): عدم تشغيل `homeplugin_sync()` في Safe Start أو دون ARK، وإضافة تأخير تفريغ الكاش 50 ms قبل `launch_entry()`.
- [`src/gfx.c:48, 834`](src/gfx.c#L48)، [`src/info.c:312`](src/info.c#L312)، [`src/osd.c:200`](src/osd.c#L200)، [`src/files.c:970, 1082`](src/files.c#L970)، [`src/lang.c:999, 1019`](src/lang.c#L999)، [`src/theme.c:447`](src/theme.c#L447): فحوص دفاعية خفيفة (أبعاد `tex_create`، قص `gfx_clip` السالب، استنزاف `osd_take_charge_wake` في USB/Files، تمييز `S_F_DIR_EXISTS` في إعادة تسمية مجلد، وتقييد `L()`/`lang_from_code()`/`utf8_len()`).

---

## 6. خطة التنفيذ المقترحة حسب الأولوية (Action Roadmap)

| المرحلة | النطاق | البنود | الأثر المتوقع |
|---|---|---|---|
| **المرحلة 1 (عاجل — قبل `v1.1.8`)** | أمان البيانات، استقرار النواة/الخيوط، منع الكراشات الحتمية، وحسم الترخيص | `P0-1` إلى `P0-11` | منع مسح `PLUGINS.TXT` وفقدان ملفات Move، القضاء على UAF وسباق `qsort` وكراش Settings وSearch، إصلاح PSP Go، تأمين محرك الفيديو، وحل تعارض GPL-3.0 |
| **المرحلة 2 (استقرار العتاد وذاكرة PSP-1000)** | بلجن `home_plugin`، أزرار التأكيد، GIF/Wallpaper، `logs_init`، والصوت/الفيديو | `P1-1` إلى `P1-14` | عمل موثوق لـ `psp5_home.prx` داخل جميع الألعاب، منع تسرب 4 MB GIF وقنوات الصوت وذروة 18 MB، إصلاح Read-Only وSleep/Wake وتقطّع MP3 |
| **المرحلة 3 (اختبارات CI، بطارية، أداء، وتوطين)** | إصلاح `m4a` test وربط CI و`Makefile`، بطارية Standby، TIFF/GIF/Scan، والترجمات | `P2-1` إلى `P2-7` | بناء متكامل ومختبر آليًا في CI، توفير بطارية Standby، تسريع المسح والفيديو، وإغلاق ثغرات التوطين والتوثيق |
| **المرحلة 4 (إعادة الهيكلة وتنظيف المستودع)** | تفكيك `ui.c` (8.5K LOC)، وقف فك `PIC0` الميت، وحذف الملفات المكررة والثنائية | `P3-1` إلى `P3-4` | صيانة أسهل بكثير، توفير ~256 KB RAM حيّة + ~200 KB كود ميت، ومستودع نظيف |
