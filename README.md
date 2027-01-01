# Reel377

פלאגין צבע-טייפ בהשראת Sony TC-377. VST3, AU ו-Standalone ל-macOS 11+ (Apple Silicon ו-Intel).

**מצב:** הפלאגין המלא קומפל ונבדק ב-Linux עם JUCE 8.0.14 (VST3 ו-Standalone). **עוד לא נבנה ולא נבדק ב-macOS**, ב-AU או ב-DAW.

## קומפילציה ב-Mac
1. `xcode-select --install`
2. להתקין CMake 3.22 ומעלה (מ-cmake.org, או `brew install cmake`).
3. בתוך התיקייה (נדרש אינטרנט, JUCE יורד אוטומטית):

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j 8
ctest --test-dir build
auval -v aufx R377 Hmst
```

הפלאגינים מועתקים ל-`~/Library/Audio/Plug-Ins/VST3` ול-`.../Components`.
ב-Ableton: Settings > Plug-Ins, להפעיל AU/VST3 ולסרוק. ב-FL Studio: Options > Manage plugins > Find installed plugins.

ל-JUCE יש רישוי כפול (AGPL או מסחרי). לבדוק לפני הפצה.

## מבנה
```
CMakeLists.txt
Source/TapeEngine.h          ליבת DSP ללא תלות ב-JUCE
Source/PluginProcessor.*     פרמטרים, latency, שמירת מצב
Source/PluginEditor.*        ממשק ו-VU
Tests/test_dsp.cpp           בדיקות אוטומטיות
```

## גרסה 0.2
Bias, Saturation, יציאות L/R ו-True Bypass. פרטים, מקורות ובדיקות: `DSP_REPORT.md`.

## שרשרת
Input > Preamp עדין > EQ הקלטה > רוויה והיסטרזיס מקורב > EQ השמעה > Head Bump ורוחב פס > (4x)
> Hiss > Wow/Flutter > Mix > Line Out. ה-VU נמדד לפני Line Out. ‏0 VU = ‎-18 dBFS.

## מה מהמדריך ומה משוער
- מהמדריך (סריקת OCR, לאמת): רוחב פס לפי מהירות וסרט, S/N, ‏W&F, עיוות כ-1.2%.
- משוער: קבועי EQ (NAB), ‏Head Bump, צורת הרוויה וההיסטרזיס, תדרי רכיבי ה-W&F, ‏10kHz ל-Special ב-1.875.
- מנגנון: מנוע אחד, גלגל ביניים, גלגל תנופה מדורג שצירו הוא ה-Capstan, רצועות. מכאן מבנה ה-W&F.
- לא מומשו: כניסות MIC ו-MIC ATT, ‏Sound-on-Sound, ‏Echo, ‏SQ.

## צ'קליסט
- [ ] `ctest` עובר ו-`auval` עובר.
- [ ] CPU: מופע אחד ו-10 מופעים, באפר 128.
- [ ] Latency: כ-4.7ms. להקליט אימפולס עם ובלי הפלאגין ולוודא שה-PDC מיישר.
- [ ] Null test: ‏Mix 0% ו-Line Out 0dB מול הערוץ המקורי.
- [ ] A/B: ‏Source מול Tape ב-0 VU.
- [ ] Input Gain גבוה: בלי aliasing צורם.
- [ ] החלפת מהירות בזמן ניגון, שמירה וטעינת פרויקט, אוטומציה.
- [ ] כיול אוזני מול הקלטה ממכשיר אמיתי, אם יש.
