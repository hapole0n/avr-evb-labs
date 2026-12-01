/*
    ====================================================================
    przetworniki inteligentne - zadanie projektowe nr 2
    "inteligentny, mikroprocesorowy rejestrator napiecia"
    grupa izi ip 2.3, zespol nr 2: kropyva, lipsha, paukov
    ====================================================================

    wersja koncowa - wszystkie punkty instrukcji (3.1 - 3.3.3)

    co robi program (w skrocie):
    - po uruchomieniu czeka na sygnal z pc. na wszystkich wyswietlaczach swieci
      tylko segment srodkowy "g", czyli widac: - - - -                     (pkt 3.1)
    - sygnalem startu jest duza litera B wyslana z terminala,
      male b nie uruchamia rejestratora                                    (pkt 3.2)
    - konfiguracja z terminala, kazda wartosc jest sprawdzana i program
      prosi o nia "do skutku", az bedzie poprawna                          (pkt 3.3.1):
        1) liczba powtorzen serii pomiarow: od 3 do 11
        2) seria kanalow: od 1 do 9 kanalow z 0, 1, 3, 7, w dowolnej kolejnosci,
           kanaly moga sie powtarzac (np. 1, 3, 1, 3, 0, 7)
        3) czas miedzy pomiarami: od 2 do 4 s co 0,25 s (np. 2.25)
      na wyswietlaczu cyfra 1, 2 albo 3 = ktory parametr teraz ustawiamy,
      na koniec wszystkie ustawienia w jednej linii terminala
    - zaraz po konfiguracji pomiary napiecia                               (pkt 3.3.2):
      terminal: nr pomiaru, napiecie z 3 miejscami po przecinku, nr kanalu
                i czas od startu pomiarow do odczytu rejestru przetwornika
      wyswietlacz: cyfry 1 i 2 = nr powtorzenia serii, cyfra 3 = "-" (segment g),
                   cyfra 4 = nr pomiaru w serii
    - po pomiarach komunikat w terminalu, znowu "- - - -" i czekanie na B  (pkt 3.3.3)

    przetwornik ac: napiecie odniesienia z wyprowadzenia avcc (5 v), wynik 10 bitow (0..1023)
    w programie nie ma liczb rzeczywistych (float) - napiecie liczymy w miliwoltach
    na liczbach calkowitych i wypisujemy jako wolty z kropka (np. 2473 mv -> "2.473 V")

    kanaly na plytce (rysunek 1 w instrukcji):
      kanal 0 (pa0) - vcc, kanal 1 (pa1) - suwak pot2, kanal 3 (pa3) - masa, kanal 7 (pa7) - masa

    terminal: 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu
    wpisana wartosc zatwierdzamy klawiszem enter. gdy terminal nie wysyla entera,
    program przyjmuje wpisana wartosc po 3 s bez nowego znaku

    budowa programu (od gory do dolu, jak "uporzadkowana struktura kodu" z wykladu):
      czesc 1 - ustawienia, tablice i zmienne
      czesc 2 - funkcje z szablonu prowadzacego (uart)
      czesc 3 - timer1 i przerwanie co 1 ms (wyswietlacz + licznik czasu)
      czesc 4 - wyswietlacz i komunikaty w terminalu
      czesc 5 - znaki z terminala (sygnal startu "B", wpisywanie wartosci)
      czesc 6 - konfiguracja rejestratora (pkt 3.3.1)
      czesc 7 - przetwornik ac i rejestracja napiecia (pkt 3.3.2 i 3.3.3)
      czesc 8 - main: przygotowanie plytki i petla glowna

    oznaczenia w komentarzach:
      [szablon]   - wziete z pliku MMI_p1.c prowadzacego bez zmian
      [zmienione] - z szablonu, ale zmienione (obok jest napisane dlaczego)
      [nowe]      - dopisane przez nas do zadania
      [wyklad]    - zrobione tak, jak pokazano na wykladzie
      [zad. 1]    - wziete z naszego zadania projektowego nr 1
*/


/* ====================================================================
   czesc 1 - ustawienia, tablice i zmienne
   ==================================================================== */

#define F_CPU 16000000UL      // [szablon] kwarc 16 mhz = 16 milionow taktow zegara na sekunde
#include <avr/io.h>           // [szablon] nazwy rejestrow mikrokontrolera (PORTB, DDRB, UDR, ADMUX ...)
#include <util/delay.h>       // [szablon] funkcja _delay_ms() - czekanie podana liczbe milisekund
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] funkcja sprintf() - zamiana liczby na tekst
#include <avr/interrupt.h>    // [zad. 1] przerwania: ISR(), sei(), cli() - [wyklad] przerwania

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon] wzor na predkosc uart

char tekst[70];      // [zmienione] w szablonie bylo: char min_liczba [2];
                     // u nas bufor na napisy do terminala - 70 znakow, bo najdluzszy
                     // napis (linia z wynikiem pomiaru) ma ok. 60 znakow
                     // (zmiennej "int minuty" z szablonu w zadaniu 2 nie potrzebujemy)

/* [szablon]
Uklad segmentow w wyswietlaczu
	a
f		b
	g
e		c
	d
		dp
Kolejnosc bitow dpabcdefg
*/

char array[]={0b00000000}; // [szablon] wszystkie segmenty swieca (segment swieci, gdy jego bit = 0)

char Carray[]={0b01111111,0b10111110,0b11011100,0b11101000}; // [szablon] sterowanie uzywanym segmentem
                     // wyswietlacza led - tej tablicy nie uzywamy, bo na naszej plytce (rysunek 1
                     // w instrukcji) cyfry 1..4 sa podlaczone do pb2..pb5

