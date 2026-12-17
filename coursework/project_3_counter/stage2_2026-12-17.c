/*
    ====================================================================
    przetworniki inteligentne - zadanie projektowe nr 3
    "inteligentny uklad licznikowy"
    grupa izi ip 2.3, zespol: kropyva, lipsha, paukov
    ====================================================================

    wersja koncowa - wszystkie punkty instrukcji (3.1 - 3.12)

    co robi program (w skrocie):
    - po uruchomieniu wysyla do terminala komunikat
      "Inteligentny uklad licznikowy, oczekuje na instrukcje."              (pkt 3.1)
    - w czasie konfiguracji led1 swieci ciagle, led2 mruga 1 hz            (pkt 3.2)
      i na wszystkich znakach wyswietlacza swieci segment "g": - - - -     (pkt 3.3)
    - bledna instrukcja -> lista poprawnych instrukcji                     (pkt 3.4)
      (poprawne sa tylko duze litery z listy)
    - instrukcje z terminala                                               (pkt 3.5):
        F, G, H - pomiar czestotliwosci, czas pomiaru 1 s, 2 s, 5 s
        L, M, N - liczenie zdarzen, czas pomiaru 10 s, 30 s, 60 s
        T, U, V - pomiar okresu, zegar 16 MHz, 8 MHz, 1 MHz
        S - start pomiaru, Z - zapis konfiguracji w pamieci eeprom
        (Z bez nowej konfiguracji -> "Zapisu nie dokonano poniewaz ...")
    - mikrowylaczniki                                                      (pkt 3.6):
        uS1 - start pomiaru, uS2 - zapis konfiguracji,
        uS3 - rodzaj pomiaru (zdarzenia -> okres -> czestotliwosc),
        uS4 - czas pomiaru albo zegar dla wybranego rodzaju,
        uS5 - impulsy testowe (dziala sprzetowo - patrz polaczenia nizej)
        uS3 i uS4 dzialaja tylko w czasie konfiguracji (nie w czasie pomiaru)
    - po wyborze konfiguracji kod na wyswietlaczu: C-01 ... O-01          (pkt 3.7)
    - pomiar (S albo uS1): led1 mruga, led2 swieci, komunikat
      "Rozpoczynam ...", potem                                             (pkt 3.8):
        czestotliwosc - 10 pomiarow, kazdy z numerem, na koniec srednia
        zdarzenia     - co sekunde czas pomiaru i suma zdarzen
        okres         - 10 pomiarow, kazdy z numerem, na koniec srednia
    - koniec: "Pomiar zakonczony", led1 swieci, led2 zgaszona, - - - -,
      komunikat z pkt 3.1 i czekanie na kolejny pomiar                     (pkt 3.9 - 3.12)
    - konfiguracja zapisana instrukcja Z (albo uS2) zostaje w pamieci eeprom
      po wylaczeniu zasilania i jest wczytywana po uruchomieniu programu

    liczniki (timery) w programie:
      timer1 (16-bitowy licznik T1) - wlasciwy pomiar (cel zadania):
        czestotliwosc i zdarzenia - T1 liczy zbocza opadajace z wejscia T1 (pb1),
                                    czas pomiaru odmierza timer2
        okres - T1 liczy impulsy zegara, a uklad przechwytywania (ICP1, pd6)
                zapamietuje stan licznika w chwili zbocza badanego sygnalu
      timer2 (8-bitowy) - przerwanie co 1 ms: wyswietlacz, diody, czas pomiaru
                          (instrukcja: "czas pomiaru generowany np. drugim licznikiem")

    polaczenia (rysunek 1 w instrukcji):
      segmenty a..g, dp - pc6..pc0, pc7 (swieca przy 0)
      cyfry 1..4 - pb2..pb5 (cyfra swieci przy 0)
      led1 - pb6, led2 - pb7 (swieca przy 0)
      mikrowylaczniki uS1..uS5 - pd2..pd6 (wcisniety = 0)
      wejscie f/L/T (generator) - pb1 (T1, nozka 2) i pd6 (ICP1, nozka 20);
      uS5 jest polaczony z ta sama linia, wiec kazde wcisniecie uS5
      podaje zbocze opadajace na T1 i ICP1 (to sa impulsy testowe z pkt 3.6)

    terminal: 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu

    budowa programu (od gory do dolu, jak "uporzadkowana struktura kodu" z wykladu):
      czesc 1 - ustawienia, tablice i zmienne
      czesc 2 - funkcje z szablonu prowadzacego (uart, przyciski) i pomocnicze
      czesc 3 - timer2 i przerwanie co 1 ms (wyswietlacz, diody, czas pomiaru)
      czesc 4 - licznik T1: przerwania od przepelnienia i od przechwycenia
      czesc 5 - wyswietlacz i komunikaty w terminalu
      czesc 6 - konfiguracja: wybor i zapis w pamieci eeprom (pkt 3.5 - 3.7)
      czesc 7 - pomiary: czestotliwosc, zdarzenia, okres (pkt 3.8 - 3.12)
      czesc 8 - obsluga terminala i mikrowylacznikow
      czesc 9 - main: przygotowanie plytki i petla glowna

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
#include <avr/io.h>           // [szablon] nazwy rejestrow mikrokontrolera (PORTB, TCCR1B, ICR1 ...)
#include <util/delay.h>       // [szablon] funkcja _delay_ms() - czekanie podana liczbe milisekund
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] funkcja sprintf() - zamiana liczby na tekst
#include <avr/interrupt.h>    // [zad. 1] przerwania: ISR(), sei(), cli() - [wyklad] przerwania
#include <avr/pgmspace.h>     // [nowe] PROGMEM, PSTR, pgm_read_byte() - napisy w pamieci programu (flash)
#include <avr/eeprom.h>       // [nowe] eeprom_read_byte(), eeprom_write_byte() - pamiec nieulotna (pkt 3.5)

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon] wzor na predkosc uart

char tekst[80];      // [zmienione] w szablonie bylo: char min_liczba [2];
                     // u nas bufor na napisy do terminala - 80 znakow, bo najdluzszy
                     // napis (wynik pomiaru okresu) ma ok. 70 znakow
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

// [nowe] rodzaje pomiaru
#define CZESTOTLIWOSC  1
#define ZDARZENIA      2
#define OKRES          3

// [nowe] tabela konfiguracji z instrukcji (pkt 3.4, 3.5 i 3.7) - jeden wiersz = jedna konfiguracja
//   konf_znak   - litera wysylana z terminala
//   konf_rodzaj - rodzaj pomiaru: CZESTOTLIWOSC, ZDARZENIA albo OKRES
//   konf_liczba - czas pomiaru w sekundach (czestotliwosc, zdarzenia) albo zegar w MHz (okres);
//                 ta sama liczba jest na dwoch ostatnich cyfrach wyswietlacza
//
//   wiersz:    0     1     2     3     4     5     6     7     8
//   znak:      F     G     H     L     M     N     T     U     V
//   kod:      C-01  C-02  C-05  L-10  L-30  L-60  O-16  O-08  O-01
//
//   wiersze ida trojkami: 0-2 czestotliwosc, 3-5 zdarzenia, 6-8 okres, wiec
//   nr_wiersza / 3 = grupa (rodzaj pomiaru), nr_wiersza % 3 = wariant (czas albo zegar)
#define ILE_KONFIGURACJI 9
char          konf_znak[ILE_KONFIGURACJI]   = {'F', 'G', 'H', 'L', 'M', 'N', 'T', 'U', 'V'};
unsigned char konf_rodzaj[ILE_KONFIGURACJI] = { CZESTOTLIWOSC, CZESTOTLIWOSC, CZESTOTLIWOSC,
                                                ZDARZENIA,     ZDARZENIA,     ZDARZENIA,
                                                OKRES,         OKRES,         OKRES };
unsigned char konf_liczba[ILE_KONFIGURACJI] = { 1, 2, 5,   10, 30, 60,   16, 8, 1 };

// [nowe] aktualna konfiguracja
int nr_konfiguracji = -1;            // wybrana konfiguracja: wiersz tabeli 0..8, -1 = brak
unsigned char pokaz_kod = 0;         // 1 = na wyswietlaczu kod konfiguracji, 0 = - - - -
unsigned char nowa_konfiguracja = 0; // 1 = ustawiono konfiguracje, ktorej jeszcze nie zapisano (pkt 3.5)

// [nowe] pamiec nieulotna eeprom: bajt 0 = znacznik (wiemy, ze zapisal go nasz program),
// bajt 1 = numer wiersza zapisanej konfiguracji (0..8)
#define EEPROM_ZNACZNIK   ((uint8_t *) 0)
#define EEPROM_KONFIG     ((uint8_t *) 1)
#define ZNACZNIK          0xA5

// [nowe] stan pracy ukladu licznikowego (od niego zaleza diody - czesc 3)
#define KONFIGURACJA   0     // konfiguracja: led1 swieci, led2 mruga (pkt 3.2)
#define POMIAR         1     // trwa pomiar: led1 mruga, led2 swieci (pkt 3.8)
#define PO_POMIARZE    2     // po pomiarze: led1 swieci, led2 zgaszona (pkt 3.10)
volatile unsigned char stan = KONFIGURACJA;

// [zad. 1] zmienne, ktorych uzywa przerwanie timera2 (czesc 3).
// slowo "volatile" mowi kompilatorowi: ta zmienna moze sie zmienic "sama"
// (w przerwaniu), wiec za kazdym razem czytaj ja z pamieci
volatile unsigned char wyswietlacz[4];   // co ma swiecic na cyfrach 1, 2, 3, 4
volatile unsigned char nr_cyfry = 0;     // ktora cyfra swieci teraz: 0 = cyfra 1, ... 3 = cyfra 4
volatile unsigned int licznik_mrugania = 0;  // [nowe] ms od ostatniej zmiany migajacej diody (0..499)
volatile unsigned char mruganie = 0;     // [nowe] 1 / 0 - zmienia sie co 500 ms (1 hz)
volatile unsigned long czas_ms = 0;      // [zad. 2] licznik milisekund od uruchomienia

// [nowe] bramka czasowa = czas pomiaru dla czestotliwosci i liczenia zdarzen.
// program glowny ustawia bramka_start = 1, a przerwanie timera2 w najblizszej ms
// startuje licznik T1, odmierza czas i zatrzymuje licznik
volatile unsigned char bramka_start = 0;   // 1 = wystartuj licznik T1 w najblizszej ms
volatile unsigned char bramka_trwa = 0;    // 1 = licznik T1 wlasnie liczy
volatile unsigned int  bramka_dlugosc = 0; // czas pomiaru w ms (1000 .. 60000)
volatile unsigned int  bramka_ms = 0;      // ile ms minelo od startu licznika
volatile unsigned int  ms_sekundy = 0;     // ms w biezacej sekundzie (0..999)
volatile unsigned int  sekundy = 0;        // ile pelnych sekund minelo od startu licznika
volatile unsigned char nowa_sekunda = 0;   // 1 = minela kolejna sekunda (nowy wynik w zdarzenia)
volatile unsigned long zdarzenia = 0;      // liczba zboczy na T1 od startu do konca tej sekundy

// [nowe] licznik T1 - przepelnienia i pomiar okresu (czesc 4)
volatile unsigned long przepelnienia_t1 = 0; // ile razy licznik T1 przeszedl z 65535 na 0
volatile unsigned char pierwsze_zbocze = 1;  // 1 = czekamy na pierwsze zbocze okresu
volatile unsigned long poprzednie_zbocze = 0;// chwila poprzedniego zbocza (w impulsach zegara)
volatile unsigned long okres_impulsy = 0;    // zmierzony okres (w impulsach zegara licznika)
volatile unsigned char okres_gotowy = 0;     // 1 = jest nowy wynik w okres_impulsy


/* ====================================================================
   czesc 2 - funkcje z szablonu prowadzacego i pomocnicze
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

// [szablon] sprawdzenie mikrowylacznika na porcie d (pin = PD2 ... PD6).
// wcisniety mikrowylacznik zwiera linie do masy, wiec bit w PIND = 0.
// po 20 ms sprawdzamy jeszcze raz - tak eliminujemy drgania stykow
int Is_Button_Pressed(uint8_t pin)
{
    if (!(PIND & (1 << pin)))
    {
        _delay_ms(20);
        if (!(PIND & (1 << pin)))
        {
            //while(!(PIND & (1 << pin)));
            return 1;
        }
    }
    return 0;
}

// [nowe] czekanie, az mikrowylacznik zostanie puszczony - jedno wcisniecie = jedna akcja
// (w szablonie jest do tego zakomentowana linijka while w Is_Button_Pressed)
void Czekaj_Na_Puszczenie(uint8_t pin)
{
    while (!(PIND & (1 << pin)))          // dopoki wcisniety (bit = 0) - czekamy
    {
    }
    _delay_ms(20);                        // drgania stykow przy puszczaniu
}

// [nowe] wyslanie napisu zapisanego w pamieci programu (flash), czyli z PROGMEM albo PSTR("...").
// zwykly napis w programie zajmuje tez pamiec ram, a atmega32 ma tylko 2 kb ram.
// dlatego dluzsze stale napisy trzymamy tylko we flash (32 kb) i czytamy z niej
// znak po znaku funkcja pgm_read_byte()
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

// [zad. 1] przejscie do nowej linii w terminalu
// to dokladnie te dwie instrukcje z szablonu: UART_TxChar(10);UART_TxChar(13);
void Nowa_Linia(void)
{
    UART_TxChar(10);
    UART_TxChar(13);
}

// [zad. 2] wyrzucenie znakow, ktore przyszly z terminala wtedy, gdy na nie nie czekamy
// (w czasie pomiaru) - zeby po pomiarze stary znak nie zostal wykonany jako instrukcja
void Wyczysc_Odbior(void)
{
    char smiec;

    while (UCSRA & (1 << RXC))            // dopoki w uart czeka jakis znak ...
    {
        smiec = UDR;                      // ... odczytujemy go
        tekst[0] = smiec;                 // (i nigdzie nie uzywamy)
    }
}


/* ====================================================================
   czesc 3 - timer2 i przerwanie co 1 ms
   ==================================================================== */

