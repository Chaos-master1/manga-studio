# تحليل المنافسين — Crow Studio
**الإصدار:** v1 · **تاريخ التجميع:** 2026-12-26 · **الغرض:** تحديد التموضع (هل إحنا على تاني طريق ولا منافس مباشر)

> **كل رقم تحت عليه المصدر والتاريخ.** اللي ماشفتوش من مصدر رسمي عليه `[needs verification]`.
> **تصحيح سجلته على نفسي:** في الجولة الأولى قلت "مفيش منافس بيعمل print + webtoon + 3D مع بعض" — **ده كان غلط**. CSP EX 5.2.2 بيغطي 5 من 6 من النقاط اللي كنت بشوفها تمايز.

---

## 1. الحكم المختصر

**إحنا منافسون مباشرين، مش على طريق تاني.**

الاختبار: *هل في رسّام محترف يقول "مش قادر أعمل كذا في CSP"؟* الإجابة الموثقة: لأ على معظم الشغل. نفس الـ job-to-be-done، نفس الصيغ، نفس المشتري، ونفس مرجع السعر. CSP عليه **70 مليون cumulative shipments** (celsys.com, 2026-12-01) بهامش تشغيلي **38.3%** (Q3 FY2026, 2026-11-06). إحنا داخلين على سوق集中度 عالية جدًا بمنتج من غير distribution.

اللي فضل فعلاً **حصين** — أربع حاجات بس، مش ست:

