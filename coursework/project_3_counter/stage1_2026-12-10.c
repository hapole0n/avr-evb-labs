/*
    ====================================================================
    przetworniki inteligentne - zadanie projektowe nr 3
    "inteligentny uklad licznikowy"
    grupa izi ip 2.3, zespol nr 2: kropyva, lipsha, paukov
    ====================================================================

    etap 1: punkty 3.1, 3.2, 3.3, 3.4 i 3.7 instrukcji
    - po uruchomieniu program wysyla do terminala komunikat
      "Inteligentny uklad licznikowy, oczekuje na instrukcje."           (pkt 3.1)
    - w czasie konfiguracji led1 swieci ciaglym swiatlem,
      a led2 mruga z czestotliwoscia 1 hz                                (pkt 3.2)
    - na wszystkich znakach wyswietlacza swieci segment "g": - - - -     (pkt 3.3)
    - po blednej instrukcji program wysyla do terminala liste
      poprawnych instrukcji                                              (pkt 3.4)
      (poprawne sa tylko duze litery z listy - mala litera to bledna instrukcja)
    - wybor konfiguracji instrukcjami F, G, H, L, M, N, T, U, V - po wyborze
      na wyswietlaczu kod konfiguracji, np. C-01, L-30, O-16             (pkt 3.7)
    - instrukcje S (start pomiaru) i Z (zapis konfiguracji) sa juz rozpoznawane
      jako poprawne, ale beda dzialac dopiero w kolejnych etapach

    plan kolejnych etapow:
      etap 2 - zapis konfiguracji w pamieci nieulotnej (eeprom) instrukcja Z (pkt 3.5)
               i obsluga mikrowylacznikami uS1 - uS5 (pkt 3.6)
      etap 3 - pomiary licznikiem T1 po instrukcji S: czestotliwosc, liczenie zdarzen
               i okres (pkt 3.8), koniec pomiaru (pkt 3.9 - 3.12)

    timer1 w zadaniu 3: 16-bitowy licznik T1 bedzie licznikiem zdarzen, czestotliwosci
    i okresu (cel zadania). dlatego podstawe czasu 1 ms (multipleksowanie wyswietlacza,
    mruganie led2) daje tu 8-bitowy timer2 - w zadaniach 1 i 2 robil to timer1

    polaczenia (rysunek 1 w instrukcji):
      segmenty a..g, dp - pc6..pc0, pc7 (swieca przy 0)
      cyfry 1..4 - pb2..pb5 (cyfra swieci przy 0)
      led1 - pb6, led2 - pb7 (swieca przy 0)
      wejscie generatora (f/L/T we) - pb1 (T1, nozka 2) i pd6 (ICP1, nozka 20)

    terminal: 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu

    budowa programu (od gory do dolu, jak "uporzadkowana struktura kodu" z wykladu):
      czesc 1 - ustawienia, tablice i zmienne
      czesc 2 - funkcje z szablonu prowadzacego (uart) i wysylanie napisow z flash
      czesc 3 - timer2 i przerwanie co 1 ms (wyswietlacz, diody led1 i led2)
      czesc 4 - wyswietlacz i komunikaty w terminalu
      czesc 5 - instrukcje z terminala (pkt 3.4 i 3.7)
      czesc 6 - main: przygotowanie plytki i petla glowna

    oznaczenia w komentarzach:
      [szablon]   - wziete z pliku MMI_p1.c prowadzacego bez zmian
      [zmienione] - z szablonu, ale zmienione (obok jest napisane dlaczego)
      [nowe]      - dopisane przez nas do zadania
      [wyklad]    - zrobione tak, jak pokazano na wykladzie
      [zad. 1]    - wziete z naszego zadania projektowego nr 1
      [zad. 2]    - wziete z naszego zadania projektowego nr 2
*/


/* ====================================================================
   czesc 1 - ustawienia, tablice i zmienne
   ==================================================================== */

#define F_CPU 16000000UL      // [szablon] kwarc 16 mhz = 16 milionow taktow zegara na sekunde
#include <avr/io.h>           // [szablon] nazwy rejestrow mikrokontrolera (PORTB, DDRB, UDR, TCCR2 ...)
#include <util/delay.h>       // [szablon] funkcja _delay_ms() - czekanie podana liczbe milisekund
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] funkcja sprintf() - zamiana liczby na tekst
#include <avr/interrupt.h>    // [zad. 1] przerwania: ISR(), sei(), cli() - [wyklad] przerwania
#include <avr/pgmspace.h>     // [nowe] PROGMEM i pgm_read_byte() - napisy w pamieci programu (flash)

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon] wzor na predkosc uart