// [zmienione] w zadaniach 1 i 2 przerwanie co 1 ms dawal timer1. w zadaniu 3 timer1
// (16-bitowy licznik T1) mierzy czestotliwosc, zdarzenia i okres, wiec podstawe
// czasu 1 ms daje 8-bitowy timer2 - instrukcja: "czas pomiaru generowany np. drugim
// licznikiem". liczymy tak samo jak w zadaniu 1, tylko na rejestrach timera2:
//     16 000 000 / 64 (preskaler) = 250 000 impulsow na sekunde  ->  250 impulsow na 1 ms
// timer2 liczy od 0 do OCR2 = 249 (250 impulsow = 1 ms), potem sam wraca do 0 (tryb ctc)
// i zglasza przerwanie TIMER2_COMP. 249 miesci sie w 8 bitach (najwyzej 255)
// uwaga: timer2 ma inne bity preskalera niz timer1 - preskaler 64 to sam bit cs22
// [wyklad] "lista przerwan mikrokontrolera atmega32": wektor nr 5, TIMER2 COMP
void Timer2_init(void)
{
    OCR2 = 249;                                          // timer2 liczy od 0 do 249 = 1 ms
    TCCR2 = (1 << WGM21) | (1 << CS22);                  // wgm21 = tryb ctc (po 249 wraca do 0)
                                                         // cs22 = preskaler 64 (dla timera2)
    TIMSK = (1 << OCIE2);                                // pozwalamy na przerwanie TIMER2_COMP
}

