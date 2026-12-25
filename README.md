# thug-3ds

An unofficial port of **Tony Hawk’s Underground** for the Nintendo 3DS. Version **0.3.0** appears as **THUG 3DS** in the Homebrew Launcher. The original game loop runs on ARM11, the PICA200 renders the graphics, and the game reads its assets from the SD card.

This repository contains the 3DS port code and build tools. To build a playable copy, you need **both** a supported PC installation (its `Game/Data` folder) and a compatible source checkout of the original engine that you have permission to use. The retail PC installation supplies the game assets.

[Easy build in English](#easy-build) · [Простая сборка на русском](#простая-сборка) · [Manual build](#build-and-install) · [Ручная сборка](#сборка-и-установка)

## What’s new in 0.3.0

- The macOS and Windows build launchers now produce both a Homebrew Launcher build and a **mini CIA** for the HOME Menu. The CIA contains the locally compiled executable. Both formats read the same SD files and saves. The download contains the build kit only.
- Old 3DS uses the original view distance by default. Tap **CFG**, press **Y** to toggle **SHORT** or **ORIGINAL**, then **Start** to apply until the next launch. Free Skate reduces ambient traffic and effects. An empty `full_ambient.txt` in the game folder opts out of this preset.
- On Old 3DS, the static geometry cache adjusts to available memory. The mixer prioritizes the four loudest supported effects and keeps quieter sounds in sync. Music and dialogue use separate streams.
- The renderer groups static geometry and keeps changing meshes out of the Moscow static cache. Dense levels and stereo can still fall below 30 FPS.
- The CIA requests 80 MiB on Old 3DS and 178 MiB on New 3DS. Heap sizes depend on the memory actually granted. Build 0347 was compiled and the package structure checked. Hardware performance of this public kit still needs testing.

## What’s new in 0.2.2

- Build from your own files using the new macOS and Windows launchers. See [Easy build](#easy-build) or [Простая сборка](#простая-сборка).
- On Old 3DS, eligible level textures use smaller mip levels, reducing texture memory. HUD and character textures retain their existing limits. Some textures without suitable mips remain larger.
- Original sky scenes remain visible on Old 3DS. Where no sky covers the background, a simple blue backdrop replaces the black clear; Slam City Jam keeps its black arena background.
- These graphics changes were checked in Azahar on several levels and still need physical Old 3DS testing. FPS improvements are not yet established on hardware.

## What’s new in 0.2.1

On both New and Old 3DS, the Free Skate level selector makes levels available by default, including on a fresh install without a save. This only changes the selector: it does not complete Story goals or write unlock flags into career progress. The port still needs the retail game assets and authorized engine sources described below.

На New и Old 3DS уровни в меню Free Skate доступны сразу, даже без сохранения. Доступ меняется только в меню выбора: задания карьеры не выполняются, а флаги её прохождения не записываются.

## What’s new in 0.2.0

- Remap physical buttons from **CFG** on the touchscreen. The classic THPS layout stays the default, and your changes are saved across builds.
- Old 3DS has a reduced-detail graphics mode, touch camera controls and touch buttons for functions missing from its hardware. Players have reported that all levels now start, though frame rate varies and some scenes remain slow.
- Create-A-Park was repaired, and Seattle's moving quarterpipe has its SkitchNode on Old 3DS. The Seattle fix was checked in Azahar and still needs hardware confirmation.
- Music playback in Moscow, several rendering problems and stability issues were fixed in earlier builds. Performance remains dependent on the console, level, view and stereo mode.
- The Homebrew Launcher title no longer contains an internal build number. Game assets and saves are not distributed here; you can add your own save during preparation as described below.

## What changed in build 0315

- Solid elevator doors in Hawaii now hide the buildings behind them. The call-button panels keep their markings.
- The full lower façade and windows behind Moscow’s cannons are visible again. The renderer used to hide them when the camera faced the courtyard.
- The same material correction covers solid surfaces in Manhattan’s subway, the Hawaii hotel and Wallows, and the backstage corridor in Hotter Than Hell. Transparent glass keeps its original blending.
- The renderer also reuses static geometry while turning the camera in dense stereo views. Frame rate still depends on the level and camera direction.

## Camera and controls (introduced in 0.1.1)

| Console | Camera and controls |
|---|---|
| **New Nintendo 3DS / XL** | Both C-Stick axes are inverted. Use the physical ZL and ZR buttons as usual. |
| **Original Nintendo 3DS / XL (Old 3DS)** | Touch the center area of the lower screen and drag to turn the camera. Lift your finger to stop turning. The top row has ZL, ZL+ZR (both with one touch), and ZR. The bottom row has L3 and R3. You can hold physical buttons while using the touch controls. |

Both models have a **CFG** button at the bottom right of the touchscreen. Tap it to open the control settings; pause gameplay first. Use the D-pad to choose an action, press physical **A**, then press the physical button you want to assign. **Start** saves, **B** cancels changes, and **Select** restores the default layout. Assigning a button already in use swaps its action; an action may be unassigned if all physical buttons are in use. The mapping also applies to game menus. The classic layout remains the default. Settings are shared between builds in `/3ds/thug1-controls.cfg` and do not change game saves. On Old 3DS, the touch controls remain available.

Обе модели: нажмите **CFG** справа внизу сенсорного экрана, чтобы открыть настройки управления; перед этим поставьте игру на паузу. Крестовиной выберите действие, нажмите физическую **A**, затем нужную кнопку. **Start** сохраняет, **B** отменяет изменения, **Select** возвращает стандартную раскладку. Занятые кнопки меняются местами; действие может остаться неназначенным, если все физические кнопки заняты. Раскладка действует и в меню игры. Настройки общие для сборок: `/3ds/thug1-controls.cfg`; игровые сохранения не меняются. На Old 3DS сенсорные кнопки сохраняются.

This release includes a fix for music cutting out a few seconds into a song in Moscow. On Old 3DS, the port gives the engine more memory when loading levels while reserving memory for graphics and audio.

## Features and testing

- In Azahar, a fresh profile without a save reached School II on Old 3DS and Moscow on New 3DS. The no-save level selection has not yet been verified on physical hardware.
- On a physical Old 3DS, build 0325 ran several levels. Sampled mono frame rates varied from roughly 18 FPS in New Jersey to 31 FPS in Florida. Stereo and dense scenes were slower.
- Build 0326 restores the SkitchNode used by Seattle's moving quarterpipe in Old 3DS Free Skate. The original movement script was exercised in Azahar. Hardware confirmation remains pending.

- Play Free Skate or Story, choose a skater, edit your skater and board, and save your progress. Stereoscopic 3D supports adjustable depth. A full Story playthrough on 0315 still needs testing.
- The Activision, Neversoft, and game intro movies play at startup. Press **A** or **B** to skip the current movie, or **Start** to skip the remaining intros. Use `--autoload` when preparing the SD folder to load a personal save at startup.
- On a physical **New 3DS**, build 0311 fixed the reported music dropouts. In Azahar, build 0312 completed 1,080 frames of skating in Moscow in stereo. On dense maps, frame rate varies with the direction the camera faces.
- With the **Old 3DS** profile in Azahar, build 0312 loaded the School II scene and its collision data. Build 0310 was also tested skating in School II and Venice with the Old 3DS profile. For a first run, try **Free Skate → School II** in mono. Large levels remain demanding on this model; stability and performance depend on the scene.
- For build 0315, the renderer was checked from five camera positions in Hawaii and five in Moscow in Azahar. The packaged build also reached gameplay in Moscow. All 20 host tests passed with AddressSanitizer and UndefinedBehaviorSanitizer, alongside 37 Python tests. The latest wall fixes await confirmation on physical hardware.

For smoother opening movies on Old 3DS, generate the optional converted videos from your own PC installation after preparing the SD folder. Install FFmpeg with Bink decoding support and run:

```sh
python3 tools/prepare_old_openings.py "/path/to/Game/Data/movies/bik" "out/3ds/thug1_source_engine_0347/data/movies/old"
```

The output directory must not already exist. The conversion can take time and requires additional storage. The game selects these files on Old 3DS.

## Easy build

1. Extract the complete repository ZIP into a writable local folder, or clone this repository there. Install and start [Docker Desktop](https://www.docker.com/products/docker-desktop/) with Linux containers enabled and access to the project and input folders.
2. Have two inputs ready: your supported, unmodified PC installation (`Game/Data`) and a **separate, authorized Git checkout of the original engine**, containing `Code/` and `cmake_files.cmake`. The PC game files alone do not contain the engine source needed for this build; the supported engine identifiers are listed in the manual instructions below.
3. Double-click **`Build-macOS.command`** on an Intel or Apple Silicon Mac, or **`Build-Windows.bat`** on 64-bit Windows. Select the engine checkout and then the installed game folder or its `Game/Data` folder. If a folder dialog is unavailable, the launcher reports an error; run it again and provide paths as described below.
4. Wait for the build and preparation to finish. If a folder with the same name already exists in `/3ds/` on the SD card, **back it up before copying**, including `source-saves/` and any `autoload_save.txt`. Copy the game folder inside the printed `out/build-…/3ds/` directory to `/3ds/` on the SD card, then copy your saved files from the backup into the new folder. Select **THUG 3DS** in Homebrew Launcher. The builder does not create or overwrite a save.

### Mini CIA on the HOME Menu

Keep the folder name and location exactly as shown. For a one-click build, open the new `out/build-…/` directory. For a manual build, open `out/`.

1. Copy `3ds/thug1_source_engine_0347/` to `SD:/3ds/thug1_source_engine_0347/`. Check that it contains `data/`. You need this folder even when using only the CIA.
2. Copy `cias/THUG.cia` to `SD:/cias/`, install it with FBI and launch **THUG** from the HOME Menu. This replaces any test application using title ID `000400000F3E4600`. Use the 3DSX instead if you need to keep that application installed.
3. Both formats use `SD:/3ds/thug1_source_engine_0347/source-saves/`. Back up older saves before copying them. There is no automatic migration.

To skip CIA packaging, pass `--3dsx-only` to `tools/one_click.py`. For manual builds, omit both `mini_cia.py` commands. Move any existing `out/cias/THUG.cia` aside before repacking.

The first run downloads a checksum-verified uv launcher, a private Python runtime and the Docker SDK image. By default, each run downloads checksum-verified makerom and bannertool archives and the pinned FFmpeg sources into its temporary build volume, which is removed when the run finishes. A separate local compiler cache, limited to 1 GB, speeds up later builds; remove it with `docker volume rm thug-3ds-compiler-cache-v1` when no build is running. Allow at least **15 GB** free for downloads, compilation and temporary Docker storage, plus about **3 GB** on the SD card. Check Docker Desktop's disk-image limit as well as free space on the computer. Each run creates a separate output folder; existing builds and game files are not changed. The `.installer/`, `out/` and generated game files are local and ignored by Git. Opening movies play by default.

On macOS, if the downloaded launcher does not open, extract the complete ZIP first and use Finder's **Open** command. If the file lacks execute permission, run `chmod +x Build-macOS.command` in the extracted folder once. The Windows launcher requires 64-bit Windows and Docker Desktop. Its bootstrap was checked on Windows in GitHub Actions; the complete game build has not yet been tested on Windows.

For terminal use, pass the paths explicitly:

```sh
python3 tools/one_click.py --engine "/path/to/authorized-engine-checkout" --data "/path/to/THUG/Game/Data"
```

## Build and install

The commands in this section are the manual alternative to the easy build above.

The tested setup is macOS with Python **3.11+**, Git, Clang/Clang++, Make, CMake **3.20+**, Ninja, and Docker with Linux/amd64 support. On macOS, Apple’s Command Line Tools provide Clang and Make. Use a local filesystem for the source and temporary files, and give Docker access to the project directory. Run the commands below **from the root of this repository**. Initial tool installation and dependency downloads require internet access.

### 1. Prepare the engine and media sources

Point the first command at your authorized engine Git checkout containing `Code/` and `cmake_files.cmake`. Keep your unmodified PC `Game/Data` directory handy for step 3. The build tools check the inputs against these identifiers.

| Input | Expected Git object ID |
|---|---|
| `HEAD:Code` tree | `fcc181d6687e66a705ab0671187e81c0d5052232` |
| `HEAD:cmake_files.cmake` file | `a6ab241675c2c0f7fc595e6c941c5bed2fdcd0e1` |
| FFmpeg n7.1.1 | `db69d06eeeab4f46da15030a80d539efb4503ca8` |

```sh
python3 tools/prepare_engine.py "/path/to/authorized-engine-checkout"
python3 tools/media_codec.py fetch
python3 tools/mini_cia.py fetch
```

The first command prepares a local copy of the engine sources with the 3DS changes applied. The second fetches FFmpeg from its official repository, verifies the revision, and prepares the Bink and WAV decoders.

### 2. Build the 3DS application and host tools

```sh
docker build --platform linux/amd64 -t rethpsu-sdk:0.1 .
docker run --rm --platform linux/amd64 --network none \
  -v "$PWD:/project" -w /project rethpsu-sdk:0.1 python3 build.py arm -j 4
docker run --rm --platform linux/amd64 --network none \
  -v "$PWD:/project" -w /project rethpsu-sdk:0.1 python3 tools/mini_cia.py pack
python3 build.py host -j 4
```

The ARM build produces `build/arm/thug1_full_engine.3dsx` and `build/arm/thug1_full_engine.smdh`. The host build produces the tools that prepare textures, models, and level archives. The reference build used the included Dockerfile and the ARM command above with devkitARM r68, libctru 2.7.0, citro3d 1.7.1, and tex3ds 2.3.0. The Dockerfile uses the devkitPro base image, and the available package versions can change. [devkitPro Docker](https://github.com/devkitPro/docker)

### 3. Prepare the SD card folder

```sh
python3 make_sd.py --data "/path/to/THUG/Game/Data" --sdk-image rethpsu-sdk:0.1
```

The supported PC data directory contains 6,803 original files. The script verifies their contents, copies the assets, extracts the images needed by the skater editor, and prepares textures, simplified geometry, and smaller asset sets for Old 3DS. To carry over a save, add `--save-dir "/path/to/source-saves" --autoload "Kevin Baskin"` to the command and substitute your save’s exact in-game name. Each run needs a fresh output directory. If `out/3ds/thug1_source_engine_0347` already exists, move it aside first.

### 4. Install and play

Allow about **3 GB** of free space on a FAT32 SD card. Copy the entire `out/3ds/thug1_source_engine_0347` folder into `/3ds/` on the card and select **THUG 3DS** in the Homebrew Launcher. The startup log is written to `source_engine_boot.txt` in the application folder. When reporting a crash, include the console model, mono or stereo mode, level, and what you were doing just before it happened.

### Upgrading from an earlier build

Install `thug1_source_engine_0347` alongside the previous build. Copy your `source-saves/` folder and, if present, your `autoload_save.txt` into the new folder to keep your progress. Intro movies play by default. To skip them, place a file named `skip_opening.txt` in the new application folder.

## Простая сборка

1. Распакуйте ZIP репозитория целиком в локальную папку с правом записи или клонируйте туда репозиторий. Установите и запустите [Docker Desktop](https://www.docker.com/products/docker-desktop/) с Linux-контейнерами и доступом к папке проекта и входным каталогам.
2. Подготовьте два источника: установленную немодифицированную PC-версию игры (`Game/Data`) и **отдельный Git-каталог совместимого исходного движка**, который вы вправе использовать. В нём должны быть `Code/` и `cmake_files.cmake`. В файлах установленной игры нужного исходного кода нет; идентификаторы подходящей версии приведены ниже.
3. Дважды нажмите **`Build-macOS.command`** на Mac с Intel или Apple Silicon либо **`Build-Windows.bat`** на 64-битной Windows. Выберите папку исходного движка, затем папку установленной игры или её `Game/Data`.
4. Дождитесь окончания подготовки. Если в `/3ds/` на SD-карте уже есть папка с таким именем, **сначала сделайте её резервную копию**, включая `source-saves/` и `autoload_save.txt`, если он есть. Скопируйте папку игры из показанного пути `out/build-…/3ds/` в `/3ds/` на SD-карте, затем перенесите сохранения из резервной копии в новую папку. Запустите **THUG 3DS** через Homebrew Launcher. Сборщик не создаёт и не перезаписывает сохранение.

### Мини-CIA для меню HOME

Для автоматической сборки откройте новую папку `out/build-…/`, для ручной — `out/`.

1. Скопируйте `3ds/thug1_source_engine_0347/` в `SD:/3ds/thug1_source_engine_0347/`. Проверьте, что внутри есть папка `data/`. Для запуска CIA сохраните этот путь и имя папки.
2. Скопируйте `cias/THUG.cia` в `SD:/cias/`, установите через FBI и запустите **THUG** из меню HOME. Установка заменит тестовое приложение с тем же Title ID `000400000F3E4600`. Чтобы сохранить установленную тестовую версию, используйте 3DSX.
3. Оба формата используют `SD:/3ds/thug1_source_engine_0347/source-saves/`. Сначала сделайте резервную копию старых сохранений. Автоматического переноса нет.

В релиз входит сборщик. Сама мини-CIA содержит скомпилированный движок и создаётся на вашем компьютере. Если нужен только 3DSX, добавьте `--3dsx-only` к команде запуска `tools/one_click.py`. При ручной сборке можно пропустить обе команды `mini_cia.py`. Перед повторной упаковкой переместите ранее созданный `out/cias/THUG.cia` в другую папку.

На Old 3DS при запуске включена исходная дальность. Нажмите **CFG → Y → Start**, чтобы изменить её до выхода из игры. Во Free Skate упрощены движение транспорта и эффекты. Чтобы отключить этот режим, добавьте пустой файл `full_ambient.txt` в папку игры.

Нужны интернет и свободное место: не менее **15 ГБ** для инструментов, сборки и временного хранилища Docker, а также около **3 ГБ** на SD-карте. Проверьте лимит дискового образа Docker Desktop. При первом запуске программа скачивает uv с проверкой SHA-256, отдельный Python и образ SDK. По умолчанию сборщик загружает makerom и bannertool и проверяет SHA-256 обоих архивов. Зафиксированная версия FFmpeg скачивается при каждом запуске во временный том Docker, который затем удаляется. Отдельный локальный кэш компилятора ограничен 1 ГБ и ускоряет следующие сборки; его можно удалить командой `docker volume rm thug-3ds-compiler-cache-v1`, когда сборщик не запущен. Каждый запуск создаёт новую папку результата; исходные файлы и прежние сборки не перезаписываются. Каталоги `.installer/`, `out/` и игровые данные остаются локальными и исключены из Git. Вступительные ролики включены.

Если на Mac файл после скачивания не запускается, сначала распакуйте ZIP целиком и выберите **«Открыть»** в Finder. Если отсутствует право на запуск, один раз выполните в папке проекта `chmod +x Build-macOS.command`. Запускатель рассчитан на 64-битную Windows с Docker Desktop. Его начальный запуск проверен на Windows в GitHub Actions; полная сборка игры на Windows ещё не проверена.

Для запуска из терминала пути можно передать явно:

```sh
python3 tools/one_click.py --engine "/путь/к/исходному-движку" --data "/путь/к/THUG/Game/Data"
```

## Сборка и установка

Далее приведён альтернативный способ ручной сборки.

Для сборки нужны установленная PC-версия игры и отдельно совместимые исходники движка, которые вы вправе использовать. Версия 0.3.0 отображается в Homebrew Launcher как **THUG 3DS**.

Рабочая конфигурация — macOS с Python **3.11+**, Git, Clang/Clang++, Make, CMake **3.20+**, Ninja и Docker с поддержкой Linux/amd64. Для исходников и временных файлов используйте локальную файловую систему. На macOS инструменты командной строки Apple предоставляют Clang и Make. Команды ниже выполняются **из корня этого комплекта**. Docker должен видеть каталог проекта. Доступ к сети нужен при первой установке инструментов и получении открытых библиотек.

**1. Подготовьте входные файлы.** Укажите путь к Git-каталогу, где лежат `Code/` и `cmake_files.cmake`, и отдельно путь к установленной немодифицированной `Game/Data`. Сборщик проверяет точное содержимое входов. Проверенные идентификаторы Git приведены ниже.

| Вход | Идентификатор |
|---|---|
| Дерево `HEAD:Code` | `fcc181d6687e66a705ab0671187e81c0d5052232` |
| Файл `HEAD:cmake_files.cmake` | `a6ab241675c2c0f7fc595e6c941c5bed2fdcd0e1` |
| FFmpeg n7.1.1 | `db69d06eeeab4f46da15030a80d539efb4503ca8` |

```sh
python3 tools/prepare_engine.py "/path/to/authorized-engine-checkout"
python3 tools/media_codec.py fetch
python3 tools/mini_cia.py fetch
```

Первая команда создаёт локальное представление исходников с правками для 3DS. Вторая получает FFmpeg из официального репозитория, проверяет ревизию и готовит декодеры Bink/WAV.

**2. Соберите программу и инструменты подготовки данных.**

```sh
docker build --platform linux/amd64 -t rethpsu-sdk:0.1 .
docker run --rm --platform linux/amd64 --network none \
  -v "$PWD:/project" -w /project rethpsu-sdk:0.1 python3 build.py arm -j 4
docker run --rm --platform linux/amd64 --network none \
  -v "$PWD:/project" -w /project rethpsu-sdk:0.1 python3 tools/mini_cia.py pack
python3 build.py host -j 4
```

ARM-сборка создаёт `build/arm/thug1_full_engine.3dsx` и `build/arm/thug1_full_engine.smdh`. Сборка на компьютере готовит инструменты для текстур, моделей и архивов уровней. Версии SDK для контрольной сборки — devkitARM r68, libctru 2.7.0, citro3d 1.7.1 и tex3ds 2.3.0. Проверены сборка образа из прилагаемого Dockerfile, его версии SDK и ARM-команда из инструкции. Dockerfile использует базовый образ devkitPro. Содержимое пакетов в его репозитории может меняться. [devkitPro Docker](https://github.com/devkitPro/docker)

**3. Соберите папку для SD.**

```sh
python3 make_sd.py --data "/path/to/THUG/Game/Data" --sdk-image rethpsu-sdk:0.1
```

Проверенный каталог PC-игры содержит 6 803 исходных файла. Скрипт проверяет их содержимое, копирует ресурсы, извлекает недостающие изображения для редактора скейтера и готовит текстуры, упрощённую геометрию и наборы для Old 3DS. Для поддержки существующего прогресса добавьте к этой же команде параметры `--save-dir "/path/to/source-saves" --autoload "Kevin Baskin"`, подставив имя вашего сохранения из игры. Каждая сборка создаётся в новой папке. Если `out/3ds/thug1_source_engine_0347` уже существует, сначала переместите её в другое место.

Для более плавных вступительных роликов на Old 3DS можно после подготовки папки карты преобразовать свои PC-ролики. Установите FFmpeg с поддержкой Bink и выполните:

```sh
python3 tools/prepare_old_openings.py "/path/to/Game/Data/movies/bik" "out/3ds/thug1_source_engine_0347/data/movies/old"
```

Выходной папки до запуска быть не должно. Преобразование занимает время и требует дополнительного места.

**4. Запустите игру.** Скопируйте `out/3ds/thug1_source_engine_0347` в `/3ds/` на карте FAT32. Оставьте около **3 ГБ** свободного места. В Homebrew Launcher выберите **THUG 3DS**. Журнал запуска появляется рядом с игрой в `source_engine_boot.txt`. Для сообщения об ошибке укажите модель консоли, режим моно/стерео, уровень и действие перед сбоем.

### Если у вас уже есть предыдущая сборка

Установите папку `thug1_source_engine_0347` рядом с прежней. Чтобы продолжить игру, скопируйте свою папку `source-saves/` и, если он у вас есть, файл `autoload_save.txt` в папку 0347. Вступление включено по умолчанию. Файл `skip_opening.txt` в папке новой версии включает его пропуск.

## License and third-party components

The original 3DS port code and build tools in this repository are released under the MIT license. Keep the copyright notice and license text when redistributing those files. Third-party components retain their own licenses. [MIT license](LICENSE) · [Third-party notices](THIRD-PARTY.md)

The game title identifies compatibility. The original engine, game assets, and music remain the property of their respective rights holders. Distributing an executable that incorporates the original engine, or distributing game assets, requires a separate legal basis. This repository provides the port materials for local builds. [WIPO Copyright Treaty, Articles 4 and 6](https://www.wipo.int/treaties/en/ip/wct/) · [FFmpeg legal information](https://ffmpeg.org/legal.html)