| # | التمايز | ليه حصين | الثقة |
|---|---------|----------|-------|
| 1 | **AI محلي 100% (ONNX/DirectML)** | CSP بتبعت الصورة على سيرفرهم: "*16 This function transmits an image to a server with an installed AI module… A network connection is necessary" (functional_list). و Celsys سحبت الـ generative AI رسميًا في 2022-12-02 بعد اعتراض مجتمعي | عالية |
| 2 | **Provenance + Compliance preflight** | مفيش منافس واصل عنده وسم طبقة عليها `aiProvenanceTag` ومنع تصديرها ([src/app/CompliancePreflight.cpp:239](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/CompliancePreflight.cpp#L239)) — وده بقى مطلوب تجاريًا مش أخلاقي بس | عالية |
| 3 | **خطوط LT cel-shaded حقيقية من 3D** | CSP "Convert 3D images to lines" بتحويل raster/vector extraction مش shading pipeline حي — وشكاوى موثقة: "only dirty lines remain" (ask.clip-studio.com id=107960)، "very pixelated no matter what size and dpi" (id=98121). *دي تقارير مستخدمين مش إقرار رسمي* | متوسطة–عالية |
| 4 | **تخزين مفتوح وقابل للفحص** | `.clip` مقفول: "No other software opens .clip files. It is proprietary to Celsys" (ask.clip-studio.com id=40574). إحنا SQLite WAL + blob store بـ SHA-256 | عالية |

اللي **انهار** من قائمة تمايزي السابقة: VRM import، فيزياء شعر/قماش، vector eraser، webtoon slicing، CMYK، multi-page — **كل دول في CSP EX**.

**تصحيح (2026-12-26، تحقق مستقل):** حطيت **PDF export** في قائمة المنهار — ده **كان مبالغة**. CSP عندها PDF export وbleed **في مسار الـ fanzine/multi-page** بس، ووثيقة الـ PDF export نفسها بتعدد metadata + page layout + compression **بلا أي bleed/trim/crop-mark موثّق لملف PDF**. إحنا عندنا TrimBox/BleedBox patching صريح على مستوى الـ PDF — ده **بقيّة تمايز حقيقية** (متوسطة القوة، مش عالية). الـ CMYK multi-page **لسه منهار**.

---

## 2. مصفوفة الوظائف

المعايير: ✅完善 = كامل · ⚠️基础 = موجود بس سطحي · ❌无 = معدوم · 🔜 = مخطط

### 2.1 النواة الفنية

| البند | Crow Studio | CSP EX 5.2.2 | Krita 5.x | ibisPaint (Win) | Procreate | MediBang | FireAlpaca/SE |
|---|---|---|---|---|---|---|---|
| Blend modes | ⚠️ **12** ([DocumentModel.h:533](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/DocumentModel.h#L533)) | ✅ **28** طبقات + **7** للأدوات فقط (Black/White burn, Erase, Compare density, Background, Replace alpha) — [Blending_modes.htm](https://help.clip-studio.com/en-us/manual_en/180_layers/Blending_modes.htm) ✔ 2026-12-26. **تصحيح: كان مكتوب 29** | ✅ **مفيش رقم رسمي منشور** — التوثيق يجمعها في 10 عائلات بلا عدّ. **تصحيح: كان مكتوب ~60** | ⚠️ [needs verification] | ⚠️ [needs verification] | ⚠️ | ⚠️ |
| Vector layer حقيقي | ⚠️ StrokeEngine بـ Clipper2 ribbon polygons — قدرة فعلية لكن **مش مُسمّاة vector layer** | ✅ Pinch/Redraw/line-width/vector eraser/SVG export | ⚠️ Bezier only | ⚠️ | ⚠️ | ❌ | ❌ |
| Adjustment layers | ❌ **صفر** (grep على DocumentModel) | ✅ 8 أنواع | ✅ | ❌ | ⚠️ | ⚠️ | ❌ |
| طبقة نص + shaping | ⚠️ HarfBuzz بس **Han + Latin فقط** ([JapaneseTextShaper.cpp:541,581](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/core/text/JapaneseTextShaper.cpp#L541)) | ✅ + ruby/furigana | ⚠️ | ⚠️ | ⚠️ | ⚠️ 500+ fonts | ❌ |
| Balloon/text داخل بالونة | ⚠️ `painter.drawText` عادي بدون shaping ([PageRenderer.cpp:1788](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/PageRenderer.cpp#L1788)) | ✅ | ❌ | ⚠️ | ❌ | ⚠️ | ❌ |
| Animation timeline | ❌ | ✅ cels + FPS + track edit | ✅ | ⚠️ GIF | ⚠️ | ❌ | ❌ |
| PSD round-trip بنص طبقات | ⚠️ minipsd import + exporter؛ **النص بيرجع raster** `[needs verification]` | ✅ نص CSP يطلع PSD | ⚠️ | ❌ | ⚠️ | ⚠️ | ❌ |
| Tile-based raster backend | ❌ مفيش — raster تقليدي | ⚠️ 2GB min / 8GB recommended (dl/system) = مش GPU-resident | ⚠️ | ⚠️ | ⚠️ | ⚠️ | ⚠️ |
| Latency قياسي pen→pixel | ❓ **مُعطّل — ما قسناهوش خالص** | ❓ | ❓ | ❓ | ❓ | ❓ | ❓ |

### 2.2 ثلاثي الأبعاد

| البند | Crow Studio | CSP EX | VRoid Studio | Magic Poser / DesignDoll |
|---|---|---|---|---|
| VRM import | ✅ 0.0 + 1.0 | ✅ **من Ver 3.0 (2024-03-14، رسمي)** | ✅ مصدر/تصدير | ❌ |
| GLB/glTF/FBX/OBJ | ✅ | ✅ FBX/LWO/OBJ/GLTF/GLB/VRM/BVH/STL؛ **PMX لأ** | ⚠️ | ⚠️ |
| VRMA playback | ✅ | ❌ `[needs verification]` | ⚠️ | ❌ |
| Cloth/hair physics | ✅ SpringBone Verlet + Jolt | ⚠️ **موجودة** ("Physics simulation" في release notes 5.2.0) بس بتتنطى off للأداء في VRM (article 10118) | ⚠️ | ❌ |
| IK حي | ✅ ozz `IKAimJob`/`IKTwoBoneJob` | ⚠️ posing يدوي | ⚠️ | ✅ متخصص |
| Cel shading حي multi-pass | ✅ 4 passes (ink/tone/backdrop/speedline) | ❌ — line extraction بس | ❌ | ❌ |
| Raytracing / AO | ✅ tinybvh RTAO | ❌ | ❌ | ❌ |
| Depth-synced speedlines | ✅ | ❌ | ❌ | ❌ |
| Sturinga/تصدير كـ reference layer | ✅ | ✅ | ❌ | ❌ |

### 2.3 الطباعة والرقمي

| البند | Crow Studio | CSP EX | Krita | ibisPaint | Procreate |
|---|---|---|---|---|---|
| TrimBox / BleedBox في PDF | ✅ patching صريح ([PdfPageBoxPatch.h:12](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/io/PdfPageBoxPatch.h#L12)) | ⚠️ **bleed موجود بس مش في مسار PDF**: الدليل الرسمي يذكرو في إعدادات الـ fanzine/multi-page بس — "(1)Binding (finish) size… You can also change **Bleed width** here" و"Bleed width is commonly set between **3.0 mm - 5.0 mm**". خانة PDF export الموثّقة = metadata + page layout + compression، والتلوين عبر إعدادات تصدير عامة. **مفيش bleed/trim/crop-mark موثّق لملف PDF نفسه** — [Exporting_multi-page_projects.htm](https://help.clip-studio.com/en-us/manual_en/570_pages/Exporting_multi-page_projects.htm) ✔ 2026-12-26 | ❌ | ✅ **bleed guides موثّقة**: "the three guidelines are known as **inner frame**, **final size**, and **bleed width of the manga manuscript**" — [lecture 184](https://ibispaint.com/lecture/index.jsp?no=184) | ⚠️ bleed/soft-proof: **[needs verification]** |
| `/Direction /R2L` | ✅ | ⚠️ "Change binding point" بس | ❌ | ⚠️ | ❌ |
| ICC `/OutputIntents` `/GTS_PDFX` | ✅ | ❓ `[needs verification]` | ⚠️ | ❌ | ❌ |
| CMYK TIFF حقيقي | ✅ ([TiffWriter.h:19](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/io/TiffWriter.h#L19)) | ⚠️ CMYK import/export + preview؛ **separations كاملة؟** `[needs verification]` | ✅ LittleCMS | ✅ export | ⚠️ |
| حفظ الأسود النقي K-only | ✅ [ColorManager.h:37](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/core/color/ColorManager.h#L37) | ❌ مش موثق | ❌ | ❌ | ❌ |
| Gamut highlight / soft proofing | ✅ gamut highlight + K-only | ❌ للـ gamut highlight المشروط؛ عندهم "color proofing" عام ⚠️ | ✅ **تصحيح ضدنا:** Krita عندها صفحة **Soft Proofing** رسمية (ICC-based، "works only with Canvas Graphics Acceleration enabled") + CMYK عبر Color Management — [soft_proofing](https://docs.krita.org/en/user_manual/soft_proofing.html) · [colors](https://docs.krita.org/en/general_concepts/colors.html) ✔ 2026-12-26 | ❌ | ⚠️ **لا soft proofing موثّق** (CMYK profiles + ICC import ✔ بس) |
| Webtoon slicer + preview هاتف | ✅ | ✅ EX | ❌ | ⚠️ | ⚠️ |
| PDF/E-book export | ✅ | ✅ batch | ⚠️ | ⚠️ | ⚠️ |

### 2.4 AI والتعاون والسحابة

| البند | Crow Studio | CSP | Krita | ibisPaint | MediBang | AI-native (Anifi/Daft/…) |
|---|---|---|---|---|---|---|
| استنتاج محلي offline | ✅ ONNX + DirectML + Ollama/ComfyUI/sd.cpp | ❌ **cloud فقط** | ⚠️ extensions اختيارية | ❌ | ❌ | ❌ |
| Depth pass محلي | ✅ Depth-Anything-V2 | ❌ | ❌ | ❌ | ❌ | ⚠️ |
| Upscale محلي | ✅ Real-ESRGAN 4× | ❌ | ⚠️ | ❌ | ❌ | ⚠️ |
| BYOK + keystore مشفر | ✅ DPAPI | ❌ | ❌ | ❌ | ❌ | حساب SaaS |
| AI provenance tag | ✅ | ❌ | ❌ | ❌ | ❌ | ⚠️ |
| Asset marketplace | ❌ **138 material بس** ([library/*.built-in.json](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/library)) | ✅ **1000 new/month** + 10,000+ free + **14.159M creator-platform users** | ⚠️ brushes | ✅ | ✅ | ❌ |
| Cloud backup / sync | ⚠️ autosave محلي بس | ✅ + Companion mode | ❌ | ✅ | ✅ | ✅ |
| iPad / Android | ❌ | ✅ | ⚠️ tablet | ✅ | ✅ | ⚠️ |
| macOS | ❌ (`Q_OS_WIN` في ملف واحد بس، لكن D3D11/WIC/DPAPI = Windows فعليًا) | ✅ | ✅ | ✅ | ✅ | ⚠️ |

---

## 3. Porter خمس قوى

| القوة | التقييم | السبب |
|---|---|---|
| **تهديد الداخلين الجدد** | **ضعيف للمنافسين الكبار / قوي ضدنا** | حواجز تقنية مش هي المشكلة — Qt + D3D11 + ONNX متاحة. الحاجز الحقيقي هو ecosystem الـ assets وشبكة المطورين اللي بنوها على 15 سنة. |
| **قوة المورّد** | **متوسطة** | اعتماد على Qt6 (LGPLv3) و D3D11 و ONNX Runtime. deps كلها vendored تحت `third_party/`، بس **Qt6 = التزام ترخيص ما اتنفّذش** (مفيش THIRD_PARTY_NOTICES). |
| **قوة المشتري** | **قوية جدًا** | Switching cost واطس للمبتدئ ومرتفع للمحترف (بيبلعوه assets + الـ .clip نفسه). والعميل اللي بيوقع NDA هو الاستثناء الوحيد اللي عنده سبب يجيلنا. |
| **تهديد البدائل** | **متوسطة–قوية** | البدائل مجانية: FireAlpaca freeware commercial-use، Krita مجاني، JUMP PAINT مجاني بـ800 screentone (Shueisha). وفي الاتجاه التاني: استوديوهات بتسلّم PSD لـ Photoshop بعد CSP — "Draw in CSP, then add filters or rewrite text in Photoshop" (clipstudio.net). |
| **شدة التنافس القائم** | **قوية** | "一超多强": CSP فوق الجميع، وراهُ Krita/Procreate/ibisPaint/FireAlpaca/MediBang متقاربين. في شريحة الـ AI-comic، **Dashtoon Studio اتقفل في 15 أغسطس 2026** — سوق بيتطهّر بالعافية. |

**الحكم على جاذبية السوق: متوسطة–منخفضة** للسوق العام، **متوسطة** لشريحة "NDA / print-first / offline-only".

---

## 4. التسعير

| المنتج | مجاني | شهري | مدى الحياة | نوع التسعير |
|---|---|---|---|---|
| **Crow Studio** | ❌ (مفيش مبيعات أصلًا) | — | ❌ | **غير مُحدَّد** |
| CSP | Debut (bundle) | EX $8.99 · PRO $4.49 | **EX $277 / PRO $63** (Ver 5.0) | Freemium + اشتراك + perpetual متقادم |
| Krita | ✅ كامل | — | — | مفتوح |
| Procreate | — | — | **$12.99** ✔ ([App Store](https://apps.apple.com/us/app/procreate/id425073498)، 2026-12-26) · "No subscriptions. Exclusively from the App Store" | دفعة واحدة |
| FireAlpaca | ✅ freeware commercial ✔ ("free for both personal and commercial use") | — | SE **$39.99** ✔ one-time، "no subscription… no ads, feature restrictions"؛ الإضافة الموثّقة = **Layer mask** + **Project** multi-page. **REFUTED: "SE بتضيف halftone"** — الـ halftone وB5 templates في سجل التحديثات المجاني | Freeware + paid |
| ibisPaint | ✅ + Premium · **تقييد موثّق: "One hour per day"** في الـ Demo | **$4.49/شهر** أو **$27.99/سنة** ✔ | Pro **$62.99** one-off ✔ | Free tier مدفوع بالأعلى |
| MediBang | ✅ "MediBang Paint for Desktop is a **FREE** digital painting and comic creation software" ✔ | Premium USD **[needs verification]** (القائمة الرسمية ين-only من 2023-06-26: ¥2,480/سنة) | نسخة الديسكتوب على Steam **$22.99** (مخفضة $16.09 وقت القراءة) ✔ | Free + one-off + sub |
| Magic Poser | ✅ | — | **$9.99** | أداة مساعدة |
| DesignDoll | ⚠️ | — | **$79** | دفعة واحدة |
| PoseMy.Art | تجريبي | — | **$99.99** (يحتاج نت) | SaaS perpetual |

**معلومة هي الأهم استراتيجيًا:** Celsys رفعت perpetual ~10% في **2026-01-28** (EX $258→$277)، و**تحديثات 5.2.x للـ subscribers فقط** — نص الصفحة الرسمية: "(Ver. 5.2.0) **for subscribers** (Annual and monthly subscription plans or the Update Pass)" (release notes, 2026-12-26). IR بتاعهم: المشترك ¥579M/شهر مقابل one-time ¥232M — **الاشتراك بقى 2.5×** (monthly-report, 2026-12-21). Churn **4.9%**.

> **ده الوهج الوحيد اللي عندنا في التسعير:** موجة غضب من subscription-ization. احنا نقدر نبيع perpetual حقيقي. **بس** — لازم نبقى متأكدين إننا نقدر ندعم ده ماليًا؛ Celsys نفسها سحبت الـ perpetual من التحديثات لأنها ما لحقتش.

---

## 5. مصفوفة التموضع (أربع مربعات)

محاور: **عمق خط الإنتاج/الطباعة** (رأسي) × **ملكية محلية offline** (أفقي).

| | **offline + مفتوح** | **cloud / ecosystem** |
|---|---|---|
| **عمق إنتاج print عالي** | 🎯 **Crow Studio** ← المربع الفاضي الوحيد فعلًا | **CSP EX** ← المسيطر، بس بيطلع من المربع (AI على سيرفرات + perpetual متقادم) |
| **عمق print متوسط** | Krita · FireAlpaca SE · Procreate | MediBang · ibisPaint · JUMP PAINT |
| **بدون عمق print** | Magic Poser · DesignDoll · VRoid | Dashtoon (مقفل) · Anifi · Daft · AI-comic SaaS |

**القراءة:** مش إحنا على تاني طريق — إحنا في **نفس اللعبة بس في مربّع سكنه فاضي**. الفرق بين "طريق تاني" و"مربع فاضي": الطريق التاني معناه مفيش طلب؛ المربع الفاضي معناه طلب موجود والجميعات مش داخلاه لأنها مش مربحة لهم. **المربع الفاضي خطر مش فرصة** لو العرض أقل من تكلفة البناء.

---

## 6. استنتاج استراتيجيات المنافسين

| المنافس | الحركة الأخيرة (2026) | النية المستنتجة | أثرها علينا | الثقة | الرد |
|---|---|---|---|---|---|
| **CSP / Celsys** | Ver 5.0 عالميًا 2026-03-11 · 5.2.0 "paint on 3D head/hand models" · سحب perpetual من الميزات · IR بيتوقف من 2027 | تحويل CSP لمنصة خدمة مستمرة + تعميق 3D posing + قفل ecosystem | **خطر وجودي:** كل ميزة بنطرحها بعد 6 شهور بتبقى default عندهم | عالية | سباق على الحاجات اللي ما يقدروش عليها قانونيًا/تقنيًا (offline AI، provenance، open format) — مش على الميزات |
| **Krita** | تطوّر AI plugins مجتمعيا، مفتوح بالكامل | الاستحواذ على شريحة الـ pro-ethical | بيشاركنا نفس الـ value proposition بس بدون manga tooling | متوسطة | نتفوق عليهم بـ panel/balloon/print؛ لازم ندعم العربية والفارسية في الـ shaping قبل ما يدعموها |
| **Procreate** | **نسخة Mac معلنة ومش نازلة** ✔ — كلام موظف 2026-03-19: "Developing both projects simultaneously means that **Procreate 6 & Procreate Mac will not be released this year**… most likely arriving in **2027**" ([folio 64317](https://folio.procreate.com/ideas-suggestions/64317)) | التوسّع من iPad لسطح المكتب | لو نزلت بـ print tooling بتسرق الـ hobbyist-pro | **عالية** على حالة "مش نازلة" · متوسطة على 2027 | نافذة **~12–18+ شهر** قبل ما يوصلوا للـ pre-press — و**Procreate ما عملتهاش لحد دلوقتي** (CMYK profiles + ICC import + PDF out ✔، بس **لا soft proofing ولا bleed موثّقين**) |
| **ibisPaint** | templates بـ bleed + CMYK + 3D pose materials على Windows | احتلال نفس الشريحة بسعر أقل/مجاني | المنافس التاني الأخطر علينا بعد CSP | عالية | — |
| **Dashtoon** | **قفلت الـ Studio في 2026-08-15** وحوّلت creators لـ Frameo (فيديو) | AI-comic SaaS مش قابل للاستمرار كمنتج مستقل | **دليل على إن "AI بيولّد manhwa" مش بيزنيس** — وده في صالحنا | عالية | لا تبني pitch على generation. ابنِ على **control**. |
| **VRoid (Pixiv)** | v2.18.1 طلع 2026-12-24، مجاني | تظل مصدر VRM | **حليف مش منافس** — هم بيملوا الـ 3D content عندنا | عالية | نعمل compatible VRM import الاختباري ونشجع مجتمعات VRoid |
| **JUMP PAINT (Shueisha)** | مجاني، 800 tone، علامة Shonen Jump | قفل الـ on-ramp للهواة | بيمنعنا نوصل للمبتدئين بدري | متوسطة | ماننافسهمش على المبتدئين؛ نستهدف اللي **كبر** ووصل لسقفهم |

---

## 7. فجواتنا الحقيقية (من الكود، مش من الوارد)

دي أخطر جزء في الملف لأن `FINAL_REPORT.md` **مفيهوش قسم قيود خالص** — بحثت عن Deferred / Not implemented / Known limitation / Caveat / TODO: صفر.

| الفجوة | الدليل | الأثر التجاري |
|---|---|---|
| **12 blend mode مقابل 28 في CSP** (+7 للأدوات) و**رقم غير منشور** لـ Krita | DocumentModel.h:533 + [Blending_modes.htm](https://help.clip-studio.com/en-us/manual_en/180_layers/Blending_modes.htm) | محترف هيستقفل أول 10 دقايق |
| **ولا adjustment layers** | grep = صفر | مستحيل nِon-destructive grading |
| **مساران متباينان للنص داخل نفس البالونة** | تصحيح لادّعاء سابق: الفرع **العمودي** يستخدم الـ shaper الحقيقي ([PageRenderer.cpp:1724-1727](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/PageRenderer.cpp#L1724))، لكن الفرع **الأفقي** يمرّ على `QPainter::drawText` مباشرة بدون shaping ([PageRenderer.cpp:1788](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/PageRenderer.cpp#L1788))، والـ ruby الأفقي سطر واحد متوسّط ([PageRenderer.cpp:1796-1804](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/PageRenderer.cpp#L1796)) | نفس المستند يعطي مخرَجًا بصريًا مختلفًا حسب مفتاح الاتجاه؛ أي سكربت غير HAN/LATIN = مكسور |
| **main.cpp = 15,527 سطر والاختبارات كلها جواه** | [src/app/main.cpp:157](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/main.cpp#L157) | تكلفة تغيير عالية جدًا؛ يستحيل onboard حد |
| **4 commits / ~151 تغيير غير مُودَع** | git status snapshot | خسارة عمل + مفيش تاريخ قرار |
| **ولا CI** | مفيش workflows | مفيش ضمان إن الـ 363 assertion لسه شغالة على جهاز تاني |
| **Qt6 LGPLv3 بدون THIRD_PARTY_NOTICES** | بحث عن الملف = مش موجود | **التزام قانوني غير مُنفَّذ** — يجب قبل أي بيع |
| **مفيش installer / code signing / auto-update** | مفيش artifacts | SmartScreen + مستحيل توزيع |
| **Latency pen→pixel غير مقاس** | مفيش benchmark | لو الرقم وحش، كل الباقي ملوش لازمة |
| **التطبيق غير قابل للترجمة فعليًا** | **229** مواضع نص للمستخدم بـ QStringLiteral في **15 ملف** (setText 87 · QLabel 98 · setToolTip 18 · setWindowTitle 14 · addAction 6 · placeholder 6) مقابل **43** نداء tr() منها **9 على مفاتيح داخلية** (`tr("baseVrmPath")`) و**22 بس** prose حقيقي + **صفر QTranslator/installTranslator** في `src/` + صفر `.ts/.qm` | تغطية ترجمة ≈ **9%**. الإصلاح ميكانيكي (يوم–يومين) ليس إعادة كتابة |
| **لا علىboarding ولا مستخدم docs** | `grep firstRun\|onboard\|welcomeDialog\|gettingStarted\|interactiveTutorial` على `src/` = **0 matches**؛ ولا مستخدم في `docs/` | المبتدئ يفتح على واجهه غير معلّمة |
| **ولا CI / ولا installer / ولا signing / ولا auto-update** | `.github/workflows` غير موجود؛ `find *.iss *.nsi *.wxs *msix` = صفر؛ ولا `dist/` | **مستحيل التوزيع حاليًا** — والـ exe يحتاج Qt6 bin على PATH يدويًا |
| **Latency pen→pixel غير مقاس** | مفيش benchmark | لو الرقم وحش، كل الباقي ملوش لازمة |
| **مفيش animation timeline** | — | CSP و Krita كسبانين في شريحة المانجا/الأنيميشن الخفيف |
| **138 material مقابل "1000 new/month" عند Celsys** | library + clipstudio.net | **الفجوة الحقيقية مش تقنية — هي مجتمع** |
| **138 material مقابل "1000 new/month" عند Celsys** | library + clipstudio.net | **الفجوة الحقيقية مش تقنية — هي مجتمع** |

**إثبات إيجابي سجّلته بنفسي:** شغّلت `--selftest` بمسار vcpkg Qt على PATH وقريت `%APPDATA%/MangaStudio/MangaStudio/logs/studio-2026-12-26.log` — `Self-test PASS (363/363 assertions verified)` بتاريخ نفس اليوم. رقم الـ GUI (43/43) من تشغيل سابق **ما أعدتوش النهارده**.

---

## 8. الاستراتيجية ثلاثية الطبقات

### الطبقة 1 — Catch-up (إلزامي، من غير ده مش قابل للبيع)

| # | البند | أولوية | الجهد |
|---|---|---|---|
| C1 | **THIRD_PARTY_NOTICES + رخصة Qt6 LGPL (relinkable dynamic + نص الترخيص)** | 🔴 **حاجز قانوني قبل أي إطلاق** | صغير (1–2 يوم) |
| C2 | Blending modes → **28+** (يطابق CSP EX، [المصدر](https://help.clip-studio.com/en-us/manual_en/180_layers/Blending_modes.htm)) | 🔴 | متوسط (3–5 يوم) |
| C3 | Adjustment layers (curves / levels / hue-sat / tone-curve / posterize / invert) | 🔴 | كبير (2–3 أسبوع) |
| C4 | Text shaping داخل البالونة + توسيع للفارسية والعبرية والهندية عبر HarfBuzz (البنية موجودة) | 🟠 | متوسط |
| C5 | **قياس pen-to-pixel latency + tile backend لو الرقم > 20ms** | 🔴 | قياس: يوم. Backend: شهر |
| C6 | Installer + Authenticode + auto-update + CI على GitHub Actions | 🔴 | متوسط (أسبوع) |
| C7 | تفكيك main.cpp (test harness خارج ملف الدخول) | 🟠 | كبير لكنه يفتح التطوير |
| C8 | اسم الموديل + الترخيص داخل وسم AI provenance في الـ UI | 🟠 | صغير |

### الطبقة 2 — Differ (نقاط البيع اللي CSP ما تقدرش تقلّدها بسهولة)

| # | البند | ليه صعب عليهم |
|---|---|---|
| D1 | **Local AI بالكامل + "no telemetry" كعقد مكتوب** | عندهم التزام SaaS revenue (¥579M/شهر)؛ نقل AI محلي = كانibalيزيشن |
| D2 | **Compliance preflight + provenance + سجل قرارات قابل للتصدير** | مطلوب من publishers والـ IP holders دلوقتي، ومفيش منتج ثانٍ عنده ده |
| D3 | **`.crowpack` marketplace مفتوح + استيراد assets من مصادر مرخصة** | ده ردّنا على الـ 1000/month: نفتح التنسيق بدل ما نبني مكتبة |
| D4 | **Perpetual حقيقي + تحديثات فعلية** | يستغل غضب المستخدمين من الاشتراك؛ **مع تحذير مالي** |
| D5 | **خطوط LT رباعية الـ passes مع depth sync + RTAO كمنتج موثّق بالصور** | CSP extraction بيتشكى منه (id=98121، id=107960) — بس لازم **نثبّت** بالدليل البصري مش بالكلام |
| D6 | **فتح `.crowproj` (SQLite) + توثيق الـ schema** | الـ lock-in نقطة ألم موثقة (id=40574) |

### الطبقة 3 — Innovate (blue ocean، تحقّق رخيص الأول)

| # | الفكرة | طريقة التحقق |
|---|---|---|
| I1 | **3D كـ "stage" فيزيائي داخل أداة طباعة** — pose + cloth + lighting تتجمّد كمرجع قابل لإعادة النشر مع تعديل الكاميرا | 10 رسّام manga محترفين، نسخة alpha، مراقبة 3 جلسات |
| I2 | **خط إنتاج مساعد لفرق assistants** (18-state assist machine موجودة) مع handoff نظيف | مقابلات مع 5 مساعدين استوديو |
| I3 | **اختبار صفحات كاملة لـ preflight المطبعة محليًا** (box colors + ink coverage + bleed) | شراكة مع مطبعة واحدة |
| I4 | **استيراد assets من مجتمعات VRoid** لتعويض المكتبة | سكربت تحويل + اختبار 50 موديل |

---

## 9. حجم السوق (مراجع، بلا مبالغة)

| المقياس | الرقم | المصدر/التاريخ |
|---|---|---|
| مانجا اليابان 2025 | ¥692.5B، **−1.7% — أول انكماش من 2017**، رقمي 76.1% | جمعية ناشري المانجا، 2026 |
| WEBTOON Entertainment FY2025 | إيراد $1,382.7M · **صافي خسارة $373.4M** · ~160M MAU | تقريرها المالي FY2025 |
| Digital art software | $5.84B → $13.26B (توقّعات) | [needs verification — تقديرات متضاربة] |
| **CSP** | **70M shipments · +26.5% YoY · >80% خارج اليابان · 11 لغة** | celsys.com, 2026-12-01 |
| Celsys Q3 FY2026 | ¥8,068.5M (+15.5%) · OP ¥3,092.2M (**38.3% margin**) | ta_2026-1106en.pdf |

> **ملاحظة منهجية:** أرقام "webtoon market size" المتداولة ($11.53B / $14.44B / $3.7B) **متناقضة لدراسة ما ينفع تستند عليها** — baselines مختلفة. ما استخدمتهاش في أي استنتاج. (كنت استشهدت بواحدة في رسالة سابقة: سحبها.)

**قاعدة تموضع ثابتة من الأدلة:** CHI '26 + Korea Times — **"المحترفون بيرفضون comics مولّدة؛ بيقبلوا 3D كمرجع."** أي marketing لازم يمشي على الكلمة دي.

---

## 10. خطة المراقبة

| التكرار | ماذا | حدث إطلاق |
|---|---|---|
| أسبوعي | CSP release notes + VRoid changelog | CSP تضيف print-true حقيقي في release كبير |
| شهري | التسعير، اشتراكات ibisPaint/Procreate Mac | Procreate Mac نسخة عامة → إسراع C1+C2 |
| ربع سنوي | تحديث المصفوفة + إعادة تقييم الطبقات | — |
| حدثي | أي قفل لأداة AI-comic تانية / رفع سعر CSP | Dashtoon = مثال؛ كل قفل = دليل على إن الـ generation مش بيزنيس |

---

## 11. سلّم المبتدئ ← المحترف (إضافة 2026-12-26)

### تصحيح جوهري لادعاء سابق في هذا الملف

قلت إن "noob + pro في نفس الأداة" هي معمارية CSP الجاهزة. **هذا خطأ.** التوثيق الرسمي:

> "Simple mode is only available on tablets and smartphones. **The PC version does not even have a switch between Simple and Studio.**"
> — [CLIP STUDIO ASK #119555](https://ask.clip-studio.com/en-us/detail?id=119555)، وصول 2026-12-26

وتاريخ/رقم الإصدار اللي وصلها للديسكتوب ما تأكدتش منه: الرابط الرسمي اللي جهّزه الوكيل (`celsys.com/en/topic/20230613_01/`) رجع **404**، والرابط البديل رجّع الصفحة الرئيسية مش خبرًا. **الأدلة اللي أعيد التحقق منها بنفسي (2026-12-26) كافية للنقطة الحاملة:** عنوان مقالة الدعم الرسمي حرفيًا **"Tablet/Smartphone: How do you switch between Simple Mode and Studio Mode?"** ونصّها "**Simple Mode was made with ease of use in mind on mobile devices**, so there are some unsupported layer varieties" ([FAQ 20230040](https://support.clip-studio.com/en-us/faq/articles/20230040))؛ وكل ذكر لـ Simple Mode في release notes 5.2.2 اللي قرأتها بنفسي كان مقيّدًا بـ "(iPad / iPhone / Android)". **الثابت** هو انعدام وجودها على الديسكتوب، وليس لحظة إطلاقها.

**تأكيد تاني مستقل (وكيل تاني، نفس اليوم):** صفحة التسويق الرسمية بتوصّف المنتج الموبايلي: "Choose between the beginner-friendly **Simple Mode** or **Studio Mode with the same functionality as the desktop version**" ([multi-device](https://www.clipstudio.net/en/design/tool/multi-device/)) — أي إن Studio Mode هي المكافئ للديسكتوب، وSimple Mode لا. وعلى الديسكتوب السلّم موجود **كمنتجات منفصلة**: "Clip Studio Paint is available in three grades: **EX, PRO and Debut**"، و"CLIP STUDIO PAINT DEBUT… Bundle version equipped with basic features… **not sold separately as a software**" ([lineup](https://www.clipstudio.net/en/lineup/)).
**تحفّظ مسجّل:** ملاحظة Tabmate بتقول "Clip Studio Paint Ver. 3.0 or later is needed when using it in Simple Mode" — **غامضة** ومرتبطة بمنتج تابلت، فلا تُحسب دليلًا للديسكتوب.

### كيف ينفّذ كل منتج السلّم فعليًا

| المنتج | الآلية | التقييم |
|---|---|---|
| **CSP** | Simple ↔ Studio، **موبايل/تابلت فقط**. وليس إخفاء واجهة بل **تقييد قدرات**: "there are some unsupported layer varieties… switch to Studio Mode and handle them there" ([FAQ 20230040](https://support.clip-studio.com/en-us/faq/articles/20230040)). وثقة **HIGH**. bugs التنقّل مستمرة حتى 5.2 ("selection status of 3D models… when switching from Simple Mode to Studio Mode") | تقييد قدرات يولّد ملفات ناقصة في وضع وغير قابلة للإكمال في التاني |
| **Krita** | **لا أوضاع ولا تقييد.** "Workspaces are basically saved configurations of dockers" ([manual](https://docs.krita.org/en/user_manual/dialogs/workspaces.html)) — إعادات تخطيط فقط | لا سلّم إطلاقًا |
| **Procreate** | فلسفة **ضد الأوضاع** صراحةً. CPO Claire d'Este: "keep the barrier to entry low"; CEO James Cuda: "as the app grows, we want people to grow with it"; Quick Shape كتصميم إيماءة بدل قائمة ([Apple Behind the Design, 2022-07-18](https://developer.apple.com/news/?id=e409h6ja)) — *مصدر ترويجي من Apple نفسها* | واجهة واحدة + عمق اختياري |
| **FireAlpaca** | تقسيم بـ SKU: مجاني مقابل **SE $39.99** (masks, Liquify, 16-bit, multi-page). "Many artists end up learning a second program within a year" ([metacreations, 2026-12-02](https://metacreations.com/software/firealpaca-review/)) — **MEDIUM**: الموقع ينص أنه لم يختبر يدويًا | التدرّج = شراء منتج ثانٍ |
| **Adobe** | يفصل المبتدئ في **منتج منفصل** (Elements، Guided/Expert) | ثقة LOW على المصدر |

### الأدلة التي تحسم الاتجاه: فشل المبتدئ يحدث عند **إنشاء المشروع** ويُكتشف عند **التصدير**

> "If the resolution setting is wrong, **it cannot be undone**. In the worst-case scenario, the print quality will drop so drastically that **you'll have to redraw everything**."
> — سلسلة خبراء CSP الرسمية، [tips/7673](https://tips.clip-studio.com/en-us/articles/7673) — **HIGH**

> "It's quite a sad experience to have a main character's beautiful expression **cut in half during printing**" (نفس المصدر؛ monochrome 600 dpi، color 300–350 dpi، bleed 3–5 mm)

> Amazon KDP: الكشف **بعد** الانتهاء — "when you set up your book and upload your file, our Print Previewer tool checks for errors"، ثم "After you submit your book, we manually check…"، والعلاج "update your file in its original program… then create a new PDF". وذكر **moiré** من "overlapping tones/halftones of varying angles and sizes". ([G201834260](https://kdp.amazon.com/help/topic/G201834260), [G201857950](https://kdp.amazon.com/help/topic/G201857950)) — **HIGH**

**الاستنتاج:** وضع مخفي-للأدوات لا يفعل شيئًا تجاه إعداد مستحيل التراجع. ما يفعل شيئًا هو **قوالب بقيود مقفلة**: dpi/نمط اللون عند الإنشاء، أدلة bleed/safe/gutter دائمة على الكانفس، فحص LPI التون مقابل المخرج، تحقق عرض/تقسيم الويب تون. و Repo فيه بالفعل `preflight tools` + [CompliancePreflight.cpp](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/CompliancePreflight.cpp).

### الأدلة المضادة (مسجّلة لأنها تهمّ)

| الدليل | أثره |
|---|---|
| **Cooper "perpetual intermediate"**: "A well-balanced user interface doesn't cater to the beginners or experts, but rather devotes the bulk of its efforts to satisfying the perpetual intermediate" | من يخدم قطبين يخدم أقليتين |
| **Gajos 2008**: "users often fail to customize… and when they do, they often fail to re-customize" | فرضية أن المبتدئ سيضغط مفتاح Simple→Studio **ضعيفة تجريبيًا** |
| **NN/g Progressive Disclosure** (2006): يحسّن learnability/efficiency/error rate **بشرط** التقسيم الصحيح، و"beyond 2 disclosure levels typically have low usability"؛ والحل = **قياس تواتر الاستخدام من التطبيق المنشور** لا التخمين | أي سلّم يحتاج telemetry — **وهو معدوم عندنا** |
| نفس التحذير ينقلب علينا: إعداد الطباعة **مترابط مع الرسم** (يجب الرسم داخل bleed أثناء العمل) ⇒ **preflight وقت التصدير متأخر جدًا** | الحواجز يجب أن تكون **عند الإنشاء + أدلة دائمة غير قاطعة**، لا فاحص في النهاية |
| **لا دليل موجود** على postmortem منشور لوضع مزدوج في تطبيق رسم، **ولا بيانات كمية** عن هجر الهواة | ثغرة مفتوحة في القضية كلها — لا في فكرة الحواجز تحديدًا |

### التسعير كقناة (HIGH، ec.clip-studio.com، 2026-12-26)

هاتف مجاني حتى 30 ساعة/شهر · PRO هاتف $0.99/شهر · PRO ديسكتوب $63 دائم أو $4.49/شهر · EX $277 دائم أو $8.99/شهر · Update Pass EX $31.99/سنة · سحابة 100GB $2.99/شهر.
القنوات: **DEBUT يُوزَّع bundles** — Wacom MovinkPad بترخيص 24 شهرًا (2025-07-17)، و4.5M طالب في تكساس (2019-10-24).
وعن الوعود الدائمة، Celsys صريحة: "The new features in this update **will be included in future perpetual license versions**" (2025-12-02) — أي دائم **مجمّد بالإصدار**. المقابل: Canva تعهّدت أن "Affinity users won't be forced into paying subscriptions" ([The Verge, 2024-03-27](https://www.theverge.com/2024/3/27/24112007)).

---

## 12. Localization مقابل multilingual typesetting (إضافة 2026-12-26)

الفرق الحاسم اللي خلّس اللبس: **ترجمة الواجهة** و**تنضيد النص الفني** مش نفس الحاجة، وحكمنا عليهما عكس بعض.

### واجهة المستخدم = table stakes، مش تميّز

| المنتج | لغات الواجهة الموثّقة | العربية؟ | المصدر |
|---|---|---|---|
| **Procreate** | **19** | **نعم** | help.procreate.com (حرفيًا "19 different display languages") |
| **ibisPaint X** | **18** | **نعم** | App Store (v14.1.8) |
| **Krita** | **75 فرق ترجمة** · 10,140 رسالة · **45.61%** مُترجَمة | **العربية 100%** | l10n.kde.org (krita.po، آخر تحديث 2026-12-26) |
| **MediBang** | **16** | لا | App Store (v28.27.3) |
| **CSP** | **11** | لا | App Store (v5.2.1) · celsys.com 2021-12-14 قال "seven languages" |
| **FireAlpaca** | **9–10** | لا | firealpaca.com/download |
| **Crow Studio** | **1** | — | **صفر QTranslator · صفر .ts/.qm** (مقيس من `src/`) |

**الاستنتاج:** إحنا **متأخرين** عن الملعب في ده، والرقم مش 34/100 بيرتفع لما نصلحه — ده بند catch-up (C-جدول 8)، مش differentiator. Procreate وibisPaint عندهما واجهة عربية **دلوقتي**.

### تنضيد النص داخل artwork = الفجوة الحقيقية، ومفتوحة

| المنتج | bidi / shaping داخل طبقة النص | الدليل |
|---|---|---|
| **Krita** | ✅ **الحالة الوحيدة الموثّقة** — HarfBuzz مباشرة (`find_package(HarfBuzz 2.7.4 REQUIRED)` في CMakeLists) + خوارزمية bidi + "Writing Mode → Vertical, Right to Left" + East-Asian glyph variants + Ruby + Glyph Palette. **قيد حرفي:** "At this moment, Krita does not support mixed writing modes or text orientations" | docs.krita.org + invent.kde.org |
| **CSP** | ❌ **لا توثيق** لـ bidi/Indic shaping في طبقة النص؛ page-binding order ≠ bidi | بحث في functional_list + تقارير المستخدمين أدناه |
| Procreate / ibisPaint / MediBang / FireAlpaca | **لا يمكن التحقق** — نصوص RTL في الواجهة ≠ shaping على level Glyphs؛ والغياب مش دليل غياب | — |

**الطلب موثّق بأربع خيوط مستقلة على لوحة CSP الرسمية (تقارير مستخدمين، مش إقرار رسمي):**
- [id=104326 · Resolved · 3,685 views](https://ask.clip-studio.com/en-us/detail?id=104326): "I draw on CSP but I have to add text using photoshop, so basically this is **double work**"
- [id=81999 · Resolved · 2,380](https://ask.clip-studio.com/en-us/detail?id=81999): "There are totally no characters for Arabic in CSP, it's just **this rectangle with an X inside**" — وأفضل إجابة على اللوحة نفسها: "It would be good to **use another program for lettering in Arabic**"
- [id=77851 · Closed](https://ask.clip-studio.com/en-us/detail?id=77851) · [id=14711 · Closed · 3,461](https://ask.clip-studio.com/en-us/detail?id=14711)

ومحترفو الترجمة الفعلية بيستخدموا **InDesign** للتنضيد: SWET (Susan E. Jones) — Linsley "Adobe InDesign for typesetting… and Clip Studio Paint Pro for graphic design". Adobe نفسه يفصل `pageBinding` عن **ME/World-Ready Composer** — أي إن "اتجاه الصفحة" حاجة و"تشكيل الحروف" حاجة تانية.

### الحكم

مفيش منتج في فئة أدوات المانجا عنده **shaped RTL/Indic text داخل speech balloons بدلالات صفحة مانجا**. Krita عندها الـ shaping ومفيش عندها دلالات بالونة/سكرينتون؛ CSP عندها الدلالات ومفيش عندها الـ shaping. إحنا عندنا **الاثنتين** — `JapaneseTextShaper.cpp` مربوط بـ HarfBuzz وبيطلع `QPainterPath` من FreeType outlines — بس **مقفول على Japanese**: `HB_SCRIPT_HAN`/`TTB` و`HB_SCRIPT_LATIN`/LTR مكتوبين ثابتين، **وصفر** `hb_buffer_guess_segment_properties` (مفيش اكتشاف سكربت تلقائي).

العمل المطلوب تدريجي مش إعادة كتابة: (1) اكتشاف سكربت + `hb_language_t`، (2) طبقة bidi (FriBidi أو `QUnicode Algorithms`)، (3) تمرير نص البالونة الأفقي من [PageRenderer.cpp:1788](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/PageRenderer.cpp#L1788) عبر الـ shaper بدل `drawText`، (4) **font fallback لكل run** — وده اللي بيمنع ظهور الـ "rectangle with an X" اللي_users بيشكوا منه. + إصلاح latent bug: `enableVertFeatures ? TTB : LTR` مع `HB_SCRIPT_HAN` ثابت في [JapaneseTextShaper.cpp:846-847](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/core/text/JapaneseTextShaper.cpp#L846).

**الثقة:** جدول اللغات HIGH (مصادر vendor). عدم shaping CSP = **inference by absence** + تقارير مستخدمين، مش إقرار. الطلب على العربية/العبرية/الهندية **حقيقي بس مش مُقاس** (لا أرقام حجم) — وده مش طرح سوقي، ده تحذير إننا ما بنعرفش عدد الناس اللي تدفع مقابل الميزة دي.

---

## 13. جهوزية السوق — الـ rubric خلف رقم 34/100 (إضافة 2026-12-26)

**الترقيم ده مقياس "قد إيه تقدر تبيع بكرة"، مش مقياس جودة هندسة.** (الترخيص مستثنى بأمر صريح من الطلب.)

| البند | الوزن | درجتنا | موزون | الأساس |
|---|---|---|---|---|
| **عمق المنتج** (رسم · طباعة · 3D · نص · AI) | 40 | **72** | 28.8 | طباعة 10/12 · ‎3D 8.5/10 · AI 8/10 · تخزين 7/8 · رسم 9/20 (12 blend، صفر adjustment) · نص 4/8 (الفرع الأفقي مكسور) |
| **جهوزية التوزيع** (installer · signing · CI · notices) | 15 | **5** | 0.75 | صفر artifacts، صفر workflows، الـ exe محتاج Qt6 على PATH يدويًا |
| **أول 30 دقيقة** (onboarding · قوالب · drag-drop حقيقي) | 15 | **10** | 1.5 | صفر مستخدم docs، صفر firstRun، والـ dropEvent بيقبل **نص** وبيربّع صندوق 8% ([PageCanvas.cpp:2438](file:///E:/projects/01_FLAGSHIPS/manga-studio-native/src/app/PageCanvas.cpp#L2438)) |
| **أصول ومجتمع** (materials · marketplace) | 10 | **8** | 0.8 | 138 material مقابل "1000 new/month" عند Celsys؛ `.crowpack` موجود بس بلا موزّعين |
| **ثقة وعلامة** (تاريخ · دعم · docs · تسعير) | 10 | **5** | 0.5 | 4 commits، ~151 تغيير غير مُودَع، مفيش دعم، مفيش مستخدم docs |
| **قناة بيع + قياس طلب** | 10 | **10** | 1.0 | صفر مستخدمين خارجيين، صفر telemetry، مفيش رقم مقاس عن الطلب |
| **المجموع** | **100** | | **≈ 33.4 → 34** | |

**قراءة الرقم صح:** لو عمق المنتج لوحده = **72/100**. اللي بيسحب الرقم لتحت **كله برّا الكود**. وده الفرق بين "مش جاهز للسوق" و"مضيعة وقت".

**حدود الدقة:** ±5. أي فرق بنقطة واحدة بعد بحث تاني **ضجيج مش إشارة**. بعد تحققات النهارده (CSP blend 28 مش 29 · PDF bleed موثّق للـ fanzine مش لـ PDF · shaper أقوى مما وصفت · ترجمة الواجهة table stakes) النطاق **33–35** — **التكوين اتغيّر، المجموع لأ**.



---

## 14. المراجع الرئيسية

CSP الرسمي: [functional_list](https://www.clipstudio.net/en/functional_list/) · [release notes](https://www.clipstudio.net/en/dl/release_note/latest/) · [Ver 3.0 VRM announcement (2024-03-14)](https://www.clipstudio.net/en/news/202403/14_01/) · [dl](https://www.clipstudio.net/en/dl/) · [dl/system](https://www.clipstudio.net/en/dl/system/) · [lineup](https://www.clipstudio.net/en/lineup/) · [VRM guide art.10118](https://tips.clip-studio.com/en-us/articles/10118) · [Image Generator withdrawal](https://www.clipstudio.net/en/news/202212/02_01/)
Celsys: [price revision 2026-01-28](https://www.celsys.com/en/topic/20260128) · [subscriber-only update](https://www.celsys.com/en/topic/2026120102) · [Q3 FY2026 report](https://www.celsys.com/files/user/pdf/ir/financial-report/2026/ta_2026-1106en.pdf) · [monthly report 2026-12-21](https://www.celsys.com/files/user/pdf/ir/monthly-report/2026/mr_2026-1221en.pdf)
Community pain (تقارير مستخدمين، **مش إقرار رسمي**): [lag · 73k views](https://ask.clip-studio.com/en-us/detail?id=1782) · [.clip proprietary](https://ask.clip-studio.com/en-us/detail?id=40574) · [pixelated 3D conversion](https://ask.clip-studio.com/en-us/detail?id=98121) · [dirty lines](https://ask.clip-studio.com/en-us/detail?id=107960)
Dashtoon: [comistitch](https://comistitch.com/blog/dashtoon-vs-comistitch-ai-webtoon-comparison-2026/) · [panelandink](https://panelandink.com/blog/dashtoon-alternative) · [mangagen](https://www.mangagen.io/guides/dashtoon-alternatives) · [scenemixer](https://scenemixer.com/alternatives/dashtoon/)

**مراجع الإضافات (كلها 2026-12-26):**
CSP: [Blending_modes](https://help.clip-studio.com/en-us/manual_en/180_layers/Blending_modes.htm) · [Exporting multi-page (bleed)](https://help.clip-studio.com/en-us/manual_en/570_pages/Exporting_multi-page_projects.htm) · [FAQ 20230040 Simple↔Studio](https://support.clip-studio.com/en-us/faq/articles/20230040) · [multi-device](https://www.clipstudio.net/en/design/tool/multi-device/) · [lineup](https://www.clipstudio.net/en/lineup/)
Krita: [blending modes](https://docs.krita.org/en/reference_manual/blending_modes.html) · [colors/CMYK](https://docs.krita.org/en/general_concepts/colors.html) · [soft proofing](https://docs.krita.org/en/user_manual/soft_proofing.html) · [working with text (bidi)](https://docs.krita.org/en/user_manual/working_with_text.html) · [text properties](https://docs.krita.org/en/reference_manual/dockers/text_properties.html) · [CMakeLists (HarfBuzz 2.7.4)](https://invent.kde.org/graphics/krita/-/raw/master/CMakeLists.txt) · [l10n stats](https://l10n.kde.org/stats/gui/trunk-kf6/po/krita.po/)
Procreate: [procreate.com](https://procreate.com/procreate) · [App Store](https://apps.apple.com/us/app/procreate/id425073498) · [color profiles](https://help.procreate.com/procreate/handbook/colors/colors-profiles) · [file types](https://help.procreate.com/procreate/handbook/gallery/gallery-file-types) · [folio 64317 (Mac 2027)](https://folio.procreate.com/ideas-suggestions/64317) · [languages](https://help.procreate.com/procreate/handbook/actions/actions-help)
ibisPaint: [Windows feature table](https://ibispaint.com/productWin.jsp) · [manga guidelines](https://ibispaint.com/lecture/index.jsp?no=184) · [App Store](https://apps.apple.com/us/app/ibis-paint-x/id450722833)
FireAlpaca: [download/changelog](https://firealpaca.com/download/) · [FireAlpaca SE](https://firealpaca.com/fase/) · MediBang: [about](https://medibangpaint.com/en/pc/about/) · [Steam](https://store.steampowered.com/app/2485190/MediBang_Paint_for_Desktop/) · [Premium FAQ (ين)](https://medibangpaint.com/en/faq/1173/)
CSP ASK (تقارير مستخدمين): [#119555](https://ask.clip-studio.com/en-us/detail?id=119555) · [#104326](https://ask.clip-studio.com/en-us/detail?id=104326) · [#81999](https://ask.clip-studio.com/en-us/detail?id=81999) · [#77851](https://ask.clip-studio.com/en-us/detail?id=77851) · [#14711](https://ask.clip-studio.com/en-us/detail?id=14711) · خط أنابيب: [SWET manga lettering](https://swet.jp/members/article/manga_lettering_and_translation)

**تنبيه وصول:** reddit.com محجوب (403 / JS challenge) — ما استخدمتش أي مصدر منه. helpx.adobe.com رجع **403** (مقالا InDesign World-Ready) — استنتاج Adobe مبني على [developer recipe RTL](https://developer.adobe.com/indesign/uxp/resources/recipes/rtl/) فقط. `celsys.com/en/topic/20230613_01/` رجع **404** — **غير مستخدم** كمرجع. `procreate.com/insight` و`folio.procreate.com/help-support/26045` و`medibang.com/medibangPremium/` رجّعوا payloads فاضية (SPA) — **غير مستخدمين**. كل الأسعار **حساسة للتخفيضات** بتاريخ القراءة (جدول ibisPaint مؤرَّخ أغسطس 2026، وFAQ الـ MediBang Premium من 2023).