// [nowe] stan licznika T1 jako jedna liczba 32-bitowa: przepelnienia * 65536 + TCNT1.
// TCNT1 ma tylko 16 bitow (najwyzej 65535), wiec kazde przepelnienie licznika
// liczymy w przerwaniu TIMER1_OVF (czesc 4).
// funkcja jest wywolywana w przerwaniu (inne przerwania sa wtedy wylaczone). jezeli licznik
// wlasnie sie przepelnil, a przerwanie TIMER1_OVF jeszcze nie zdazylo sie wykonac
// (flaga TOV1 = 1, a TCNT1 jest male), to to przepelnienie dodajemy tutaj
unsigned long Stan_T1(void)
{
    unsigned int tcnt = TCNT1;
    unsigned long przep = przepelnienia_t1;

    if ((TIFR & (1 << TOV1)) && tcnt < 0x8000)
    {
        przep = przep + 1;
    }
    return (przep << 16) + tcnt;          // przep * 65536 + tcnt (przesuniecie o 16 bitow = * 65536)
}

// [zad. 1] przerwanie od timera2 - ta funkcja wykonuje sie sama, co 1 ms
// [wyklad] przerwania: funkcja ISR(nazwa_vect) { ... } - tak samo jak ISR(INT0_vect) na wykladzie
ISR(TIMER2_COMP_vect)
{
    // ----- 1) multipleksowanie wyswietlacza (jak w zadaniach 1 i 2) -----
    // [wyklad] "wyswietlacz led - tryb multipleksowania": zawsze swieci jedna cyfra,
    // co 1 ms nastepna, cale 4 cyfry sa odswiezane co 4 ms = 250 razy na sekunde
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

    // ----- 2) licznik czasu (jak w zadaniu 2) -----
    czas_ms = czas_ms + 1;

    // ----- 3) [nowe] bramka czasowa - czas pomiaru czestotliwosci i liczenia zdarzen -----
    // licznik T1 startujemy i zatrzymujemy zawsze w tym samym miejscu przerwania,
    // wiec czas liczenia jest rowny dokladnie bramka_dlugosc ms
    if (bramka_start == 1)                // program glowny kaze zaczac pomiar:
    {
        TCNT1 = 0;                        // licznik T1 od zera
        przepelnienia_t1 = 0;
        TIFR = (1 << TOV1);               // kasujemy stara flage przepelnienia (wpisujac 1)
        TCCR1B = (1 << CS12) | (1 << CS11);   // cs12 + cs11 = T1 liczy zbocza opadajace z nozki T1 (pb1)
        bramka_ms = 0;
        ms_sekundy = 0;
        sekundy = 0;
        bramka_start = 0;
        bramka_trwa = 1;
    }
    else if (bramka_trwa == 1)            // licznik T1 liczy:
    {
        bramka_ms = bramka_ms + 1;
        if (bramka_ms >= bramka_dlugosc)  // koniec czasu pomiaru -
        {
            TCCR1B = 0;                   // - zatrzymanie licznika T1 (brak zrodla zegara)
            bramka_trwa = 0;
        }
        ms_sekundy = ms_sekundy + 1;
        if (ms_sekundy == 1000)           // minela kolejna pelna sekunda -
        {
            ms_sekundy = 0;
            sekundy = sekundy + 1;
            zdarzenia = Stan_T1();        // - zapamietujemy sume zboczy do tej chwili
            nowa_sekunda = 1;             //   (na koniec pomiaru to jest wynik koncowy)
        }
    }

    // ----- 4) [nowe] diody led1 (pb6) i led2 (pb7) - swieca przy 0 -----
    // migajaca dioda: 500 ms swieci, 500 ms nie swieci, czyli 1 hz.
    // diody sa na tym samym porcie b co cyfry wyswietlacza, dlatego ustawiamy je tylko
    // tutaj w przerwaniu - wtedy program glowny i przerwanie nie zmieniaja portu b naraz
    licznik_mrugania = licznik_mrugania + 1;
    if (licznik_mrugania >= 500)
    {
        licznik_mrugania = 0;
        if (mruganie == 1) mruganie = 0;
        else               mruganie = 1;
    }

    if (stan == KONFIGURACJA)             // pkt 3.2: led1 swieci, led2 mruga
    {
        PORTB = PORTB & 0b10111111;
        if (mruganie == 1) PORTB = PORTB & 0b01111111;
        else               PORTB = PORTB | 0b10000000;
    }
    if (stan == POMIAR)                   // pkt 3.8: led1 mruga, led2 swieci
    {
        if (mruganie == 1) PORTB = PORTB & 0b10111111;
        else               PORTB = PORTB | 0b01000000;
        PORTB = PORTB & 0b01111111;
    }
    if (stan == PO_POMIARZE)              // pkt 3.10: led1 swieci, led2 zgaszona
    {
        PORTB = PORTB & 0b10111111;
        PORTB = PORTB | 0b10000000;
    }
}


