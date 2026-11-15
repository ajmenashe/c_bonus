# תוכנית: ארגון fib/ למודול ctypes נקי (A5)

## הקשר
עכשיו `fib/main.py` עושה הכול בעצמו: טוען את `libfib.so`, מגדיר `argtypes`/`restype` וקורא ל-`CFib(10)`.
התוכנית מפרידה את קוד ה-ctypes למודול משלו, `fib/fib_module.py`, ומשאירה ב-`main.py` רק את הקריאה וההדפסה.
זה אותו דפוס כמו `binding/bus_module.py`.

אילוצים:
- `fib/fib.c` ו-`fib/fib.h` לא משתנים. `CFib` נשאר בדיוק כפי שהוא.
- החישוב נשאר ב-C. אין מימוש Fibonacci ב-Python ואין fallback.
- בדיקות ב-`tests/` הן של Albert ואינן חלק מהתוכנית.
- Linux/WSL בלבד, כי `.so` לא נטען ב-Python של Windows.

## קבצים

| קובץ | פעולה | תפקיד |
|---|---|---|
| `fib/fib.h` | ללא שינוי | החוזה: `int CFib(int n);` |
| `fib/fib.c` | ללא שינוי | המימוש הרקורסיבי ב-C |
| `fib/module.mk` | ללא שינוי | `make fib` בונה את `fib/libfib.so` |
| `fib/libfib.so` | פלט build (ב-`.gitignore`) | הספרייה המשותפת ש-Python טוען |
| `fib/fib_module.py` | חדש | כל קוד ה-ctypes: טעינה, טיפוסים, בדיקת קלט, פונקציה ציבורית `fib(n)` |
| `fib/main.py` | שינוי | נקודת כניסה בלבד: מייבא את `fib` מ-`fib_module`, קורא `fib(10)`, מדפיס |
| `docs/plans/fib.md` | חדש | התוכנית הזו |
| `AI_LOG.md` | שורה אחת | לפי כלל 9 |

## מה עובר ל-fib_module.py
- **חישוב הנתיב** `Path(__file__).resolve().parent / "libfib.so"`, יחסית לתיקייה של המודול ולא לתיקייה הנוכחית.
- **טעינה פעם אחת בזמן import** עם `ctypes.CDLL`. אם הטעינה נכשלת (`OSError`), נזרק `ImportError` עם ההודעה "run `make fib` first".
- **הצהרת הטיפוסים** `_lib.CFib.argtypes = [ctypes.c_int]` ו-`_lib.CFib.restype = ctypes.c_int`, במקום אחד בלבד.
- **פונקציה ציבורית אחת:** `fib(n: int) -> int`. ב-A6 היא עטיפה פשוטה: קוראת ל-`_lib.CFib(n)` ומחזירה `int` של Python, **בלי בדיקת קלט**. הבדיקות יתווספו ב-A8 (ראו למטה), אחרי שנראה מה קורה בלעדיהן.
- **שמות פרטיים** (`_lib`, `_LIB_PATH`) מתחילים בקו תחתון, ו-`__all__ = ["fib"]`. כך הממשק הציבורי הוא רק `fib`.

## מה נשאר ב-main.py
- `from fib_module import fib`
- `main()` שמדפיס את `fib(10)`, מאחורי `if __name__ == "__main__":`.
- אין בו `import ctypes`, נתיבים או טיפוסים.

הרצה: `python3 fib/main.py`. Python שם את התיקייה של הסקריפט (`fib/`) בראש `sys.path`, ולכן `import fib_module` עובד מכל תיקייה נוכחית.

