# Klad (Клад) — Radio-86RK C++ Linux Terminal Port

*[Читать на русском языке](#клад--c-порт-игры-для-радио-86рк-для-терминала-linux)*

A modern C++ port of the classic 1980s Soviet computer game **Klad** (`klad.rk`), originally written in Intel 8080 (КР580ВМ80А) machine code for the **Radio-86RK** (Радио-86РК) personal computer. 

This project translates the original 8080 binary logic into C++ to run natively in a standard Linux terminal.

## About the Original Game

**Klad** ("Treasure") is a classic labyrinth-style arcade puzzle game inspired by *Lode Runner* and *Dig Dug* / *Heiankyo Alien* mechanics, adapted for the character-graphics display (64×25 text mode) of the Radio-86RK. 

The player navigates multi-level mazes, collects treasure chests, avoids patrolling guards, and utilizes temporary traps/digging mechanics (depending on the specific RK revision) to clear all levels.

## Features

* **Faithful Logic:** Reconstructed directly from the original `klad.rk` 8080 binary.
* **Native Linux Terminal Support:** Runs directly in the terminal using standard ANSI escape sequences / `ncurses` (adjust as applicable to your implementation) without requiring an 8080 emulator.
* **Zero-Config Gameplay:** Fast startup and responsive keyboard controls.

## Prerequisites & Building

### Requirements
* A Linux environment
* A C++17 (or newer) compatible compiler (`g++` or `clang++`)
* `make`

### Compilation

Clone the repository and build the binary:

```bash
git clone https://github.com/kzheludev/klad.git
cd klad
```

**Using Make:**
```bash
make
```

**Or compiling directly with g++:**
```bash
g++ -std=c++17 -O2 klad.cpp -o klad
```

## Usage & Controls

Run the compiled executable from your terminal:

```bash
./klad                # Unicode glyphs, black and white
./klad --ascii        # glyphs close to the original RK font
./klad --level 7      # start on level 7
./klad --sticky       # keep moving until SPACE / another direction
./klad --color        # colour
```

*(Ensure your terminal window is at least **64×26** characters in size for proper rendering.)*

### Controls
* **Arrow Keys:** Move character (Up, Down, Left, Right)
* **`Q` or `Z` (Й/Я on a Russian layout):** Fire left: breaks wooden walls
* **`W`, `X` or `^` (Ц/Ч):** Fire right: breaks wooden walls
* **`0`–`9`:** Speed (0 = fastest, 5 = default)
* **`.`:** Skip to the next level (this key is in the original too)
* **`:` or `Esc`:** Quit

## Legal & Disclaimer

### Port Source Code
The C++ source code written for this port is provided for educational, historical preservation, and personal entertainment purposes. Unless otherwise specified in a `LICENSE` file in this repository, the C++ port code is released under the **MIT License**.

### Original Game Copyright
* **Original Game:** *Klad* (`klad.rk`) for Radio-86RK (circa late 1980s).
* All rights, titles, and intellectual property associated with the original game design, level layouts, and original 8080 binary remain the property of their original authors/copyright holders. 
* This project is an independent, non-commercial fan reverse-engineering and preservation effort. No original proprietary ROMs or copyrighted binaries are distributed with this repository (or if data arrays were extracted from the public domain/abandonware `.rk` tape image, they are used strictly under fair use for interoperability and preservation).

---

# Клад — C++ порт игры для «Радио-86РК» для терминала Linux

Порт классической советской компьютерной игры **«Клад»** (`klad.rk`) на современный язык C++ для запуска в терминале Linux. Оригинальная игра была написана в машинных кодах процессора КР580ВМ80А (Intel 8080) для легендарного радиолюбительского компьютера **«Радио-86РК»**.

Проект представляет собой трансляцию/реконструкцию логики оригинального бинарного файла `klad.rk` в нативный код на C++.

## Об оригинальной игре

**«Клад»** — культовая аркадная головоломка конца 1980-х годов, использующая псевдографический текстовый режим экрана «Радио-86РК» (64×25 знакомест). 

Игроку предстоит исследовать лабиринты, собирать сундуки с сокровищами, избегать преследующих охранников и использовать особенности окружения для прохождения уровней.

## Особенности порта

* **Аутентичная игровая логика:** Воссоздана на основе дизассемблирования оригинального бинарного файла `klad.rk`.
* **Нативный запуск в Linux:** Работает напрямую в терминале без необходимости использования эмуляторов «Радио-86РК».
* **Минимальные зависимости:** Быстрая сборка и запуск.

## Сборка и установка

### Требования
* ОС Linux
* Компилятор с поддержкой стандарта C++17 или выше (`g++`)
* Утилита `make`

### Компиляция

Клонируйте репозиторий и выполните сборку:

```bash
git clone https://github.com/kzheludev/klad.git
cd klad
```

**С помощью Make:**
```bash
make
```

**Или напрямую через g++:**
```bash
g++ -std=c++17 -O2 klad.cpp -o klad
```

## Запуск и управление

Запустите скомпилированный файл в терминале:

```bash
./klad                # символы Unicode, чёрно-белый режим
./klad --ascii        # символы, близкие к оригинальному шрифту РК
./klad --level 7      # начать с 7-го уровня
./klad --sticky       # продолжать движение до нажатия ПРОБЕЛА или смены направления
./klad --color        # цветной режим
```

*(Рекомендуемый минимальный размер окна терминала — **64×25** символов).*

### Управление
* **Стрелки:** движение персонажа (вверх, вниз, влево, вправо)
* **`Q` или `Z` (`Й`/`Я` в русской раскладке):** выстрел влево — разрушает деревянные стены
* **`W`, `X` или `^` (`Ц`/`Ч`):** выстрел вправо — разрушает деревянные стены
* **`0`–`9`:** скорость игры (`0` — самая высокая, `5` — по умолчанию)
* **`.`:** перейти на следующий уровень (эта клавиша была и в оригинале)
* **`:` или `Esc`:** выход

## Правовая информация и отказ от ответственности

### Исходный код порта
Исходный код на языке C++, написанный в рамках данного проекта, предоставляется в образовательных целях, для сохранения цифрового наследия и личного некоммерческого использования. Если в репозитории не указано иное (в файле `LICENSE`), код порта распространяется под лицензией **MIT**.

### Авторские права на оригинальную игру
* **Оригинальная игра:** «Клад» (`klad.rk`) для ПЭВМ «Радио-86РК» (конец 1980-х гг.).
* Все права на оригинальную концепцию, дизайн уровней и оригинальный машинный код принадлежат их законным авторам и правообладателям.
* Данный проект является независимой некоммерческой инициативой по реверс-инжинирингу и сохранению ретро-игр. Проект не преследует коммерческих целей.