/* ====================================================================
   czesc 4 - licznik T1: przerwania od przepelnienia i od przechwycenia
   ==================================================================== */

// [nowe] przerwanie od przepelnienia licznika T1 (TCNT1 przeszedl z 65535 na 0)
// [wyklad] lista przerwan atmega32: wektor nr 10, TIMER1 OVF
ISR(TIMER1_OVF_vect)
{
    przepelnienia_t1 = przepelnienia_t1 + 1;
}

// [nowe] przerwanie od przechwycenia (input capture) - pomiar okresu.
// gdy na nozce ICP1 (pd6) pojawi sie zbocze opadajace, uklad przechwytywania SAM
// (sprzetowo, bez opoznienia programu) przepisuje stan licznika TCNT1 do rejestru ICR1
// i zglasza to przerwanie. chwila zbocza = przepelnienia * 65536 + ICR1.
// okres = roznica chwil dwoch kolejnych zboczy, czyli liczba impulsow zegara, ktore
// zmiescily sie w jednym okresie badanego sygnalu (wzor definicyjny z instrukcji)
// [wyklad] lista przerwan atmega32: wektor nr 7, TIMER1 CAPT
ISR(TIMER1_CAPT_vect)
{
    unsigned int icr = ICR1;              // stan licznika w chwili zbocza
    unsigned long przep = przepelnienia_t1;
    unsigned long chwila;

    if ((TIFR & (1 << TOV1)) && icr < 0x8000)   // przepelnienie bylo przed zboczem, ale jego
    {                                           // przerwanie jeszcze sie nie wykonalo (jak w Stan_T1)
        przep = przep + 1;
    }
    chwila = (przep << 16) + icr;

    if (pierwsze_zbocze == 1)             // pierwsze zbocze - poczatek okresu
    {
        poprzednie_zbocze = chwila;
        pierwsze_zbocze = 0;
    }
    else                                  // drugie zbocze - koniec okresu
    {
        okres_impulsy = chwila - poprzednie_zbocze;
        okres_gotowy = 1;
        TIMSK = TIMSK & ~(1 << TICIE1);   // jeden okres na raz - dalsze zbocza nas nie interesuja,
    }                                     // az program glowny wypisze wynik
}


/* ====================================================================
   czesc 5 - wyswietlacz i komunikaty w terminalu
   ==================================================================== */

