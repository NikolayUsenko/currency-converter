# Сборка и распространение Currency Converter

C++17, CMake 3.21+ и Qt 6.4+ (Widgets, Network, Sql, Concurrent).
Два дистрибутива: переносимый ZIP для Windows x64 и DEB для Ubuntu amd64.
Это разные форматы: в ZIP лежат библиотеки Qt, а при установке DEB их
устанавливает менеджер пакетов той же версии Ubuntu, где был собран пакет.

## Ubuntu 24.04 x86-64

Из корня репозитория:

```bash
sudo apt update
sudo apt install build-essential cmake ninja-build dpkg-dev qt6-base-dev libqt6sql6-sqlite qt6-qpa-plugins
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build --parallel 2
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
cpack --config build/CPackConfig.cmake -G DEB -B dist
sudo apt install ./dist/currency-converter_*_amd64.deb
CurrencyConverter
```

Исполняемый файл находится в `/usr/bin`, ярлык в списке приложений называется
«Конвертер валют». Состав пакета и список зависимостей доступны без установки:
`dpkg-deb --contents dist/*.deb` и `dpkg-deb --field dist/*.deb Depends`.
Сборка под более новую систему не гарантирует совместимость со старой.

## Windows x64

Нужны Visual Studio 2022 с компонентом «Разработка классических приложений на C++»,
CMake и комплект Qt **MSVC 2022 64-bit** (например, Qt 6.8.3). В PowerShell
Developer Shell для VS укажите фактический путь к комплекту Qt:

```powershell
$env:CMAKE_PREFIX_PATH = 'C:\Qt\6.8.3\msvc2022_64'
cmake -S . -B build-win -A x64
cmake --build build-win --config Release --parallel 2
$env:PATH = "$env:CMAKE_PREFIX_PATH\bin;$env:PATH"
ctest --test-dir build-win -C Release --output-on-failure
cpack --config build-win/CPackConfig.cmake -C Release -G ZIP -B dist
```

CPack вызывает `windeployqt` из того же комплекта. В ZIP помещаются exe,
библиотеки, платформенный плагин Windows, драйвер SQLite и TLS-бэкенд.
На компьютере пользователя распакуйте **весь** ZIP в одну папку и откройте
`CurrencyConverter.exe` оттуда; перенос одного exe недостаточен.

## Автоматические и ручные проверки

В GitHub Actions процесс **Build distributions** собирает Release на двух ОС,
запускает CTest, формирует файлы `dist/`, устанавливает DEB либо распаковывает
ZIP и проверяет, что установленное приложение запускается. ZIP проверяется без
Qt SDK в PATH. Дистрибутивы доступны как артефакты соответствующего запуска;
рабочий процесс не публикует релиз и не меняет теги.

Проверка процесса не заменяет проверку интерфейса. На чистом компьютере
проверьте заголовок и значок окна, выполните конвертацию, откройте историю,
перезапустите приложение и убедитесь, что запись осталась. Для проверки внешнего
API отдельно нужен работающий интернет. Пользовательские данные не хранятся
в каталоге сборки или в самом архиве дистрибутива.