char tekst[80];      // [zmienione] w szablonie bylo: char min_liczba [2];
                     // u nas bufor na napisy do terminala - 80 znakow, bo najdluzszy
                     // napis (potwierdzenie konfiguracji) ma ok. 70 znakow
                     // (zmiennej "int minuty" z szablonu w zadaniu 3 nie potrzebujemy)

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

// [zad. 1] wzory cyfr 0..9 dla wyswietlacza (te same co w zadaniach 1 i 2)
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

// [zad. 2] znaki specjalne dla wyswietlacza
#define ZNAK_G      0b11111110   // swieci tylko segment srodkowy "g" (kreska -)
#define ZNAK_PUSTY  0b11111111   // nic nie swieci (wszystkie bity = 1)

// [nowe] litery do kodow konfiguracji z pkt 3.7 (C-01, L-10, O-16 ...)
#define ZNAK_C      0b10110001   // litera C - swieca: a d e f
#define ZNAK_L      0b11110001   // litera L - swieca: d e f
#define ZNAK_O      0b10000001   // litera O - swieca: a b c d e f
                                 // (na wyswietlaczu 7-segmentowym O wyglada tak samo jak cyfra 0)

// [nowe] tabela konfiguracji z instrukcji (pkt 3.4 i 3.7) - jeden wiersz = jedna konfiguracja
//   konf_znak   - litera wysylana z terminala
//   konf_rodzaj - rodzaj pomiaru: 1 = czestotliwosc, 2 = liczenie zdarzen, 3 = okres
//   konf_liczba - czas pomiaru w sekundach (rodzaj 1 i 2) albo zegar w mhz (rodzaj 3);
//                 ta sama liczba jest na dwoch ostatnich cyfrach wyswietlacza
//
//   znak:     F     G     H     L     M     N     T     U     V
//   kod:     C-01  C-02  C-05  L-10  L-30  L-60  O-16  O-08  O-01
#define ILE_KONFIGURACJI 9
char          konf_znak[ILE_KONFIGURACJI]   = {'F', 'G', 'H', 'L', 'M', 'N', 'T', 'U', 'V'};
unsigned char konf_rodzaj[ILE_KONFIGURACJI] = { 1,   1,   1,   2,   2,   2,   3,   3,   3 };
unsigned char konf_liczba[ILE_KONFIGURACJI] = { 1,   2,   5,  10,  30,  60,  16,   8,   1 };

int nr_konfiguracji = -1;            // [nowe] wybrana konfiguracja: wiersz tabeli 0..8,
                                     // -1 = jeszcze nic nie wybrano (wtedy na wyswietlaczu - - - -)

// [zad. 1] zmienne, ktorych uzywa przerwanie (czesc 3).
// slowo "volatile" mowi kompilatorowi: ta zmienna moze sie zmienic "sama"
// (w przerwaniu), wiec za kazdym razem czytaj ja z pamieci
volatile unsigned char wyswietlacz[4];   // co ma swiecic na cyfrach 1, 2, 3, 4
volatile unsigned char nr_cyfry = 0;     // ktora cyfra swieci teraz: 0 = cyfra 1, ... 3 = cyfra 4
volatile unsigned int licznik_led2 = 0;  // [nowe] ile ms minelo od ostatniej zmiany led2 (0..499)
volatile unsigned char led2_swieci = 0;  // [nowe] 1 = led2 teraz swieci, 0 = zgaszona

// [nowe] stan pracy ukladu licznikowego
// 0 = konfiguracja (oczekiwanie na instrukcje, pkt 3.2 i 3.3)
// stan "pomiar" (pkt 3.8) dojdzie w etapie 3
volatile unsigned char stan = 0;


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

// [nowe] wyslanie napisu zapisanego w pamieci programu (flash), czyli z PROGMEM.
// lista instrukcji z pkt 3.4 ma ok. 600 znakow - zwykly napis w programie zajmuje
// tez pamiec ram, a atmega32 ma tylko 2 kb ram. dlatego dluga liste trzymamy
// tylko we flash (32 kb) i czytamy z niej znak po znaku funkcja pgm_read_byte()
void UART_SendString_P(const char *str)
{
    char znak;

    znak = pgm_read_byte(str);            // pierwszy znak napisu z flash
    while (znak != 0)                     // az do znaku 0 (koniec napisu)
    {
        UART_TxChar(znak);
        str++;                            // nastepny znak
        znak = pgm_read_byte(str);
    }
}

// [szablon] funkcja Is_Button_Pressed z szablonu bedzie potrzebna w etapie 2
// (mikrowylaczniki uS1 - uS5, pkt 3.6) - w etapie 1 przyciskow nie uzywamy