// [nowe] ustala, co ma byc na wyswietlaczu
// samo zapalanie cyfr robi przerwanie - tutaj tylko wpisujemy wzory do tablicy wyswietlacz[]
// - pokaz_kod = 0 albo brak konfiguracji: na wszystkich cyfrach segment "g"  (pkt 3.3, 3.11)
// - pokaz_kod = 1: litera, kreska i dwie cyfry, np. C-01, L-30, O-16         (pkt 3.7)
void Pokaz_Wyswietlacz(void)
{
    unsigned char liczba;

    if (pokaz_kod == 0 || nr_konfiguracji < 0)
    {
        wyswietlacz[0] = ZNAK_G;          // - - - -
        wyswietlacz[1] = ZNAK_G;
        wyswietlacz[2] = ZNAK_G;
        wyswietlacz[3] = ZNAK_G;
    }
    else
    {
        // cyfra 1: litera rodzaju pomiaru - C (czestotliwosc), L (zdarzenia), O (okres)
        if (konf_rodzaj[nr_konfiguracji] == CZESTOTLIWOSC) wyswietlacz[0] = ZNAK_C;
        if (konf_rodzaj[nr_konfiguracji] == ZDARZENIA)     wyswietlacz[0] = ZNAK_L;
        if (konf_rodzaj[nr_konfiguracji] == OKRES)         wyswietlacz[0] = ZNAK_O;

        wyswietlacz[1] = ZNAK_G;                       // cyfra 2: kreska -

        liczba = konf_liczba[nr_konfiguracji];         // np. 30 dla konfiguracji M
        wyswietlacz[2] = cyfry[liczba / 10];           // cyfra 3: dziesiatki (30 / 10 = 3)
        wyswietlacz[3] = cyfry[liczba % 10];           // cyfra 4: jednosci   (30 % 10 = 0)
    }
}

// [nowe] komunikat po uruchomieniu programu (pkt 3.1) i po kazdym pomiarze (pkt 3.12)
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

// [nowe] wysyla znak i kod konfiguracji, np. "F (C-01)"
void Wyslij_Kod(int nr)
{
    char litera = 'C';

    if (konf_rodzaj[nr] == ZDARZENIA) litera = 'L';
    if (konf_rodzaj[nr] == OKRES)     litera = 'O';
    sprintf(tekst, "%c (%c-%02d)", konf_znak[nr], litera, konf_liczba[nr]);
    UART_SendString(tekst);
}

// [nowe] wysyla opis konfiguracji slowami z instrukcji, np. "pomiar czestotliwosci, czas pomiaru 1s"
void Wyslij_Opis(int nr)
{
    if (konf_rodzaj[nr] == CZESTOTLIWOSC)
    {
        sprintf(tekst, "pomiar czestotliwosci, czas pomiaru %ds", konf_liczba[nr]);
    }
    if (konf_rodzaj[nr] == ZDARZENIA)
    {
        sprintf(tekst, "liczenie zdarzen, czas pomiaru %ds", konf_liczba[nr]);
    }
    if (konf_rodzaj[nr] == OKRES)
    {
        sprintf(tekst, "pomiar okresu, czestotliwosc sygnalu zegarowego %d MHz", konf_liczba[nr]);
    }
    UART_SendString(tekst);
}


/* ====================================================================
   czesc 6 - konfiguracja: wybor i zapis w pamieci eeprom (pkt 3.5 - 3.7)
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

// [nowe] ustawienie nowej konfiguracji - z terminala (F..V) albo mikrowylacznikami uS3, uS4
// po pomiarze (stan PO_POMIARZE) wybor konfiguracji znowu wlacza tryb konfiguracji (led2 mruga)
void Ustaw_Konfiguracje(int nr)
{
    nr_konfiguracji = nr;
    nowa_konfiguracja = 1;                // jest nowa konfiguracja do zapisu (pkt 3.5)
    pokaz_kod = 1;
    stan = KONFIGURACJA;
    Pokaz_Wyswietlacz();                  // kod konfiguracji na wyswietlaczu (pkt 3.7)

    UART_SendString("Ustawiono konfiguracje ");
    Wyslij_Kod(nr);
    UART_SendString(": ");
    Wyslij_Opis(nr);
    Nowa_Linia();
}

// [nowe] zapis konfiguracji w pamieci nieulotnej - instrukcja Z albo mikrowylacznik uS2 (pkt 3.5)
// eeprom zachowuje dane po wylaczeniu zasilania. zapis jednego bajtu trwa ok. 8,5 ms
// (funkcja eeprom_write_byte sama czeka, az pamiec bedzie gotowa)
void Zapisz_Konfiguracje(void)
{
    if (nowa_konfiguracja == 0 || nr_konfiguracji < 0)
    {
        UART_SendString_P(PSTR("Zapisu nie dokonano poniewaz nie ustawiono nowej konfiguracji."));
        Nowa_Linia();
        return;
    }

    eeprom_write_byte(EEPROM_KONFIG, nr_konfiguracji);   // numer wiersza konfiguracji
    eeprom_write_byte(EEPROM_ZNACZNIK, ZNACZNIK);        // znacznik "dane zapisal nasz program"
    nowa_konfiguracja = 0;

    UART_SendString("Zapisano konfiguracje ");
    Wyslij_Kod(nr_konfiguracji);
    UART_SendString_P(PSTR(" w nieulotnej pamieci mikrokontrolera (eeprom)."));
    Nowa_Linia();
}

// [nowe] odczyt zapisanej konfiguracji z eeprom - po uruchomieniu programu.
// czysta (nigdy nie zapisana) pamiec eeprom ma w kazdym bajcie 0xFF - wtedy znacznik sie
// nie zgadza i konfiguracji nie ma
void Wczytaj_Konfiguracje(void)
{
    unsigned char nr;

    if (eeprom_read_byte(EEPROM_ZNACZNIK) == ZNACZNIK)
    {
        nr = eeprom_read_byte(EEPROM_KONFIG);
        if (nr < ILE_KONFIGURACJI)
        {
            nr_konfiguracji = nr;
            UART_SendString("Konfiguracja z pamieci nieulotnej: ");
            Wyslij_Kod(nr);
            UART_SendString(": ");
            Wyslij_Opis(nr);
            Nowa_Linia();
        }
    }
}

// [nowe] mikrowylacznik uS3 - zmiana rodzaju pomiaru wedlug schematu z instrukcji:
// licznik zdarzen -> pomiar okresu -> pomiar czestotliwosci -> licznik zdarzen ...
// grupy w tabeli: 0 = czestotliwosc (F G H), 1 = zdarzenia (L M N), 2 = okres (T U V),
// wiec kolejna grupa to grupa + 1 (po 2 jest 0). nowy rodzaj zaczyna od pierwszego wariantu
void Zmien_Rodzaj(void)
{
    int grupa;

    if (nr_konfiguracji < 0)              // nic nie wybrano - zaczynamy od licznika zdarzen
    {
        Ustaw_Konfiguracje(3);            // L-10
        return;
    }
    grupa = nr_konfiguracji / 3;
    grupa = grupa + 1;
    if (grupa == 3)
    {
        grupa = 0;
    }
    Ustaw_Konfiguracje(grupa * 3);        // pierwszy wiersz nowej grupy: L, T albo F
}

// [nowe] mikrowylacznik uS4 - kolejny wariant w ramach wybranego rodzaju pomiaru:
// czestotliwosc 1 s / 2 s / 5 s, zdarzenia 10 s / 30 s / 60 s, okres 16 / 8 / 1 MHz
void Zmien_Wariant(void)
{
    int grupa, wariant;

    if (nr_konfiguracji < 0)
    {
        UART_SendString_P(PSTR("Najpierw wybierz rodzaj pomiaru (uS3 albo instrukcja z terminala)."));
        Nowa_Linia();
        return;
    }
    grupa = nr_konfiguracji / 3;
    wariant = nr_konfiguracji % 3;
    wariant = wariant + 1;
    if (wariant == 3)
    {
        wariant = 0;
    }
    Ustaw_Konfiguracje(grupa * 3 + wariant);
}


/* ====================================================================
   czesc 7 - pomiary (pkt 3.8 - 3.12)
   ==================================================================== */