## איך Python מגיע לפונקציה ב-C
1. `make fib` מקמפל את `fib.c` עם `-fPIC -shared` לקובץ `libfib.so`, שמייצא את הסמל `CFib`.
2. `main.py` מבצע `import fib_module`.
3. בזמן ה-import, `ctypes.CDLL` טוען את `libfib.so` לתוך תהליך ה-Python (‏`dlopen` בלינוקס), ו-`_lib.CFib` מוצא את הסמל (‏`dlsym`).
4. `argtypes`/`restype` אומרים ל-ctypes איך להמיר: `int` של Python ל-`int` של C בכניסה, ו-`int` של C בחזרה ל-`int` של Python.
5. `fib(10)` קורא ל-`_lib.CFib(10)` (ב-A8 תתווסף לפני כן בדיקת קלט). הקריאה עוברת ישירות לקוד המכונה, והרקורסיה כולה רצה ב-C.
6. התוצאה, 55, חוזרת כ-`int` של Python ו-`main.py` מדפיס אותה.

```
main.py ──fib(10)──▶ fib_module.py ──ctypes──▶ libfib.so ──▶ CFib (fib.c)
   ▲                      │ טיפוסים (בדיקת קלט ב-A8)      │
   └──────── 55 ◀─────────┴──────────── int ◀─────────────┘
```

## למה ההפרדה נותנת ממשק נקי יותר
- **הסתרת מידע:** מי שקורא ל-`fib(n)` לא צריך לדעת על ctypes, נתיבים או `c_int`. הוא רואה פונקציית Python רגילה.
- **מקום אחד לחוזה:** הטיפוסים מוגדרים פעם אחת, ליד הטעינה. אם החתימה ב-`fib.h` תשתנה, מתקנים קובץ אחד.
- **בדיקת קלט במקום אחד (מ-A8):** כל קורא יקבל את אותן שגיאות ברורות, ואף אחד לא יקרא ל-C ישירות עם ערך לא תקין.
- **טעינה פעם אחת:** הספרייה נטענת בזמן ה-import ולא בכל קריאה.
- **שימוש חוזר ובדיקות:** אפשר לייבא את `fib_module` מכל קוד אחר, כולל בדיקות עתידיות, בלי להריץ את `main.py`.
- **הפרדת אחריות:** `fib.c` מחשב, `fib_module.py` מגשר, ו-`main.py` משתמש. זה ההמשך של עקרון ההפרדה מ-A2, כש-`fib_module.py` משמש adapter.

## A8 (בהמשך): בדיקת קלט ב-fib(n)
כדי ש-Python יזרוק שגיאה במקום ש-C יחזיר תוצאה שגויה בשקט:
- `n` שאינו `int`, או שהוא `bool`: נזרק `TypeError`.
- `n < 0`: נזרק `ValueError`. ‏`CFib` מחזיר במקרה כזה את `n` עצמו, וזו לא תוצאה הגיונית.
- `n > 46`: נזרק `ValueError`, כי fib(47) גולש מ-`int` של C ו-ctypes לא מתריע על כך.

## בדיקה של A6 (ב-WSL, מתיקיית השורש)
```
make fib                                   # נבנה בלי אזהרות
python3 fib/main.py                        # מדפיס 55
cd /tmp && python3 ~-/fib/main.py && cd -  # 55 גם מתיקייה אחרת
python3 -c "import sys; sys.path.insert(0, 'fib'); import fib_module as m; print(m.fib(0), m.fib(1), m.fib(46))"   # 0 1 1836311903
python3 -c "import sys; sys.path.insert(0, 'fib'); import fib_module as m; print(m.fib(-1), m.fib(47))"
#   -1 ומספר שלילי שגלש, בלי שום שגיאה: זו הסיבה ל-A8
git diff --stat main -- fib/fib.c fib/fib.h fib/module.mk ex2/   # חייב להיות ריק
```
ב-A8 השורה של `fib(-1)` ו-`fib(47)` תזרוק `ValueError`.

## לא בתוכנית
- בדיקות ב-`tests/`: של Albert.
- שינויים ב-`fib.c`, ‏`fib.h`, ‏`module.mk` או ב-`Makefile` הראשי.
- commit או push, אלא אם תבקש.