// [zad. 1] wzory cyfr 0..9 dla wyswietlacza (te same co w zadaniu 1)
// kolejnosc bitow: dp a b c d e f g (tak jak w szablonie)
// segment swieci, gdy jego bit = 0, i jest zgaszony, gdy bit = 1
// przyklad: cyfra 1 to segmenty b i c -> bity b i c = 0, reszta = 1 -> 0b11001111
unsigned char cyfry[10] = {
    0b10000001,   // 0  (swieca: a b c d e f)
    0b11001111,   // 1  (swieca: b c)
    0b10010010,   // 2  (swieca: a b d e g)
    0b10000110,   // 3  (swieca: a b c d g)
    0b11001100,   // 4  (swieca: b c f g)
    0b10100100,   // 5  (swieca: a c d f g)
    0b10100000,   // 6  (swieca: a c d e f g)
    0b10001111,   // 7  (swieca: a b c)
    0b10000000,   // 8  (swieca wszystkie a..g)
    0b10000100    // 9  (swieca: a b c d f g)
};

// [nowe] znaki specjalne dla wyswietlacza
// segment "g" to ostatni bit, wiec tylko on = 0 -> 0b11111110
#define ZNAK_G      0b11111110   // swieci tylko segment srodkowy "g" (kreska -)
#define ZNAK_PUSTY  0b11111111   // nic nie swieci (wszystkie bity = 1)

// [zad. 1] zmienne, ktorych uzywa przerwanie (czesc 3).
// slowo "volatile" mowi kompilatorowi: ta zmienna moze sie zmienic "sama"
// (w przerwaniu), wiec za kazdym razem czytaj ja z pamieci
volatile unsigned char wyswietlacz[4];   // co ma swiecic na cyfrach 1, 2, 3, 4
volatile unsigned char nr_cyfry = 0;     // ktora cyfra swieci teraz: 0 = cyfra 1, ... 3 = cyfra 4
volatile unsigned long czas_ms = 0;      // [nowe] licznik milisekund - przerwanie dodaje 1 co 1 ms
                                         // (unsigned long = 32 bity, wystarczy na ok. 49 dni)

// [nowe] stan pracy rejestratora
// 0 = oczekiwanie na sygnal startu (pkt 3.1), 1 = konfiguracja (pkt 3.3.1),
// 2 = pomiary (pkt 3.3.2)
int stan = 0;

// [nowe] ustawienia rejestratora - wpisywane z terminala w czasie konfiguracji
int powtorzenia = 3;               // liczba powtorzen serii pomiarow (3..11)
unsigned char kanaly[9];           // seria kanalow, np. 1, 3, 1, 3, 0, 7 (najwyzej 9 kanalow)
int ile_kanalow = 0;               // ile kanalow jest w serii (1..9)
unsigned int odstep_ms = 2000;     // czas miedzy pomiarami w milisekundach (2000..4000 co 250)

// [nowe] numery pokazywane na wyswietlaczu
int parametr = 0;                  // ktory parametr teraz ustawiamy (1..3) - w czasie konfiguracji
int seria = 0;                     // nr powtorzenia serii (1..11) - w czasie pomiarow
int pomiar_w_serii = 0;            // nr pomiaru w serii (1..9) - w czasie pomiarow

// [nowe] tekst wpisany w terminalu - jedna linia, np. "1, 3, 1, 3, 0, 7"
#define DL_LINII 41                // najwyzej 40 znakow + znak 0 na koncu napisu
char linia[DL_LINII];

// [nowe] chwila odczytu rejestru przetwornika ac (ms od startu pomiarow) - wpisuje ja
// funkcja Pomiar_ADC (czesc 7), a funkcja Rejestracja wysyla ja do terminala
unsigned long czas_pomiaru = 0;


/* ====================================================================
   czesc 2 - funkcje z szablonu prowadzacego
   ==================================================================== */

// [szablon] konfiguracja uart (polaczenie z terminalem przez rs 232)
// rxen = wlaczenie odbioru, txen = wlaczenie nadawania, ucsz0 + ucsz1 = 8 bitow danych,
// UBRRL i UBRRH = predkosc transmisji liczona wzorem BAUD_PRESCALE (dla 9600 wychodzi 103)
void UART_init(long USART_BAUDRATE)
{
	UCSRB |= (1 << RXEN) | (1 << TXEN);/* Turn on transmission and reception */
	UCSRC |= (1 << URSEL) | (1 << UCSZ0) | (1 << UCSZ1);/* Use 8-bit character sizes */
	UBRRL = BAUD_PRESCALE;		/* Load lower 8-bits of the baud rate value */
	UBRRH = (BAUD_PRESCALE >> 8);	/* Load upper 8-bits*/
}

// [szablon] wyslanie jednego znaku do terminala
// najpierw czekamy, az uart skonczy wysylac poprzedni znak (flaga udre = bufor pusty),
// potem wpisujemy nowy znak do rejestru UDR - uart sam go wysle
void UART_TxChar(char ch)
{
	while (! (UCSRA & (1<<UDRE)));	/* Wait for empty transmit buffer*/
	UDR = ch ;
}

// [szablon] wyslanie napisu: wysylamy znak po znaku, az do znaku 0 (koniec napisu)
void UART_SendString(char *str)
{
	unsigned char j=0;

	while (str[j]!=0)		/* Send string till null */
	{
		UART_TxChar(str[j]);
		j++;
	}
}