// [nowe] start bramki czasowej: licznik T1 bedzie liczyl zbocza z nozki T1 przez "ms" milisekund.
// sam start i stop robi przerwanie timera2 (czesc 3), tutaj tylko ustawiamy dane
void Start_Bramki(unsigned int ms)
{
    cli();
    TCCR1A = 0;                           // zwykla praca licznika T1 (bez pwm)
    TCCR1B = 0;                           // licznik zatrzymany do startu
    bramka_dlugosc = ms;
    nowa_sekunda = 0;
    zdarzenia = 0;
    TIMSK = TIMSK | (1 << TOIE1);         // przerwanie od przepelnienia T1 (czesc 4)
    bramka_start = 1;                     // przerwanie timera2 wystartuje licznik w najblizszej ms
    sei();
}

// [nowe] koniec pracy licznika T1 - zatrzymanie i wylaczenie jego przerwan
void Stop_T1(void)
{
    cli();
    TCCR1B = 0;
    TIMSK = TIMSK & ~((1 << TOIE1) | (1 << TICIE1));
    bramka_start = 0;
    bramka_trwa = 0;
    sei();
}

// [nowe] pomiar czestotliwosci (F, G, H) - wzor definicyjny z instrukcji:
// czestotliwosc = liczba zmian (zboczy opadajacych = okresow) badanego przebiegu
// w czasie pomiaru, podzielona przez czas pomiaru w sekundach:
//     f = N / t       np. N = 2000 w czasie t = 2 s  ->  f = 1000 Hz
// bez liczb rzeczywistych: liczymy f * 10 (jedno miejsce po przecinku), a srednia * 100.
// pomiar powtarzamy 10 razy, po kazdym wypisujemy wynik, na koniec srednia (pkt 3.8)
void Pomiar_Czestotliwosci(void)
{
    unsigned int czas_s = konf_liczba[nr_konfiguracji];   // 1, 2 albo 5 s
    unsigned long n;                      // liczba zboczy w czasie pomiaru
    unsigned long f10;                    // czestotliwosc * 10
    unsigned long long suma = 0;          // suma N z 10 pomiarow (64 bity - na zapas)
    unsigned long srednia100;             // srednia czestotliwosc * 100
    int i;

    for (i = 1; i <= 10; i++)
    {
        Start_Bramki(czas_s * 1000U);     // czas pomiaru w ms
        while (bramka_start == 1 || bramka_trwa == 1)
        {
            Wyczysc_Odbior();             // czekamy na koniec czasu pomiaru
        }
        cli();
        n = zdarzenia;                    // wynik koncowy (ostatnia sekunda bramki)
        sei();

        suma = suma + n;
        f10 = n * 10 / czas_s;
        sprintf(tekst, "Pomiar %2d: N = %lu zmian w czasie %u s, f = %lu.%lu Hz",
                i, n, czas_s, f10 / 10, f10 % 10);
        UART_SendString(tekst);
        Nowa_Linia();
    }
    Stop_T1();

    // srednia = (suma / 10) / czas_s, a razy 100 dla dwoch miejsc po przecinku: suma * 10 / czas_s
    srednia100 = (unsigned long)(suma * 10 / czas_s);
    sprintf(tekst, "Srednia czestotliwosc z 10 pomiarow: f = %lu.%02lu Hz",
            srednia100 / 100, srednia100 % 100);
    UART_SendString(tekst);
    Nowa_Linia();
}

// [nowe] liczenie zdarzen (L, M, N): licznik T1 liczy zbocza opadajace na nozce T1
// przez 10, 30 albo 60 s, a co sekunde wypisujemy czas pomiaru i sume zdarzen (pkt 3.8)
void Liczenie_Zdarzen(void)
{
    unsigned int czas_s = konf_liczba[nr_konfiguracji];   // 10, 30 albo 60 s
    unsigned int sek = 0;
    unsigned long n = 0;

    Start_Bramki(czas_s * 1000U);         // 60 s = 60000 ms - miesci sie w unsigned int (do 65535)
    while (sek < czas_s)
    {
        if (nowa_sekunda == 1)            // przerwanie timera2 zapisalo wynik kolejnej sekundy
        {
            cli();
            sek = sekundy;
            n = zdarzenia;
            nowa_sekunda = 0;
            sei();
            sprintf(tekst, "Czas pomiaru: %2u s, liczba zdarzen: %lu", sek, n);
            UART_SendString(tekst);
            Nowa_Linia();
        }
        Wyczysc_Odbior();
    }
    Stop_T1();

    sprintf(tekst, "Wynik: %lu zdarzen w czasie %u s", n, czas_s);
    UART_SendString(tekst);
    Nowa_Linia();
}

