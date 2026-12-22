# 29A №8 — оболочка

`29a-8.exe` (упакован UPX) → `reader.c`, `reader.rc`, `../common/xaplayer.c`.

Дерево статей из `Config\Issue.ini` поверх `Config\Theme.bmp`, текст в RichEdit, музыка
`Config\Theme.mp3` перезапускается каждые 5 минут, значок в трее, меню «Read / Open folder».

Проверка: собирается целиком с заглушкой Xaudio, ресурсы совпадают с оригинальными. Win32-версия
запускалась: меню и статьи открываются.