// [szablon] funkcji Is_Button_Pressed z szablonu tu nie ma - w zadaniu 2
// rejestrator jest sterowany tylko z terminala, przyciski nie sa uzywane


/* ====================================================================
   czesc 3 - timer1 i przerwanie co 1 ms
   ==================================================================== */

// [zad. 1] ustawienie timera1, zeby co 1 ms zglaszal przerwanie
// timer1 to licznik wbudowany w mikrokontroler - sam liczy impulsy zegara,
// nawet gdy program robi cos innego.
// zegar 16 mhz jest za szybki, wiec dzielimy go przez 64 (to jest preskaler):
//     16 000 000 / 64 = 250 000 impulsow na sekunde  ->  250 impulsow na 1 ms
// timer liczy od 0 w gore. gdy dojdzie do wartosci OCR1A = 249, minelo dokladnie
// 250 impulsow (0, 1, 2 ... 249), czyli 1 ms. wtedy timer sam wraca do 0 (tryb ctc)
// i zglasza przerwanie TIMER1_COMPA
// [wyklad] "lista przerwan mikrokontrolera atmega32": wektor nr 8, TIMER1 COMPA
// ten sam timer odmierza tez czas pomiarow (licznik czas_ms)
void Timer_init(void)
{
    TCCR1A = 0;                                          // zwykla praca timera (bez pwm)
    OCR1A = 249;                                         // timer liczy od 0 do 249 = 1 ms
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);   // wgm12 = tryb ctc (po 249 wraca do 0)
                                                         // cs11 + cs10 = preskaler 64
                                                         // od tej chwili timer liczy
    TIMSK = (1 << OCIE1A);                               // pozwalamy na przerwanie TIMER1_COMPA
}

// [zad. 1] przerwanie od timera1 - ta funkcja wykonuje sie sama, co 1 ms
// [wyklad] przerwania: funkcja ISR(nazwa_vect) { ... } - tak samo jak ISR(INT0_vect) na wykladzie
// 1) multipleksowanie wyswietlacza - [wyklad] "wyswietlacz led - tryb multipleksowania":
//    segmenty wszystkich cyfr sa polaczone razem, wiec zapalamy zawsze tylko jedna cyfre,
//    a co 1 ms przechodzimy do nastepnej. wszystkie 4 cyfry sa odswiezane co 4 ms,
//    czyli 250 razy na sekunde (na wykladzie: wystarczy minimum 25 razy na sekunde),
//    dlatego oko widzi wszystkie cyfry naraz
// 2) [nowe] licznik czasu: co 1 ms dodajemy 1 do czas_ms - z niego program wie,
//    kiedy zrobic kolejny pomiar i ile czasu minelo od startu pomiarow
ISR(TIMER1_COMPA_vect)
{
    PORTB = PORTB | 0b00111100;           // gasimy wszystkie 4 cyfry (pb2..pb5 = 1, cyfra swieci przy 0)
    PORTC = wyswietlacz[nr_cyfry];        // na port c wystawiamy segmenty tej cyfry

    if (nr_cyfry == 0) PORTB = PORTB & 0b11111011;   // zapalamy cyfre 1 (pb2 = 0)
    if (nr_cyfry == 1) PORTB = PORTB & 0b11110111;   // zapalamy cyfre 2 (pb3 = 0)
    if (nr_cyfry == 2) PORTB = PORTB & 0b11101111;   // zapalamy cyfre 3 (pb4 = 0)
    if (nr_cyfry == 3) PORTB = PORTB & 0b11011111;   // zapalamy cyfre 4 (pb5 = 0)

    nr_cyfry = nr_cyfry + 1;              // za 1 ms zapalimy nastepna cyfre
    if (nr_cyfry == 4)                    // po cyfrze 4 ...
    {
        nr_cyfry = 0;                     // ... wracamy do cyfry 1
    }

    czas_ms = czas_ms + 1;                // [nowe] minela kolejna 1 ms
}


/* ====================================================================
   czesc 4 - wyswietlacz i komunikaty w terminalu
   ==================================================================== */

// [nowe] ustala, co ma byc na wyswietlaczu
// samo zapalanie cyfr robi przerwanie - tutaj tylko wpisujemy wzory do tablicy wyswietlacz[]
void Pokaz_Wyswietlacz(void)
{
    if (stan == 0)                        // oczekiwanie na B (pkt 3.1 i 3.3.3):
    {
        wyswietlacz[0] = ZNAK_G;          // cyfra 1: -
        wyswietlacz[1] = ZNAK_G;          // cyfra 2: -
        wyswietlacz[2] = ZNAK_G;          // cyfra 3: -
        wyswietlacz[3] = ZNAK_G;          // cyfra 4: -
    }
    if (stan == 1)                        // konfiguracja (pkt 3.3.1):
    {
        wyswietlacz[0] = ZNAK_PUSTY;      // cyfry 1..3: nic nie swieci
        wyswietlacz[1] = ZNAK_PUSTY;
        wyswietlacz[2] = ZNAK_PUSTY;
        wyswietlacz[3] = cyfry[parametr]; // cyfra 4: numer ustawianego parametru (1, 2 albo 3)
    }
    if (stan == 2)                        // pomiary (pkt 3.3.2), np. 0 2 - 5:
    {
        wyswietlacz[0] = cyfry[seria / 10];      // cyfra 1: dziesiatki nr serii (np. 11 / 10 = 1)
        wyswietlacz[1] = cyfry[seria % 10];      // cyfra 2: jednosci nr serii   (np. 11 % 10 = 1)
        wyswietlacz[2] = ZNAK_G;                 // cyfra 3: segment "g" (niewykorzystana cyfra)
        wyswietlacz[3] = cyfry[pomiar_w_serii];  // cyfra 4: nr pomiaru w serii (1..9)
    }
}

