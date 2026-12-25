# Axmol 2.11.3

Патч mouse-capture исправляет учёт захвата мыши при отклонённом или отменённом касании. Он применяется к локальной копии Axmol из её корневой папки командой

```powershell
git apply --check <путь-к-проекту>/patches/axmol-2.11.3-mouse-capture.patch
git apply <путь-к-проекту>/patches/axmol-2.11.3-mouse-capture.patch
```

Повторное применение к уже исправленной копии не требуется.
