# bkbtl-qt
[![License: LGPL v3](https://img.shields.io/badge/License-LGPL%20v3-blue.svg)](https://www.gnu.org/licenses/lgpl-3.0)
[![Build status](https://ci.appveyor.com/api/projects/status/a4y606e4i3xnrnk1?svg=true)](https://ci.appveyor.com/project/nzeemin/bkbtl-qt)
[![Build Status](https://github.com/nzeemin/bkbtl-qt/actions/workflows/push-matrix.yml/badge.svg?branch=master)](https://github.com/nzeemin/bkbtl-qt/actions/workflows/push-matrix.yml)
[![CodeFactor](https://www.codefactor.io/repository/github/nzeemin/bkbtl-qt/badge)](https://www.codefactor.io/repository/github/nzeemin/bkbtl-qt)

BKBTL emulator, Qt version.

The BKBTL project consists of:
* [**bkbtl**](https://github.com/nzeemin/bkbtl) — Win32 version, for Windows.
* [**bkbtl-qt**](https://github.com/nzeemin/bkbtl-qt) is Qt based BKBTL branch, works under Windows, Linux and Mac OS X.
* [**bkbtl-testbench**](https://github.com/nzeemin/bkbtl-testbench) — test bench for regression testing.
* [**bkbtl-doc**](https://github.com/nzeemin/bkbtl-doc) — documentation and screenshots.
* Project wiki: https://github.com/nzeemin/bkbtl-doc/wiki


## Основные изменения (декабрь 2026 — январь 2027)

**Внимание:** эти изменения пока проверены только под Linux; под Windows и Mac OS X они не собирались и не тестировались.

* **Клавиатура**: работа контроллера клавиатуры ближе к реальной БК: ЗАГЛ/СТР, РУС/ЛАТ, модификаторы НР, СУ и АР2;
  на экранной клавиатуре НР, СУ и АР2 «залипают» до следующей клавиши; русские буквы вводятся и по раскладке ЙЦУКЕН.
* **Звук**: вывод без большой задержки и щелчков, точная скорость эмуляции; добавлены COVOX (моно и стерео) и включение AY-3-8910.
* **Запись видео**: меню **File → Record Video...** или кнопка на панели; экран и звук записываются в файл до повторного нажатия.
  MP4 для публикации (нужна программа `ffmpeg`) или AVI без потерь, до 4 ГБ (ничего дополнительно не нужно).
  Картинка такая же, как в выбранном режиме экрана, 50 кадров в секунду; на паузе запись не идёт.
  В MP4 маленькие режимы (высотой до 512 строк) увеличиваются вдвое, чтобы цвета не размывались.
* **Джойстик** на цифровой клавиатуре (порт 177714).
* **Магнитофон**: загрузка и сохранение файлов .BIN штатными командами БК, без WAV-файла.
* **БК-0010 с дисководом**: ПЗУ Бейсика подключаются через порт 177130, как в контроллере A16;
  для этой конфигурации теперь нужны файлы `basic10_1.rom`, `basic10_2.rom` и `basic10_3.rom`.
* **Окно**: правильная работа в тайловых оконных менеджерах и под Wayland, экран БК уменьшается, если не хватает места.
* **Тёмные строки экрана** в режимах 1024 x 768 и 1536 x 1024 включает и выключает пункт **View → Scanlines**;
  их непрозрачность задаёт движок **View → Scanline Opacity...**. Вместо выключенных строк видно среднее между соседними.
* **Сохранённые состояния**: при загрузке выбирается та машина, на которой состояние сохранено; если у неё есть дисководы,
  подключаются последние использованные образы дисков. Положение диска и работа контроллера в состояние не входят.
* **Отладчик**: наблюдение за ячейками памяти, трассировка в файл, карта памяти, просмотр спрайтов.
* **Консоль отладчика**: построчный ассемблер (`a`), ввод восьмеричных (`o`, `ob`) и шестнадцатеричных (`h`, `hb`) данных в память;
  справка теперь вызывается командой `?`.
* **Точки останова и анализ программ**: остановка по чтению и записи памяти, по прерываниям и по условию; стек вызовов,
  метки, поиск и сравнение памяти, запись выполненного кода. Описание всех команд консоли: [docs/debugger.md](docs/debugger.md).
* **MCP-сервер**: ИИ-помощник, например Claude Code, может управлять эмулятором и отладчиком: [docs/mcp.md](docs/mcp.md).


## Как запустить под Linux

### Собрать из исходников

 1. Установить пакеты: Qt 5 + QtScript + QtMultimedia<br>
    `sudo apt install qtbase5-dev qt5-qmake qtscript5-dev qtmultimedia5-dev`<br>
    Для записи видео в MP4 нужна ещё программа `ffmpeg`: `sudo apt install ffmpeg`
 2. Скачать исходники: либо через<br>
    `git clone https://github.com/nzeemin/bkbtl-qt.git`<br>
    либо скачать как .zip и распаковать
 3. Выполнить команды:<br>
   `cd emulator`<br>
   `qmake "CONFIG+=release" QtBkBtl.pro`<br>
   `make`<br>
 4. Дать права на выполнение: `chmod +x QtBkBtl`
 5. Запустить `QtBkBtl`
 6. Если при запуске появилось сообщение вида `Failed to load Monitor ROM file.`, то
    скачать .rom файлы от [BKBTL](https://github.com/nzeemin/bkbtl/tree/master/roms), положить в ту же папку где лежит файл `QtBkBtl`, запустить снова

### Используя готовый AppImage

 1. Зайти в [Releases](https://github.com/nzeemin/bkbtl-qt/releases) найти последний AppImage-релиз и скачать `*.AppImage` файл
 2. Дать права на выполнение: `chmod +x BKBTL_Qt-9cc9d83-x86_64.AppImage` (подставить тут правильное название AppImage файла)
 3. Запустить AppImage файл
 4. Если при запуске появилось сообщение вида `Failed to load Monitor ROM file.`, то
    скачать .rom файлы от [BKBTL](https://github.com/nzeemin/bkbtl/tree/master/roms), положить в ту же папку где лежит AppImage файл, запустить снова