// [zad. 1] przejscie do nowej linii w terminalu
// to dokladnie te dwie instrukcje z szablonu: UART_TxChar(10);UART_TxChar(13);
// (znak 10 = nowa linia, znak 13 = powrot na poczatek linii)
void Nowa_Linia(void)
{
    UART_TxChar(10);
    UART_TxChar(13);
}

// [nowe] komunikat o trybie oczekiwania - po starcie programu i po kazdej rejestracji
void Komunikat_Oczekiwania(void)
{
    UART_SendString("tryb oczekiwania - wyslij duza litere B, aby uruchomic rejestrator");
    Nowa_Linia();
}


/* ====================================================================
   czesc 5 - znaki z terminala
   ==================================================================== */

// [nowe] obsluga znakow z terminala w trybie oczekiwania (pkt 3.1 i 3.2 instrukcji)
// UCSRA & (1 << RXC) - flaga "przyszedl nowy znak" (rxc = receive complete, odbior zakonczony)
// znak w jezyku c zapisujemy w apostrofach: 'B' to duza litera b (kod ascii 66),
// a 'b' to mala litera b (kod ascii 98) - dla mikrokontrolera to dwa rozne znaki,
// dlatego porownanie znak == 'B' sprawdza tez wielkosc litery (pkt 3.2)
void Obsluga_Terminala(void)
{
    char znak;

    if (UCSRA & (1 << RXC))               // czy przyszedl nowy znak z terminala?
    {
        znak = UDR;                       // tak - odczytujemy go z rejestru UDR

        if (stan == 0)                    // jestesmy w trybie oczekiwania
        {
            if (znak == 'B')              // duze B = sygnal startu (pkt 3.2)
            {
                UART_SendString("odebrano B - start rejestratora");
                Nowa_Linia();
                stan = 1;                 // przechodzimy do konfiguracji (pkt 3.3.1) - petla glowna
            }                             // wywola teraz funkcje Konfiguracja()
            else if (znak == 'b')         // male b - to NIE jest sygnal startu
            {
                UART_SendString("odebrano male b - start tylko duza litera B");
                Nowa_Linia();
            }
            else if (znak == 13 || znak == 10)   // enter z terminala (znaki 13 i 10) - pomijamy
            {
            }
            else                          // kazdy inny znak
            {
                UART_SendString("nieznany znak - wyslij duza litere B");
                Nowa_Linia();
            }
        }
    }
}

// [nowe] wyrzucenie znakow, ktore przyszly z terminala wtedy, gdy na nie nie czekamy
// (np. w czasie pomiarow) - zeby po pomiarach stary znak nie uruchomil rejestratora
void Wyczysc_Odbior(void)
{
    while (UCSRA & (1 << RXC))            // dopoki w uart czeka jakis znak ...
    {
        linia[0] = UDR;                   // ... odczytujemy go (i nigdzie nie uzywamy)
    }
    linia[0] = 0;
}

// [nowe] odbior jednej linii tekstu z terminala, np. "1, 3, 1, 3, 0, 7"
// znaki zbieramy w tablicy linia[] az do entera (znak 13 albo 10):
// - kazdy odebrany znak odsylamy do terminala (echo), zeby bylo widac, co wpisano
// - backspace (znak 8 albo 127) kasuje ostatni wpisany znak
// - gdy terminal nie wysyla entera, linia konczy sie po 3 s bez nowego znaku
// w czasie czekania wyswietlacz dalej swieci, bo multipleksowanie robi przerwanie
void Czytaj_Linie(void)
{
    unsigned char dlugosc = 0;            // ile znakow jest juz w linii
    unsigned int cisza = 0;               // ile ms minelo od ostatniego znaku
    char znak;

    while (1)
    {
        if (UCSRA & (1 << RXC))           // przyszedl znak
        {
            znak = UDR;
            cisza = 0;

            if (znak == 13 || znak == 10)             // enter
            {
                if (dlugosc > 0)                      // linia nie jest pusta -
                {
                    break;                            // koniec wpisywania
                }                                     // (pusty enter albo znak 10 po 13 pomijamy)
            }
            else if (znak == 8 || znak == 127)        // backspace
            {
                if (dlugosc > 0)
                {
                    dlugosc = dlugosc - 1;            // kasujemy ostatni znak w linii
                    UART_TxChar(8);                   // i w terminalu: cofniecie, spacja, cofniecie
                    UART_TxChar(' ');
                    UART_TxChar(8);
                }
            }
            else if (dlugosc < DL_LINII - 1)          // zwykly znak i jest jeszcze miejsce
            {
                linia[dlugosc] = znak;                // dopisujemy znak do linii
                dlugosc = dlugosc + 1;
                UART_TxChar(znak);                    // echo - wpisany znak widac w terminalu
            }
        }
        else                              // nic nie przyszlo
        {
            _delay_ms(1);
            cisza = cisza + 1;
            if (dlugosc > 0 && cisza >= 3000)         // 3 s bez znaku, a cos juz wpisano -
            {
                break;                                // koniec linii (terminal bez entera)
            }
        }
    }

    linia[dlugosc] = 0;                   // znak 0 = koniec napisu
    Nowa_Linia();
}