// [nowe] pomiar okresu (T, U, V) - wzor definicyjny z instrukcji: okres = suma okresow
// sygnalu zegarowego w czasie jednego okresu sygnalu badanego, czyli:
//     T = N * Tzeg = N / fzeg      np. N = 16000 impulsow zegara 16 MHz  ->  T = 1000 us
// licznik T1 liczy impulsy zegara, a zbocza badanego sygnalu na ICP1 (pd6) zapamietuje
// uklad przechwytywania (przerwanie TIMER1_CAPT, czesc 4).
// zegar licznika T1: atmega32 przy kwarcu 16 MHz ma dla T1 tylko preskalery 1, 8, 64, 256,
// 1024, czyli zegary 16 MHz, 2 MHz, 250 kHz ... - nie ma 8 MHz ani 1 MHz. dlatego:
//     T (16 MHz) - licznik liczy 16 MHz (preskaler 1),        N = liczba impulsow
//     U (8 MHz)  - licznik liczy 16 MHz (preskaler 1),        N = liczba impulsow / 2
//     V (1 MHz)  - licznik liczy  2 MHz (preskaler 8),        N = liczba impulsow / 2
// (impulsow zegara 8 MHz jest w tym samym czasie dokladnie 2 razy mniej niz impulsow 16 MHz)
// czas w nanosekundach: T = N * 1000 / fzeg[MHz]; wypisujemy w mikrosekundach z 3 miejscami.
// 10 pomiarow, po kazdym wynik, na koniec srednia (pkt 3.8). gdy przez 10 s nie ma zbocza
// na wejsciu ICP1, przerywamy pomiar (np. nie podlaczono generatora)
void Pomiar_Okresu(void)
{
    unsigned int f_mhz = konf_liczba[nr_konfiguracji];    // 16, 8 albo 1 MHz
    unsigned long impulsy;                // zmierzony okres w impulsach zegara licznika
    unsigned long n;                      // okres w impulsach zegara fzeg
    unsigned long long t_ns;              // okres w nanosekundach (64 bity - dlugie okresy)
    unsigned long long suma = 0;          // suma N z 10 pomiarow
    unsigned long start, teraz;
    int i;

    cli();
    TCCR1A = 0;                           // zwykla praca licznika T1
    TCNT1 = 0;
    przepelnienia_t1 = 0;
    TIFR = (1 << ICF1) | (1 << TOV1);     // kasujemy stare flagi (wpisujac 1)
    if (f_mhz == 1)
    {
        TCCR1B = (1 << ICNC1) | (1 << CS11);  // zegar 16 MHz / 8 = 2 MHz
    }
    else
    {
        TCCR1B = (1 << ICNC1) | (1 << CS10);  // zegar 16 MHz (preskaler 1)
    }
    // ices1 = 0 - przechwytujemy zbocze opadajace (wcisniecie uS5 to tez zbocze opadajace),
    // icnc1 = 1 - filtr zaklocen na wejsciu ICP1 (zbocze musi trwac 4 takty zegara)
    TIMSK = TIMSK | (1 << TOIE1);         // przerwanie od przepelnienia T1
    sei();

    for (i = 1; i <= 10; i++)
    {
        cli();
        pierwsze_zbocze = 1;
        okres_gotowy = 0;
        TIFR = (1 << ICF1);
        TIMSK = TIMSK | (1 << TICIE1);    // przerwanie od przechwycenia - czekamy na 2 zbocza
        start = czas_ms;
        sei();

        while (okres_gotowy == 0)
        {
            cli();
            teraz = czas_ms;
            sei();
            if (teraz - start > 10000)    // 10 s bez okresu - brak sygnalu
            {
                Stop_T1();
                UART_SendString_P(PSTR("Brak sygnalu na wejsciu ICP1 (nozka 20) przez 10 s - pomiar przerwany."));
                Nowa_Linia();
                return;
            }
            Wyczysc_Odbior();
        }

        cli();
        impulsy = okres_impulsy;
        sei();

        if (f_mhz == 16) n = impulsy;     // zegar 16 MHz - bez zmian
        else             n = impulsy / 2; // 8 MHz z 16 MHz albo 1 MHz z 2 MHz
        suma = suma + n;

        t_ns = (unsigned long long)n * 1000 / f_mhz;
        sprintf(tekst, "Pomiar %2d: N = %lu okresow zegara %u MHz, T = %lu.%03lu us",
                i, n, f_mhz, (unsigned long)(t_ns / 1000), (unsigned long)(t_ns % 1000));
        UART_SendString(tekst);
        Nowa_Linia();
    }
    Stop_T1();

    // srednia: N_sr = suma / 10, T_sr [ns] = N_sr * 1000 / fzeg = suma * 100 / fzeg
    t_ns = suma * 100 / f_mhz;
    sprintf(tekst, "Sredni okres z 10 pomiarow: T = %lu.%03lu us (srednio N = %lu.%lu)",
            (unsigned long)(t_ns / 1000), (unsigned long)(t_ns % 1000),
            (unsigned long)(suma / 10), (unsigned long)(suma % 10));
    UART_SendString(tekst);
    Nowa_Linia();
}