/* ====================================================================
   czesc 3 - timer2 i przerwanie co 1 ms
   ==================================================================== */

// [zmienione] w zadaniach 1 i 2 przerwanie co 1 ms dawal timer1. w zadaniu 3 timer1
// (16-bitowy licznik T1) bedzie mierzyl czestotliwosc, zdarzenia i okres, wiec podstawe
// czasu 1 ms przenosimy na 8-bitowy timer2 - instrukcja: "czas pomiaru generowany
// np. drugim licznikiem". timer0 zostaje wolny.
// liczymy tak samo jak w zadaniu 1, tylko na rejestrach timera2:
//     16 000 000 / 64 (preskaler) = 250 000 impulsow na sekunde  ->  250 impulsow na 1 ms
// timer2 liczy od 0 do OCR2 = 249 (250 impulsow = 1 ms), potem sam wraca do 0 (tryb ctc)
// i zglasza przerwanie TIMER2_COMP. 249 miesci sie w 8 bitach (najwyzej 255)
// uwaga: timer2 ma inne bity preskalera niz timer1 - preskaler 64 to sam bit cs22
// [wyklad] "lista przerwan mikrokontrolera atmega32": wektor nr 5, TIMER2 COMP
void Timer_init(void)
{
    OCR2 = 249;                                          // timer2 liczy od 0 do 249 = 1 ms
    TCCR2 = (1 << WGM21) | (1 << CS22);                  // wgm21 = tryb ctc (po 249 wraca do 0)
                                                         // cs22 = preskaler 64 (dla timera2)
                                                         // od tej chwili timer2 liczy
    TIMSK = (1 << OCIE2);                                // pozwalamy na przerwanie TIMER2_COMP
}

// [zad. 1] przerwanie od timera2 - ta funkcja wykonuje sie sama, co 1 ms
// [wyklad] przerwania: funkcja ISR(nazwa_vect) { ... } - tak samo jak ISR(INT0_vect) na wykladzie
// 1) multipleksowanie wyswietlacza (jak w zadaniach 1 i 2) - [wyklad] "wyswietlacz led -
//    tryb multipleksowania": zawsze swieci jedna cyfra, co 1 ms nastepna, cale 4 cyfry
//    sa odswiezane co 4 ms = 250 razy na sekunde (na wykladzie: minimum 25 razy na sekunde)
// 2) [nowe] diody w czasie konfiguracji (pkt 3.2): led1 swieci ciagle, led2 mruga 1 hz,
//    czyli 500 ms swieci i 500 ms nie swieci (caly okres 1 s).
//    diody sa na tym samym porcie b co cyfry wyswietlacza, dlatego ustawiamy je tylko
//    tutaj w przerwaniu - wtedy program glowny i przerwanie nie zmieniaja portu b naraz
ISR(TIMER2_COMP_vect)
{
    // ----- 1) multipleksowanie wyswietlacza -----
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

    // ----- 2) diody led1 i led2 (pkt 3.2) -----
    licznik_led2 = licznik_led2 + 1;      // minela kolejna 1 ms
    if (licznik_led2 >= 500)              // minelo 500 ms (pol okresu 1 hz) -
    {
        licznik_led2 = 0;
        if (led2_swieci == 1)             // - zmieniamy stan led2 na przeciwny
        {
            led2_swieci = 0;
        }
        else
        {
            led2_swieci = 1;
        }
    }

    if (stan == 0)                        // konfiguracja:
    {
        PORTB = PORTB & 0b10111111;       // led1 swieci ciagle (pb6 = 0)
        if (led2_swieci == 1)
        {
            PORTB = PORTB & 0b01111111;   // led2 swieci (pb7 = 0)
        }
        else
        {
            PORTB = PORTB | 0b10000000;   // led2 zgaszona (pb7 = 1)
        }
    }
}


/* ====================================================================
   czesc 4 - wyswietlacz i komunikaty w terminalu
   ==================================================================== */