// [nowe] zamiana tekstu z linii na liczbe calkowita, np. "11" -> 11
// spacje przed liczba i za nia sa pomijane
// zwraca -1, gdy w linii nie ma cyfr albo sa tez inne znaki (np. "abc", "3.5", "1 1")
// znak cyfry zamieniamy na liczbe odejmujac '0' (kod ascii 48): '7' - '0' = 7
int Liczba_Z_Linii(void)
{
    unsigned char i = 0;
    int liczba = 0;
    unsigned char ile_cyfr = 0;

    while (linia[i] == ' ') i++;                    // pomijamy spacje na poczatku
    while (linia[i] >= '0' && linia[i] <= '9')      // dopoki sa cyfry ...
    {
        if (ile_cyfr < 4)                           // ... dopisujemy cyfre na koniec liczby
        {                                           // (wiecej niz 4 cyfry i tak jest poza zakresem)
            liczba = liczba * 10 + (linia[i] - '0');
        }
        ile_cyfr++;
        i++;
    }
    while (linia[i] == ' ') i++;                    // pomijamy spacje na koncu

    if (ile_cyfr == 0 || linia[i] != 0)             // nie bylo cyfr albo jest cos jeszcze
    {
        return -1;
    }
    if (ile_cyfr > 4)                               // bardzo dluga liczba
    {
        return 10000;                               // - na pewno poza zakresem
    }
    return liczba;
}

// [nowe] komunikat o zlej wartosci: powtarzamy wpisany tekst i piszemy, co jest dozwolone
void Zla_Wartosc(char *podpowiedz)
{
    UART_SendString("      blad: \"");
    UART_SendString(linia);
    UART_SendString("\" - ");
    UART_SendString(podpowiedz);
    Nowa_Linia();
}


/* ====================================================================
   czesc 6 - konfiguracja rejestratora (pkt 3.3.1)
   ==================================================================== */

// [nowe] parametr 1: liczba powtorzen serii pomiarow (3..11)
// petla while(1) powtarza pytanie "do skutku" - wychodzimy z niej dopiero przez return,
// gdy wpisana wartosc jest dobra
void Ustaw_Powtorzenia(void)
{
    int liczba;

    parametr = 1;                         // na wyswietlaczu cyfra 1
    Pokaz_Wyswietlacz();

    while (1)
    {
        UART_SendString("[1/3] liczba powtorzen serii pomiarow (3-11): ");
        Czytaj_Linie();
        liczba = Liczba_Z_Linii();        // dla zlego tekstu liczba = -1
        if (liczba >= 3 && liczba <= 11)
        {
            powtorzenia = liczba;         // dobra wartosc - zapamietujemy
            return;
        }
        Zla_Wartosc("wpisz liczbe calkowita od 3 do 11");
    }
}

// [nowe] sprawdzenie serii kanalow z linii, np. "1, 3, 1, 3, 0, 7"
// kanaly oddzielamy przecinkiem albo spacja, kazdy kanal to jedna cyfra: 0, 1, 3 albo 7
// (kanaly moga sie powtarzac, kolejnosc dowolna - pkt 3.3.1)
// wynik: 0 = dobrze (kanaly sa w tablicy kanaly[], ich liczba w ile_kanalow)
//        1 = niedozwolony znak, 2 = niedozwolony kanal,
//        3 = pusta seria,       4 = wiecej niz 9 kanalow
int Sprawdz_Kanaly(void)
{
    unsigned char i = 0;
    int ile = 0;                          // ile kanalow znalezlismy
    char z;                               // aktualny znak
    char poprzedni = ' ';                 // poprzedni znak - do wykrycia liczb typu "13"

    while (linia[i] != 0)
    {
        z = linia[i];
        if (z >= '0' && z <= '9')         // cyfra = numer kanalu
        {
            if (poprzedni >= '0' && poprzedni <= '9')
            {
                return 2;                 // dwie cyfry obok siebie, np. "13" - nie ma takiego kanalu
            }
            if (z != '0' && z != '1' && z != '3' && z != '7')
            {
                return 2;                 // kanal spoza listy 0, 1, 3, 7
            }
            if (ile < 9)
            {
                kanaly[ile] = z - '0';    // zapisujemy numer kanalu (znak '3' -> liczba 3)
            }
            ile++;
        }
        else if (z != ' ' && z != ',')    // inny znak niz cyfra, spacja albo przecinek
        {
            return 1;
        }
        poprzedni = z;
        i++;
    }

    if (ile == 0) return 3;               // nie bylo zadnego kanalu
    if (ile > 9)  return 4;               // za dluga seria
    ile_kanalow = ile;
    return 0;
}

// [nowe] parametr 2: seria kanalow
void Ustaw_Kanaly(void)
{
    int wynik;

    parametr = 2;                         // na wyswietlaczu cyfra 2
    Pokaz_Wyswietlacz();

    while (1)                             // "do skutku"
    {
        UART_SendString("[2/3] seria kanalow 0, 1, 3, 7 - najwyzej 9 (np. 1, 3, 1, 3, 0, 7): ");
        Czytaj_Linie();
        wynik = Sprawdz_Kanaly();
        if (wynik == 0)
        {
            return;                       // dobra seria
        }
        if (wynik == 1) Zla_Wartosc("niedozwolony znak, kanaly oddzielaj przecinkiem albo spacja");
        if (wynik == 2) Zla_Wartosc("dozwolone sa tylko kanaly 0, 1, 3 i 7");
        if (wynik == 3) Zla_Wartosc("pusta seria, wpisz co najmniej 1 kanal");
        if (wynik == 4) Zla_Wartosc("za dluga seria, najwyzej 9 kanalow");
    }
}