// [nowe] caly pomiar - instrukcja S albo mikrowylacznik uS1 (pkt 3.8 - 3.12)
void Pomiar(void)
{
    if (nr_konfiguracji < 0)
    {
        UART_SendString_P(PSTR("Nie wybrano konfiguracji - wybierz ja instrukcja F..V albo mikrowylacznikami uS3, uS4."));
        Nowa_Linia();
        return;
    }

    stan = POMIAR;                        // led1 mruga, led2 swieci (przerwanie, czesc 3)
    pokaz_kod = 1;                        // w czasie pomiaru na wyswietlaczu kod konfiguracji
    Pokaz_Wyswietlacz();

    UART_SendString("Rozpoczynam ");      // pkt 3.8, np. "Rozpoczynam pomiar czestotliwosci,
    Wyslij_Opis(nr_konfiguracji);         //               czas pomiaru 1s."
    UART_SendString(".");
    Nowa_Linia();

    if (konf_rodzaj[nr_konfiguracji] == CZESTOTLIWOSC) Pomiar_Czestotliwosci();
    if (konf_rodzaj[nr_konfiguracji] == ZDARZENIA)     Liczenie_Zdarzen();
    if (konf_rodzaj[nr_konfiguracji] == OKRES)         Pomiar_Okresu();

    UART_SendString("Pomiar zakonczony"); // pkt 3.9
    Nowa_Linia();

    stan = PO_POMIARZE;                   // pkt 3.10: led1 swieci, led2 zgaszona
    pokaz_kod = 0;                        // pkt 3.11: - - - -
    Pokaz_Wyswietlacz();
    Wyczysc_Odbior();
    Komunikat_Startowy();                 // pkt 3.12: komunikat z pkt 3.1, czekamy na kolejny pomiar
}


/* ====================================================================
   czesc 8 - obsluga terminala i mikrowylacznikow
   ==================================================================== */

// [nowe] instrukcje z terminala - jedna instrukcja to jeden znak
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
        if (nr >= 0)                      // F, G, H, L, M, N, T, U, V - wybor konfiguracji
        {
            Ustaw_Konfiguracje(nr);
        }
        else if (znak == 'S')             // start pomiaru
        {
            Pomiar();
        }
        else if (znak == 'Z')             // zapis konfiguracji w eeprom
        {
            Zapisz_Konfiguracje();
        }
        else                              // kazdy inny znak (tez male litery) - bledna instrukcja
        {
            UART_SendString_P(LISTA_INSTRUKCJI);   // lista poprawnych instrukcji (pkt 3.4)
        }
    }
}

// [nowe] mikrowylaczniki (pkt 3.6) - sprawdzane tylko poza pomiarem, bo w czasie pomiaru
// program jest w funkcji Pomiar(). dzieki temu uS3 i uS4 dzialaja tylko w czasie konfiguracji.
// akcja jest wykonywana po puszczeniu mikrowylacznika
void Obsluga_Przyciskow(void)
{
    if (Is_Button_Pressed(PD2) == 1)      // uS1 - uruchomienie pomiaru
    {
        Czekaj_Na_Puszczenie(PD2);
        Pomiar();
    }
    if (Is_Button_Pressed(PD3) == 1)      // uS2 - zapis konfiguracji w pamieci nieulotnej
    {
        Czekaj_Na_Puszczenie(PD3);
        Zapisz_Konfiguracje();
    }
    if (Is_Button_Pressed(PD4) == 1)      // uS3 - rodzaj pomiaru
    {
        Czekaj_Na_Puszczenie(PD4);
        Zmien_Rodzaj();
    }
    if (Is_Button_Pressed(PD5) == 1)      // uS4 - czas pomiaru albo zegar
    {
        Czekaj_Na_Puszczenie(PD5);
        Zmien_Wariant();
    }
    // uS5 (pd6) - w programie nic nie robimy: uS5 jest polaczony z wejsciem f/L/T
    // (nozki T1 i ICP1), wiec kazde wcisniecie samo podaje zbocze na licznik T1
}


/* ====================================================================
   czesc 9 - main: przygotowanie plytki i petla glowna
   ==================================================================== */

int main()
{
    // ----- 1. przygotowanie mikrokontrolera -----

    // [zad. 1] program wgrywamy przez and-load (bootloader). po bootloaderze ustawiamy
    // wektory przerwan na poczatek pamieci programu - inaczej przerwania moglyby
    // nie dzialac (najpierw bit ivce, zaraz potem 0 - tak wymaga atmega32)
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
                            // wyjsciem jest tylko pd7 (led3). pd2..pd6 to mikrowylaczniki uS1..uS5,
                            // a pd6 to tez wejscie ICP1 - musza byc wejsciami.
                            // pd0 (rxd) obsluguje sam uart
    PORTD = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v, wylaczenie swiecenia led3
                            // (podciaganie jest potrzebne mikrowylacznikom i wejsciu ICP1)

    DDRB  = 0b11111101;  	// [szablon] pb2..pb7 wyjscia (cyfry 1..4, led1, led2), pb1 wejscie -
                            // pb1 to wejscie T1 licznika (generator albo uS5)
    PORTB = 0b11111111;     // [szablon] podciagniecie linii portu do 5v (wszystko zgaszone,
                            // pb1 podciagniete - bez generatora linia f/L/T ma stan 1)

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

    // ----- 5. komunikat startowy (pkt 3.1) i zapisana konfiguracja -----
    // [zmienione] w szablonie byl napis z liczba minut - u nas komunikat z instrukcji
    Komunikat_Startowy();
    Wczytaj_Konfiguracje();              // konfiguracja z eeprom (jesli byla zapisana)

    // ----- 6. start timera2 i przerwan -----
    stan = KONFIGURACJA;                 // pkt 3.2 i 3.3
    pokaz_kod = 0;                       // na poczatku - - - -
    Pokaz_Wyswietlacz();
    Timer2_init();                       // timer2 zaczyna liczyc (czesc 3)
    sei();                               // [wyklad] sei() wlacza przerwania -
                                         // od teraz co 1 ms dziala ISR(TIMER2_COMP_vect)

    // ----- 7. petla glowna - powtarza sie bez konca -----
    // [zmienione] w szablonie w petli byl test przyciskow (zapalanie diod),
    // u nas sa tu wlasciwe zadania programu - kazde w osobnej funkcji
    while(1)
    {
        Obsluga_Terminala();             // instrukcje z terminala (czesc 8)
        Obsluga_Przyciskow();            // mikrowylaczniki uS1..uS4 (czesc 8)
    }
}
