[English](README.md) | Polski

# avr-evb-labs

![Zdjęcie płytki EvB 4.3. Cyfry wyświetlacza zapalają się jedna po drugiej, potem coraz szybciej, aż stoi C-01. Obok linie ATmega32](docs/assets/banner.webp)

[![CI](https://github.com/hapole0n/avr-evb-labs/actions/workflows/ci.yml/badge.svg)](https://github.com/hapole0n/avr-evb-labs/actions/workflows/ci.yml)
[![Licencja: MIT](https://img.shields.io/badge/licencja-MIT-000080)](LICENSE)
![ATmega32](https://img.shields.io/badge/ATmega32-16%20MHz-008080)
![C11](https://img.shields.io/badge/C-gnu11-808080)

Trzy programy w C na czerwoną płytkę z ATmega32: timer, rejestrator napięcia i częstościomierz. To trzy zadania naszej grupy z jesieni 2026, które na zajęciach działały na prawdziwej płytce. Później powstała ich nowa wersja z małych modułów, 86 testów i symulowana płytka, na której testy wciskają przyciski, piszą w terminalu i odczytują wyświetlacz.

W symulacji wyszedł błąd, którego na zajęciach nikt nie zauważył. Nasz licznik mierzył okres bez pomyłki do 50 kHz. Między 80 a 200 kHz mylił się mniej więcej raz na 120 odczytów, a od 300 kHz za każdym razem, bo brał dwa okresy albo więcej za jeden. Nowa wersja mierzy poprawnie do 650 kHz.

![Licznik mierzy 12 345 Hz: wyświetlacz, terminal i sygnał na wejściu](docs/assets/counter.webp)

Zdjęcie jest prawdziwe, zrobione przy zgaszonym wyświetlaczu. Światło jest dorysowane: segment świeci wtedy, gdy włącza go symulowany mikrokontroler. Film pokazuje nowy program w symulatorze, a nie na płytce.

## Na prawdziwej płytce

![Po lewej komputer na zajęciach i płytka, po prawej wyświetlacz z liczbą 05 i znakiem pauzy oraz komunikat AVR Studio](docs/assets/class.webp)

To zadanie 1 na zajęciach 17 grudnia 2026. W terminalu widać `S1 - Pauza, czas: 0min 36sek`, a na wyświetlaczu interwał 05 i dwie kreski pauzy.

| | Prawdziwa płytka, na zajęciach | Symulator, teraz |
|---|---|---|
| Wersje z zajęć w `coursework/` | tak, wszystkie trzy zadania | tak, pliki hex zbudowane na zajęciach w AVR Studio 17 grudnia |
| Nowe programy w `firmware/` | **nie** | tak, wszystkie testy |

Na płytce sprawdzaliśmy kolejno funkcje programów. Zmierzonych wartości ani nazwy wgranego pliku nikt nie zapisał. Liczby poniżej pochodzą z symulatora, a rozmiary z kompilatora.

## Trzy programy

| Zadanie | Co robi | Zajęcia |
|---|---|---|
| 1, `timer.c` | Odmierza 5, 10, 35 albo 42 minuty do przodu lub do tyłu, krokami po 250 ms. Start, pauza, kierunek i koniec przyciskami albo z terminala | 5, 12 i 26 listopada |
| 2, `recorder.c` | Pyta o liczbę serii, kanały i odstęp, sprawdza każdą odpowiedź, a potem mierzy napięcia bez liczb zmiennoprzecinkowych | 26 listopada, 3 grudnia |
| 3, `counter.c` | Częstotliwość z bramką 1, 2 lub 5 s, liczba zdarzeń, okres z zegarem 16, 8 lub 1 MHz. Ustawienia pamięta w EEPROM | 10 i 17 grudnia |

Nowe programy odpowiadają tymi samymi słowami co stare. Test odtwarza jeden scenariusz wciśnięć i poleceń na pliku hex z zajęć i na nowym, a potem porównuje każdą linię terminala i wyświetlacz.

## Wyniki

| | Wersja z zajęć | Teraz |
|---|---:|---:|
| Najwyższa sprawdzona częstotliwość, przy której wszystkie 120 okresów wyszło dobrze | 50 kHz | 650 kHz |
| Odpowiedzi na 40 wklejonych poleceń | 4 | 40 |
| Czas pokazany po 8 s pracy z 40 krótkimi pauzami | 10 s | 8 s |
| Zbocza policzone w 1 s przy 1 MHz | 1 000 000 do 1 000 001 | 1 000 000 |
| RAM timera, rejestratora i licznika (z 2048 bajtów) | 789, 1222, 85 | 186, 219, 183 |
| Flash timera, rejestratora i licznika (z 32 768 bajtów) | 4780, 5944, 5584 | 3098, 4206, 5168 |

`python tools/measure.py` mierzy to od nowa i zapisuje [results.json](results.json). Tylko RAM wersji z zajęć jest tam wpisany na stałe: odczytano go z plików AVR Studio, których nie ma w repozytorium, bo zawierają nazwy folderów komputera z zajęć.

![Zmierzony okres podzielony przez prawdziwy, od 1 kHz do 1 MHz](docs/assets/period.png)

Każdy punkt to dziesięć odczytów. W dłuższym pomiarze, po 120 odczytów na częstotliwość, wersja z zajęć nie pomyliła się ani razu przy 50 kHz, po jednym razie przy 80, 100, 150 i 200 kHz, 73 razy przy 250 kHz i za każdym razem przy 300 i 400 kHz. Nowa nie pomyliła się ani razu do 650 kHz, a przy 800 kHz sześć razy.

Wersja z zajęć uruchamia przerwanie przy każdym zboczu. Następne zbocze czeka, aż przerwanie się skończy, a przy krótkim okresie zdąży je nadpisać kolejne. Nowa wersja najpierw próbuje złapać oba zbocza w pętli przy wyłączonych przerwaniach, co trwa najwyżej około 40 mikrosekund. Jeśli zbocza przyjdą w tym czasie, okres jest gotowy. Jeśli nie przyjdą, okres jest na tyle długi, że wystarczy przerwanie.

## Po co wyświetlaczowi przerwanie

![Wyświetlacz zwolniony 500 razy: cyfra po cyfrze, obok linie mikrokontrolera](docs/assets/multiplex.gif)

Cztery cyfry mają wspólne linie segmentów, więc świecić może tylko jedna, a po milisekundzie zastępuje ją następna. W ciągu 4 ms zapali się każda, czyli wyświetlacz odświeża się 250 razy na sekundę.

Gdyby robił to program główny, musiałby wracać do wyświetlacza co milisekundę. Tymczasem często na coś czeka: na puszczenie przycisku, na wysłanie znaku, na koniec pomiaru. Przez ten czas świeciłaby jedna cyfra, a trzy byłyby ciemne. Dlatego timer 2 przerywa program 1000 razy na sekundę i cyfrę zmienia przerwanie.

![Jedno przerwanie z numerami taktów](docs/assets/interrupt.png)

Przerwanie licznika zajmuje 142 z 16 000 taktów milisekundy, czyli 0,89 procent czasu. Zanim zmienią się segmenty, gasną wszystkie cyfry. Bez tych 13 taktów poprzednia cyfra pokazałaby na chwilę wzór następnej.

Im dłuższe przerwanie, tym mniej czasu zostaje dla programu. Tak wypadł pomiar z opóźnieniem wstawionym do przerwania:

![Czas, który zostaje dla programu, i odświeżanie wyświetlacza w zależności od długości przerwania](docs/assets/longer_interrupt.png)

| Przerwanie | Czas dla programu | Odświeżanie | Timer po 5 s |
|---:|---:|---:|---|
| 6 µs | 99,4 % | 250 Hz | 5 s |
| 506 µs | 49,4 % | 250 Hz | 5 s |
| 956 µs | 4,4 % | 250 Hz | 5 s |
| 1006 µs | 0,04 % | 248 Hz | program nie odczytał nawet polecenia startu |
| 2006 µs | 0,02 % | 125 Hz | to samo |

Przy 956 mikrosekundach wszystko jeszcze działa. Przy 50 więcej następne przerwanie czeka, zanim skończy się poprzednie, a program dostaje między nimi jedną instrukcję. Wyświetlacz wygląda wtedy nadal dobrze, więc jego działanie nic nie mówi o reszcie programu.

## Jak działa licznik

```mermaid
flowchart LR
    IN["wejście f/L/T"] --> T1["timer 1 liczy zbocza (T1)"]
    IN --> ICP["timer 1 zapisuje chwilę zbocza (ICP1)"]
    T2["timer 2, co 1 ms"] -->|otwiera i zamyka bramkę| T1
    T2 --> DISP["następna cyfra"]
    T1 --> MAIN["program główny"]
    ICP --> MAIN
    MAIN -->|bufor i przerwanie| TX["terminal, 9600 bit/s"]
    RX["wpisany znak"] -->|przerwanie i bufor| MAIN
```

Bramka otwiera się i zamyka w pierwszych liniach przerwania timera 2, więc trwa całkowitą liczbę milisekund odmierzonych kwarcem. W milisekundzie przed otwarciem i przed zamknięciem bramki przerwanie odbiornika jest wyłączone. Znak, który wtedy przyjdzie, czeka w układzie i nie przesuwa bramki.

Timer to mała maszyna stanów bez rejestrów sprzętowych (`logic/stopwatch.c`), dlatego test na komputerze przechodzi wszystkie cztery interwały do końca w kilka milisekund:

```mermaid
stateDiagram-v2
    [*] --> Stop
    Stop --> Praca: S1
    Praca --> Pauza: S1
    Pauza --> Praca: S1
    Praca --> Sygnał: maksimum, zero albo S5 przez 1 s
    Pauza --> Sygnał: S5 przez 1 s
    Sygnał --> Stop: LED3 mignęła 3, 5 albo 1 raz
```

## Komunikat o pamięci

17 grudnia AVR Studio nie przyjęło pierwszej pełnej wersji zadania 3: "The contents of the objectfile exceeds the maximum program memory of the device". W następnej wersji zamiast `sprintf` jest mała funkcja, a wszystkie teksty leżą w pamięci flash. Po kompilacji w avr-gcc 7.3.0 program zmalał z 8286 do 5474 bajtów, a RAM z 792 do 85 bajtów. AVR Studio na zajęciach zrobiło z tego samego źródła 5584 bajty. Ta wersja działała na płytce.

![Flash i RAM wszystkich wersji](docs/assets/memory.png)

Rozmiar nie tłumaczy tego komunikatu. Układ ma 32 768 bajtów, a 8286 zajmuje jedną czwartą. Po kompilacji w avr-gcc 7.3.0 program jest o 94 bajty większy niż 8192, co wygląda na narzędzie ustawione na mniejszy układ, ale dowodu na to nie ma.

## Co poszło nie tak i co zmieniłem

| Problem | Jak wyszedł | Zmiana |
|---|---|---|
| Wersja z zajęć bierze od dwóch do dziewięciu okresów za jeden, od 300 kHz w każdym odczycie | przegląd częstotliwości w symulatorze | pętla dla krótkich okresów, przerwanie dla długich |
| Polecenia ginęły, gdy płytka wysyłała tekst, 36 z 40 | test z wklejonym tekstem | bufory i przerwania w obu kierunkach |
| Kroki po 250 ms biegły dalej podczas pauzy, więc 40 pauz dodało 2 s | test z krótkimi pauzami | milisekundy wewnątrz kroku też stają |
| Teksty terminala zapełniały RAM, zadanie 2 zajmowało 1222 z 2048 bajtów | `avr-size` | wszystkie teksty zostają w pamięci flash |
| Symulowany terminal był 17 razy za wolny | czas między dwoma znakami | simavr 1.6 nie wie, że UBRRH i UCSRC mają wspólny adres, prędkość ustawia `sim/evb.c` |
| W każdej sekundzie przy 1 MHz trzy zbocza za dużo | obie wersje myliły się tak samo | simavr liczy dalej po zatrzymaniu timera, `sim/evb.c` nie dopuszcza tych zboczy |

## Uruchomienie

Ubuntu 24.04 albo Debian:

```bash
sudo apt install gcc-avr binutils-avr avr-libc libsimavr-dev gcc make python3-venv
git clone https://github.com/hapole0n/avr-evb-labs && cd avr-evb-labs
python3 -m venv .venv && . .venv/bin/activate
pip install -e ".[dev]"
make -C firmware        # trzy pliki hex i ich rozmiary
pytest                  # trzy do pięciu minut
```

Własny eksperyment:

```python
from evbsim import Board

board = Board("firmware/build/counter.hex")
board.wait_for("instrukcje.")
board.generator(12_345)  # Hz na wejściu f/L/T
board.type("F")  # częstotliwość, bramka 1 s
board.run(200)  # milisekundy
print(board.display())  # C-01
board.type("S")
board.wait_for("Pomiar zakonczony")
print(board.text)
```

Na prawdziwej płytce: `make -C firmware flash APP=counter PROGRAMMER=usbasp`. Tego polecenia nikt jeszcze nie sprawdził, na zajęciach używaliśmy bootloadera i programu AND-Load.

## Struktura

```text
firmware/logic     maszyny stanów, wczytywanie wartości, obliczenia, bez rejestrów, także na komputer
firmware/drivers   wyświetlacz, port szeregowy, tyknięcie 1 ms, przetwornik, timer 1, EEPROM
firmware/apps      timer.c, recorder.c, counter.c
sim/               evb.c: płytka wokół simavr, evbsim: obsługa z Pythona
tests/             86 testów: logika z modelami, programy na symulowanej płytce, wersje z zajęć
tools/             measure.py, films.py, charts.py i styl rysunków
coursework/        pliki z zajęć, bez zmian
```

## Ograniczenia

- Nowe programy nie były jeszcze na prawdziwej płytce.
- simavr zauważa zbocze dopiero między dwiema instrukcjami. Okresy różnią się tam o najwyżej cztery takty zegara, a prawdziwy układ zapisuje je dokładnie.
- Powyżej 650 kHz okres może być błędny bez ostrzeżenia. Do takich sygnałów służą F, G i H. Pomiary kończą się tu na 1 MHz.
- Przy okresie dłuższym niż 5 s może pojawić się komunikat o braku sygnału, bo licznik czeka na dwa zbocza tylko przez 10 s.
- Bufor portu szeregowego ma 64 miejsca. Gdy wkleić naraz więcej niż około 60 znaków, reszta może zginąć.
- simavr nic nie mówi o napięciach, drganiach styków ani o złym kablu USB. Drgania w testach robi sam test.
- S5 jest na linii wejścia sygnału. Przy podłączonym generatorze nie wolno go wciskać.

## O projekcie

Przedmiot Przetworniki inteligentne, studia magisterskie, Politechnika Lubelska, jesień 2026. Zespół: Oleh Kropyva, Illia Lipsha, Ihor Paukov. Nowe programy, symulowana płytka i testy powstały w grudniu 2026.

Pliki w `coursework/` trafiły do gita w grudniu 2026, a każdy commit ma datę swojego pliku. Daty trzech wersji pośrednich (5 i 12 listopada, 10 grudnia) pochodzą z nazw plików, bo kopiowanie zmieniło ich czas, a godzina jest godziną zajęć. Zdjęcia w `docs/photos` też dołączono w grudniu 2026, a napis na komputerze jest na nich zamazany. Wszystko inne ma datę dnia, w którym powstało.

`avr-gcc` 7.3.0 buduje sześć plików hex ze źródeł na nowo, bajt w bajt, i sprawdza to test. Trzy pliki `final_avr_studio.hex` powstały na zajęciach w innej wersji kompilatora i to na nich zmierzono wszystkie liczby wersji z zajęć.

Kod jest na licencji [MIT](LICENSE). Krótkie fragmenty oznaczone `[szablon]` w `coursework/` pochodzą ze szkieletu z zajęć i licencja ich nie obejmuje. Instrukcji do zajęć w tym repozytorium nie ma. Czcionki w `tools/style/fonts`: SIL Open Font License.

Filmy w pełnej jakości są w [wydaniu](https://github.com/hapole0n/avr-evb-labs/releases).

Oleh Kropyva, mail@kropyva.com