// [nowe] zamiana czasu z linii na milisekundy, np. "2.25" -> 2250, "3" -> 3000, "2,5" -> 2500
// bez liczb rzeczywistych: osobno liczymy sekundy (przed kropka) i czesc po kropce
// (zamiast kropki moze byc przecinek, na koncu mozna dopisac "s", np. "2.25 s")
// czesc po kropce zamieniamy na milisekundy: 1 cyfra * 100, 2 cyfry * 10, 3 cyfry * 1
// zwraca -1, gdy tekst nie jest poprawnym czasem
long Czas_Z_Linii(void)
{
    unsigned char i = 0;
    long sekundy = 0;                     // czesc przed kropka
    long ulamek = 0;                      // czesc po kropce
    unsigned char cyfry_sekund = 0;
    unsigned char cyfry_ulamka = 0;

    while (linia[i] == ' ') i++;                    // spacje na poczatku
    while (linia[i] >= '0' && linia[i] <= '9')      // sekundy
    {
        if (cyfry_sekund < 3)
        {
            sekundy = sekundy * 10 + (linia[i] - '0');
        }
        cyfry_sekund++;
        i++;
    }
    if (linia[i] == '.' || linia[i] == ',')         // kropka albo przecinek
    {
        i++;
        while (linia[i] >= '0' && linia[i] <= '9')  // czesc po kropce
        {
            if (cyfry_ulamka < 3)
            {
                ulamek = ulamek * 10 + (linia[i] - '0');
            }
            else if (linia[i] != '0')               // 4. i dalsze cyfry moga byc tylko zerami
            {
                return -1;
            }
            cyfry_ulamka++;
            i++;
        }
    }
    while (linia[i] == ' ') i++;                    // spacje
    if (linia[i] == 's') i++;                       // mozna dopisac jednostke "s"
    while (linia[i] == ' ') i++;                    // spacje na koncu

    if (linia[i] != 0 || (cyfry_sekund == 0 && cyfry_ulamka == 0))
    {
        return -1;                                  // inne znaki albo brak cyfr
    }

    if (cyfry_ulamka == 1) ulamek = ulamek * 100;   // np. "2.5"  -> 5 * 100 = 500 ms
    if (cyfry_ulamka == 2) ulamek = ulamek * 10;    // np. "2.25" -> 25 * 10 = 250 ms
    return sekundy * 1000 + ulamek;                 // np. 2 * 1000 + 250 = 2250 ms
}

// [nowe] parametr 3: czas miedzy pomiarami (2..4 s co 0,25 s)
// warunek "co 0,25 s": czas w ms musi dzielic sie przez 250 bez reszty (% to reszta z dzielenia)
void Ustaw_Odstep(void)
{
    long czas;

    parametr = 3;                         // na wyswietlaczu cyfra 3
    Pokaz_Wyswietlacz();

    while (1)                             // "do skutku"
    {
        UART_SendString("[3/3] czas miedzy pomiarami w sekundach (2-4 co 0.25, np. 2.25): ");
        Czytaj_Linie();
        czas = Czas_Z_Linii();            // dla zlego tekstu czas = -1
        if (czas >= 2000 && czas <= 4000 && czas % 250 == 0)
        {
            odstep_ms = czas;             // dobra wartosc
            return;
        }
        Zla_Wartosc("wpisz czas od 2 do 4 s co 0,25 s (np. 2, 2.25, 3.5)");
    }
}

// [nowe] podsumowanie konfiguracji w zwartej formie - jedna linia w terminalu, np.:
// ustawienia: powtorzenia 3 | kanaly 1,3,1,3,0,7 | odstep 2.25 s | liczba pomiarow 18
void Pokaz_Ustawienia(void)
{
    int i;

    sprintf(tekst, "ustawienia: powtorzenia %d | kanaly ", powtorzenia);
    UART_SendString(tekst);
    for (i = 0; i < ile_kanalow; i++)
    {
        if (i > 0)
        {
            UART_TxChar(',');             // przecinek miedzy kanalami
        }
        UART_TxChar('0' + kanaly[i]);     // liczba 3 -> znak '3'
    }
    sprintf(tekst, " | odstep %u.%02u s | liczba pomiarow %d",
            odstep_ms / 1000, (odstep_ms % 1000) / 10, powtorzenia * ile_kanalow);
    UART_SendString(tekst);
    Nowa_Linia();
}

// [nowe] cala konfiguracja: trzy parametry po kolei, potem podsumowanie (pkt 3.3.1)
void Konfiguracja(void)
{
    UART_SendString("konfiguracja rejestratora - kazda wartosc zatwierdz klawiszem enter");
    Nowa_Linia();
    Ustaw_Powtorzenia();                  // parametr 1
    Ustaw_Kanaly();                       // parametr 2
    Ustaw_Odstep();                       // parametr 3
    Pokaz_Ustawienia();                   // ustawienia w jednej linii
}


/* ====================================================================
   czesc 7 - przetwornik ac i rejestracja napiecia (pkt 3.3.2 i 3.3.3)
   ==================================================================== */

// [nowe] ustawienie przetwornika ac (analogowo-cyfrowego)
// ADMUX: bity refs1 = 0 i refs0 = 1 -> napiecie odniesienia z wyprowadzenia avcc
//        (wymaganie instrukcji). na plytce aref jest polaczone z avcc (rysunek 1),
//        wiec oba maja te same 5 v i wybranie avcc niczego nie zwiera
// ADCSRA: aden = wlaczenie przetwornika,
//         adps2 + adps1 + adps0 = preskaler 128: 16 mhz / 128 = 125 khz
//         (przetwornik ma dzialac z zegarem 50..200 khz, zeby dac pelne 10 bitow)
void ADC_init(void)
{
    ADMUX  = (1 << REFS0);
    ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
}