// [nowe] ustala, co ma byc na wyswietlaczu
// samo zapalanie cyfr robi przerwanie - tutaj tylko wpisujemy wzory do tablicy wyswietlacz[]
// - nic nie wybrano: na wszystkich cyfrach segment "g", czyli - - - -          (pkt 3.3)
// - wybrano konfiguracje: litera, kreska i dwie cyfry, np. C-01, L-30, O-16    (pkt 3.7)
void Pokaz_Wyswietlacz(void)
{
    unsigned char liczba;

    if (nr_konfiguracji < 0)              // jeszcze nie wybrano konfiguracji
    {
        wyswietlacz[0] = ZNAK_G;          // cyfra 1: -
        wyswietlacz[1] = ZNAK_G;          // cyfra 2: -
        wyswietlacz[2] = ZNAK_G;          // cyfra 3: -
        wyswietlacz[3] = ZNAK_G;          // cyfra 4: -
    }
    else
    {
        // cyfra 1: litera rodzaju pomiaru - C (czestotliwosc), L (zdarzenia), O (okres)
        if (konf_rodzaj[nr_konfiguracji] == 1) wyswietlacz[0] = ZNAK_C;
        if (konf_rodzaj[nr_konfiguracji] == 2) wyswietlacz[0] = ZNAK_L;
        if (konf_rodzaj[nr_konfiguracji] == 3) wyswietlacz[0] = ZNAK_O;

        wyswietlacz[1] = ZNAK_G;                       // cyfra 2: kreska -

        liczba = konf_liczba[nr_konfiguracji];         // np. 30 dla konfiguracji M
        wyswietlacz[2] = cyfry[liczba / 10];           // cyfra 3: dziesiatki (30 / 10 = 3)
        wyswietlacz[3] = cyfry[liczba % 10];           // cyfra 4: jednosci   (30 % 10 = 0)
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

// [nowe] komunikat po uruchomieniu programu (pkt 3.1)
// (w kodzie nie ma polskich liter - wymaganie prowadzacego - dlatego "uklad", "oczekuje")
void Komunikat_Startowy(void)
{
    UART_SendString("Inteligentny uklad licznikowy, oczekuje na instrukcje.");
    Nowa_Linia();
}

// [nowe] lista poprawnych instrukcji (pkt 3.4) - tekst z instrukcji, bez polskich liter.
// napis jest w pamieci programu (PROGMEM) - patrz funkcja UART_SendString_P w czesci 2.
// "\n\r" w napisie to te same dwa znaki co w funkcji Nowa_Linia (10 i 13)
const char LISTA_INSTRUKCJI[] PROGMEM =
    "Niepoprawna instrukcja, przekaz znak z podanej listy:\n\r"
    "\n\r"
    "S - start pomiaru,\n\r"
    "\n\r"
    "F - pomiar czestotliwosci, czas pomiaru 1s,\n\r"
    "G - pomiar czestotliwosci, czas pomiaru 2s,\n\r"
    "H - pomiar czestotliwosci, czas pomiaru 5s,\n\r"
    "\n\r"
    "L - liczenie zdarzen, czas pomiaru 10s,\n\r"
    "M - liczenie zdarzen, czas pomiaru 30s,\n\r"
    "N - liczenie zdarzen, czas pomiaru 60s,\n\r"
    "\n\r"
    "T - pomiar okresu, czestotliwosc sygnalu zegarowego 16 MHz,\n\r"
    "U - pomiar okresu, czestotliwosc sygnalu zegarowego 8 MHz,\n\r"
    "V - pomiar okresu, czestotliwosc sygnalu zegarowego 1 MHz,\n\r"
    "\n\r"
    "Z - zapis nowoustawionej konfiguracji w nieulotnej pamieci mikrokontrolera\n\r";

// [nowe] potwierdzenie wybranej konfiguracji w terminalu, np.
// "Ustawiono konfiguracje F (C-01): pomiar czestotliwosci, czas pomiaru 1s"
void Komunikat_Konfiguracji(void)
{
    char znak = konf_znak[nr_konfiguracji];
    unsigned char liczba = konf_liczba[nr_konfiguracji];

    if (konf_rodzaj[nr_konfiguracji] == 1)
    {
        sprintf(tekst, "Ustawiono konfiguracje %c (C-%02d): pomiar czestotliwosci, czas pomiaru %ds",
                znak, liczba, liczba);
    }
    if (konf_rodzaj[nr_konfiguracji] == 2)
    {
        sprintf(tekst, "Ustawiono konfiguracje %c (L-%02d): liczenie zdarzen, czas pomiaru %ds",
                znak, liczba, liczba);
    }
    if (konf_rodzaj[nr_konfiguracji] == 3)
    {
        sprintf(tekst, "Ustawiono konfiguracje %c (O-%02d): pomiar okresu, zegar %d MHz",
                znak, liczba, liczba);
    }
    UART_SendString(tekst);
    Nowa_Linia();
}


/* ====================================================================
   czesc 5 - instrukcje z terminala (pkt 3.4 i 3.7)
   ==================================================================== */

// [nowe] szuka litery w tabeli konfiguracji (czesc 1)
// zwraca numer wiersza 0..8 albo -1, gdy to nie jest litera konfiguracji
int Szukaj_Konfiguracji(char znak)
{
    int i;

    for (i = 0; i < ILE_KONFIGURACJI; i++)
    {
        if (konf_znak[i] == znak)
        {
            return i;
        }
    }
    return -1;
}

// [nowe] obsluga instrukcji z terminala - jedna instrukcja to jeden znak
// UCSRA & (1 << RXC) - flaga "przyszedl nowy znak" (rxc = receive complete)
// znak porownujemy dokladnie: 'F' (duza litera, kod ascii 70) to nie to samo co 'f' (102),
// dlatego mala litera jest bledna instrukcja - w instrukcji lista ma tylko duze litery
void Obsluga_Terminala(void)
{
    char znak;
    int nr;

    if (UCSRA & (1 << RXC))               // czy przyszedl nowy znak z terminala?
    {
        znak = UDR;                       // tak - odczytujemy go z rejestru UDR

        if (znak == 13 || znak == 10)     // enter z terminala (znaki 13 i 10) - pomijamy
        {
            return;
        }

        nr = Szukaj_Konfiguracji(znak);
        if (nr >= 0)                      // F, G, H, L, M, N, T, U albo V - wybor konfiguracji (pkt 3.7)
        {
            nr_konfiguracji = nr;
            Pokaz_Wyswietlacz();          // kod konfiguracji na wyswietlaczu, np. C-01
            Komunikat_Konfiguracji();     // potwierdzenie w terminalu
        }
        else if (znak == 'S')             // start pomiaru - poprawna instrukcja (pkt 3.8 w etapie 3)
        {
            UART_SendString("S - start pomiaru: pomiary beda dzialac w kolejnym etapie");
            Nowa_Linia();
        }
        else if (znak == 'Z')             // zapis konfiguracji - poprawna instrukcja (pkt 3.5 w etapie 2)
        {
            UART_SendString("Z - zapis konfiguracji: zapis w pamieci eeprom bedzie w kolejnym etapie");
            Nowa_Linia();
        }
        else                              // kazdy inny znak (tez male litery) - bledna instrukcja
        {
            UART_SendString_P(LISTA_INSTRUKCJI);   // lista poprawnych instrukcji (pkt 3.4)
        }
    }
}


/* ====================================================================
   czesc 6 - main: przygotowanie plytki i petla glowna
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

    DDRD  = 0b10000000;		// [zmienione] w szablonie bylo 0b11000001 - tak samo jak w zadaniach 1 i 2
                            // wyjsciem jest tylko pd7 (led3). pd2..pd6 to mikrowylaczniki, a pd6
                            // to tez wejscie ICP1 (pomiar okresu w etapie 3) - musza byc wejsciami.
                            // pd0 (rxd) obsluguje sam uart
    PORTD = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v, wylaczenie swiecenia led3

    DDRB  = 0b11111101;  	// [szablon] pb2..pb7 wyjscia (cyfry 1..4, led1, led2), pb1 wejscie -
                            // pb1 to wejscie T1 licznika (generator, etap 3)
    PORTB = 0b11111111;     // [szablon] podciagniecie linii portu do 5v (wszystko zgaszone)

    // ----- 3. terminal -----
    UART_init(9600); 		// [szablon] konfiguracja szybkosci transmisji danych
    UCSRB = UCSRB & ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [zad. 1] wylaczamy przerwania
                            // od uart (gdyby zostawil je bootloader) - znaki z terminala
                            // sprawdzamy sami (funkcja Obsluga_Terminala)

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

    // ----- 5. komunikat startowy (pkt 3.1) -----
    // [zmienione] w szablonie byl napis z liczba minut - u nas komunikat z instrukcji
    Komunikat_Startowy();

    // ----- 6. start timera2 i przerwan -----
    stan = 0;                            // stan: konfiguracja (pkt 3.2 i 3.3)
    nr_konfiguracji = -1;                // nic nie wybrano
    Pokaz_Wyswietlacz();                 // wpisujemy "- - - -", zanim wyswietlacz zacznie swiecic
    Timer_init();                        // timer2 zaczyna liczyc (czesc 3)
    sei();                               // [wyklad] sei() wlacza przerwania -
                                         // od teraz co 1 ms dziala ISR(TIMER2_COMP_vect)

    // ----- 7. petla glowna - powtarza sie bez konca -----
    // [zmienione] w szablonie w petli byl test przyciskow (zapalanie diod),
    // u nas sa tu wlasciwe zadania programu - kazde w osobnej funkcji
    while(1)
    {
        Obsluga_Terminala();             // instrukcje z terminala (pkt 3.4 i 3.7, czesc 5)
    }
}
