# win-super-key

Компактная утилита для Windows 10/11 (C++20, чистый Win32 API), добавляющая управление окнами в стиле KDE:
- **`Win + ЛКМ`** в любой точке окна перемещает его. Видимые края окна прилипают к краям рабочей области монитора (расстояние задаётся в окне настроек или `snap_distance_px` в `config.ini`, `0` выключает).
- **`Win + ПКМ`** в любой точке окна изменяет его размер по сетке 2×2 (выбранный квадрант задаёт угол, который свободно тянется в любую сторону).
- **`Esc`** во время перетаскивания или изменения размера отменяет действие и возвращает окно в исходное состояние.

Подробная спецификация и архитектура описаны в [docs/SPEC.md](docs/SPEC.md).

## Установка

- Запустите `win-super-key-setup-<версия>.exe` из релиза. Установка доступна без прав администратора, ярлык **Win Super Key** появится в меню «Пуск».
- Для запуска без установки скачайте и запустите `win-super-key.exe`.

Локальная сборка установщика в Inno Setup 6 после сборки приложения в Release:

```powershell
$sourceExe = (Resolve-Path .\build\Release\win-super-key.exe).Path
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" "/DSourceExe=$sourceExe" .\installer\win-super-key.iss
```

Установщик появится в папке `dist`.

## Сборка

### Windows (MSVC)
```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Собранный бинарник: `build\Release\win-super-key.exe`.

### Linux (тесты платформонезависимого ядра)
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

### Кросс-компиляция `.exe` с Linux (MinGW-w64)
```bash
cmake -B build-win -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64-x86_64.cmake -DCMAKE_BUILD_TYPE=Release -DWSK_BUILD_TESTS=OFF
cmake --build build-win
```

## Конфигурация

Файл `config.ini` создаётся автоматически при первом запуске в `%APPDATA%\win-super-key\config.ini`. Если положить `config.ini` рядом с `win-super-key.exe`, утилита перейдёт в portable-режим и будет использовать локальный файл.