// [nowe] jeden pomiar na wybranym kanale (0..7)
// zwraca wynik 0..1023, a do czas_pomiaru wpisuje chwile odczytu rejestru przetwornika
// - numer kanalu wpisujemy na najmlodsze bity ADMUX (mux), refs0 zostaje = 1 (avcc)
// - bit adsc = 1 startuje przetwarzanie, przetwornik sam ustawia adsc = 0, gdy skonczy
//   (jedno przetwarzanie trwa 13 taktow zegara przetwornika, ok. 0,1 ms)
// - wynik jest w rejestrze ADCW (ADCL + ADCH). na czas odczytu wylaczamy przerwania,
//   zeby czas_ms i wynik byly z tej samej chwili
unsigned int Pomiar_ADC(unsigned char kanal)
{
    unsigned int wynik;

    ADMUX = (1 << REFS0) | kanal;         // avcc + numer kanalu
    ADCSRA = ADCSRA | (1 << ADSC);        // start przetwarzania
    while (ADCSRA & (1 << ADSC))          // czekamy, az przetwornik skonczy
    {
    }

    cli();
    czas_pomiaru = czas_ms;               // chwila odczytu rejestru (ms od startu pomiarow)
    wynik = ADCW;                         // odczyt rejestru przetwornika
    sei();

    return wynik;
}

// [nowe] rejestracja: wszystkie pomiary wedlug ustawien (pkt 3.3.2), potem koniec (pkt 3.3.3)
// pierwszy pomiar od razu po konfiguracji (t = 0), kolejne co odstep_ms.
// chwile pomiarow liczymy od startu (0, odstep, 2 * odstep ...), a nie od konca
// poprzedniego pomiaru - dzieki temu wysylanie tekstu do terminala nie opoznia pomiarow
// napiecie w miliwoltach (bez liczb rzeczywistych):
//     U [mV] = wynik * 5000 / 1024      (5000 mv = napiecie odniesienia avcc, 1024 = 2^10)
// np. wynik 506 -> 506 * 5000 / 1024 = 2470 mV -> wypisujemy "2.470"
// (najpierw mnozymy, potem dzielimy - na liczbach 32-bitowych, bo 1023 * 5000 nie miesci
//  sie w 16 bitach)
void Rejestracja(void)
{
    int nr = 0;                           // liczba porzadkowa pomiaru (1, 2, 3 ...)
    int i;                                // ktory kanal serii mierzymy
    unsigned long nastepny = 0;           // chwila nastepnego pomiaru (ms od startu)
    unsigned long teraz;                  // aktualny czas (ms od startu)
    unsigned int wynik;                   // wynik przetwornika 0..1023
    unsigned int napiecie;                // napiecie w miliwoltach

    stan = 2;
    UART_SendString("start rejestracji - czas t liczony od tej chwili");
    Nowa_Linia();

    // start pomiaru czasu: zerujemy licznik milisekund i sam timer1 (TCNT1), zeby pierwsza
    // milisekunda liczyla sie dokladnie od tej chwili. TIFR = (1 << OCF1A) kasuje przerwanie
    // od timera, ktore moglo juz czekac na obsluge (flage kasuje sie wpisujac 1)
    cli();
    TCNT1 = 0;
    TIFR = (1 << OCF1A);
    czas_ms = 0;
    sei();

    for (seria = 1; seria <= powtorzenia; seria++)          // kolejne powtorzenia serii
    {
        for (i = 0; i < ile_kanalow; i++)                    // kolejne kanaly w serii
        {
            do                            // czekamy na chwile tego pomiaru
            {
                cli();                    // czas_ms ma 4 bajty - czytamy go przy wylaczonych
                teraz = czas_ms;          // przerwaniach, zeby przerwanie nie zmienilo go
                sei();                    // w polowie odczytu
                Wyczysc_Odbior();         // znaki z terminala w czasie pomiarow pomijamy
            }
            while (teraz < nastepny);

            pomiar_w_serii = i + 1;       // wyswietlacz: nr serii i nr pomiaru w serii
            Pokaz_Wyswietlacz();

            wynik = Pomiar_ADC(kanaly[i]);                   // pomiar (+ chwila odczytu)
            napiecie = (unsigned long)wynik * 5000 / 1024;   // wynik -> miliwolty
            nr = nr + 1;

            // np. "nr  5 | seria  2 | kanal 1 | U = 2.470 V | t = 9.000 s"
            // %03u = liczba na 3 miejscach z zerami z przodu, np. 45 -> "045" (4045 mV -> "4.045")
            sprintf(tekst, "nr %2d | seria %2d | kanal %d | U = %u.%03u V | t = %lu.%03lu s",
                    nr, seria, kanaly[i], napiecie / 1000, napiecie % 1000,
                    czas_pomiaru / 1000, czas_pomiaru % 1000);
            UART_SendString(tekst);
            Nowa_Linia();

            nastepny = nastepny + odstep_ms;   // chwila kolejnego pomiaru
        }
    }

    // pkt 3.3.3 - koniec rejestracji: komunikat, "- - - -" i znowu oczekiwanie na B
    sprintf(tekst, "koniec rejestracji (liczba pomiarow: %d)", nr);
    UART_SendString(tekst);
    Nowa_Linia();
    UART_SendString("ponowne przejscie w tryb oczekiwania na kolejne uruchomienie rejestracji");
    Nowa_Linia();

    stan = 0;
    Pokaz_Wyswietlacz();                  // na wszystkich cyfrach segment "g"
    Wyczysc_Odbior();
    Komunikat_Oczekiwania();
}


/* ====================================================================
   czesc 8 - main: przygotowanie plytki i petla glowna
   ==================================================================== */

int main()
{
    // ----- 1. przygotowanie mikrokontrolera -----

    // [zad. 1] program wgrywamy przez and-load (bootloader). po bootloaderze ustawiamy
    // wektory przerwan na poczatek pamieci programu - inaczej przerwanie od timera
    // moglo by nie dzialac (najpierw bit ivce, zaraz potem 0 - tak wymaga atmega32)
    GICR = (1 << IVCE);
    GICR = 0;

    // [zad. 1] wylaczamy jtag - jtag zajmuje piny pc2..pc5, a tam sa segmenty e, d, c, b.
    // bit jtd trzeba wpisac 2 razy pod rzad (tak jest w dokumentacji atmega32)
    MCUCSR = MCUCSR | (1 << JTD);
    MCUCSR = MCUCSR | (1 << JTD);

    // ----- 2. porty - [wyklad] DDR = kierunek (1 = wyjscie), PORT = stan linii -----
    DDRC  = 0b11111111;		// [szablon] konfiguracja linii portu c jako wyjscia (segmenty a..g, dp)
    PORTC = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v (1 = segment zgaszony)

    DDRD  = 0b10000000;		// [zmienione] w szablonie bylo 0b11000001. wyjsciem jest tylko pd7 (led3).
                            // pd6 to przycisk s5, wiec musi byc wejsciem - jako wyjscie przy
                            // wcisnieciu s5 bylo by zwarcie do masy. pd0 (rxd) obsluguje sam uart
    PORTD = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v, wylaczenie swiecenia led3

    DDRB  = 0b11111101;  	// [szablon] pb2..pb7 wyjscia (cyfry 1..4, led1, led2), pb1 wejscie
    PORTB = 0b11111111;     // [szablon] podciagniecie linii portu do 5v (wszystko zgaszone)

    // [nowe] portu a nie ruszamy: po resecie wszystkie jego linie sa wejsciami bez podciagania.
    // tak ma zostac, bo port a to wejscia przetwornika ac (kanaly 0..7), do ktorych sa
    // podlaczone potencjometry pot1 i pot2, vcc i masa - podciaganie zaklocalo by pomiar

    // ----- 3. terminal i przetwornik ac -----
    UART_init(9600); 		// [szablon] konfiguracja szybkosci transmisji danych
    UCSRB = UCSRB & ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [zad. 1] wylaczamy przerwania
                            // od uart (gdyby zostawil je bootloader) - znaki z terminala
                            // sprawdzamy sami (funkcje Obsluga_Terminala i Czytaj_Linie)
    ADC_init();             // [nowe] przetwornik ac z napieciem odniesienia avcc (czesc 7)

    // ----- 4. [szablon] kontrolne zaswiecenie wszystkich diod -----
    _delay_ms(1000);
    PORTB = 0b10111111; 	// [szablon] zaswiecenie led1
    _delay_ms(1000);
    PORTB = 0b00111111; 	// [szablon] zaswiecenie led1 i led2
    _delay_ms(1000);

    PORTC = array[0];		// [szablon] zaswiecenie wszystkich diod w segmencie wyswietlacza
    PORTB = 0b00000011;		// [szablon] wszystkie cyfry wlaczone (pb2..pb5 = 0)

    _delay_ms(1000);
    PORTD = 0b01111111; 	// [szablon] zaswiecenie led3
    _delay_ms(1000);

    PORTB = 0b11111111;     // [zad. 1] po tescie gasimy wszystko
    PORTC = 0b11111111;
    PORTD = 0b11111111;

    // ----- 5. napis startowy w terminalu -----
    // [zmienione] w szablonie byl napis z liczba minut - u nas powitanie rejestratora
    UART_SendString("rejestrator napiecia - zadanie projektowe nr 2");
    Nowa_Linia();
    Komunikat_Oczekiwania();             // pkt 3.1: czekamy na sygnal z pc

    // ----- 6. start timera i przerwan -----
    stan = 0;                            // stan: oczekiwanie (pkt 3.1)
    Pokaz_Wyswietlacz();                 // wpisujemy "- - - -", zanim wyswietlacz zacznie swiecic
    Timer_init();                        // timer1 zaczyna liczyc (czesc 3)
    sei();                               // [wyklad] sei() wlacza przerwania -
                                         // od teraz co 1 ms dziala ISR(TIMER1_COMPA_vect)

    // ----- 7. petla glowna - powtarza sie bez konca -----
    // [zmienione] w szablonie w petli byl test przyciskow (zapalanie diod),
    // u nas sa tu wlasciwe zadania programu - kazde w osobnej funkcji
    while(1)
    {
        Pokaz_Wyswietlacz();             // 1. wyswietlacz: wpisujemy, co ma swiecic (czesc 4)
        Obsluga_Terminala();             // 2. czekamy na "B" (czesc 5) - po B stan = 1

        if (stan == 1)                   // 3. odebrano B:
        {
            Konfiguracja();              //    konfiguracja z terminala (pkt 3.3.1, czesc 6)
            Rejestracja();               //    pomiary, koniec i powrot do oczekiwania
        }                                //    (pkt 3.3.2 i 3.3.3, czesc 7)
    }
}
