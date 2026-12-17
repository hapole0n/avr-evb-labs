/*
    ====================================================================
    przetworniki inteligentne - zadanie projektowe nr 3
    "inteligentny uklad licznikowy"
    grupa izi ip 2.3, zespol: kropyva, lipsha, paukov
    ====================================================================

    co robi program (punkty instrukcji):
    - po starcie: "Inteligentny uklad licznikowy, oczekuje na instrukcje."     (3.1)
    - konfiguracja: led1 swieci, led2 mruga 1 hz, wyswietlacz - - - -          (3.2, 3.3)
    - bledna instrukcja -> lista poprawnych (tylko duze litery z listy)        (3.4)
    - instrukcje z terminala                                                   (3.5):
        F, G, H - pomiar czestotliwosci, czas pomiaru 1 s, 2 s, 5 s
        L, M, N - liczenie zdarzen, czas pomiaru 10 s, 30 s, 60 s
        T, U, V - pomiar okresu, zegar 16 MHz, 8 MHz, 1 MHz
        S - start pomiaru, Z - zapis konfiguracji w pamieci eeprom
    - mikrowylaczniki                                                          (3.6):
        uS1 - start, uS2 - zapis, uS3 - rodzaj pomiaru, uS4 - czas albo zegar,
        uS5 - impulsy testowe (sprzetowo: uS5 jest na linii wejscia f/L/T)
    - kod konfiguracji na wyswietlaczu: C-01 ... O-01                          (3.7)
    - pomiar (S albo uS1): led1 mruga, led2 swieci, 10 pomiarow i srednia
      (czestotliwosc, okres) albo co sekunde suma zdarzen                      (3.8)
    - koniec: "Pomiar zakonczony", led1 swieci, led2 zgaszona, - - - -
      i znowu komunikat z pkt 3.1                                              (3.9 - 3.12)

    liczniki: timer1 (licznik T1) - wlasciwy pomiar,
              timer2 - przerwanie co 1 ms (wyswietlacz, diody, czas pomiaru)
    polaczenia (rysunek 1): segmenty pc7..pc0 = dp a b c d e f g, cyfry 1..4 = pb2..pb5,
      led1 = pb6, led2 = pb7 (swieca przy 0), uS1..uS5 = pd2..pd6 (wcisniety = 0),
      wejscie f/L/T = pb1 (T1, nozka 2) i pd6 (ICP1, nozka 20)
    terminal: 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu

    oznaczenia: [szablon] - z pliku MMI_p1.c prowadzacego, [zmienione] - z szablonu,
    ale zmienione, [nowe] - dopisane przez nas, [wyklad] - jak na wykladzie,
    [zad. 1], [zad. 2] - z naszych zadan projektowych nr 1 i 2
*/


/* ===== czesc 1 - ustawienia, tablice i zmienne ===== */

#define F_CPU 16000000UL      // [szablon] kwarc 16 mhz
#include <avr/io.h>           // [szablon] nazwy rejestrow (PORTB, TCCR1B, ICR1 ...)
#include <util/delay.h>       // [szablon] _delay_ms()
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] (sprintf nie uzywamy - liczby wysylamy sami, mniej pamieci)
#include <avr/interrupt.h>    // [zad. 1] przerwania: ISR(), sei(), cli()
#include <avr/pgmspace.h>     // [nowe] napisy w pamieci programu: PSTR(), pgm_read_byte()
#include <avr/eeprom.h>       // [nowe] pamiec nieulotna: eeprom_read_byte(), eeprom_write_byte()

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon]

// [nowe] wyslanie stalego napisu do terminala. napis jest tylko w pamieci programu (flash),
// a nie w ram (atmega32 ma 2 kb ram) - patrz funkcja UART_SendString_P w czesci 2
#define WYSLIJ(napis) UART_SendString_P(PSTR(napis))

char array[]={0b00000000};   // [szablon] wszystkie segmenty swieca (segment swieci przy 0)
char Carray[]={0b01111111,0b10111110,0b11011100,0b11101000};   // [szablon] (nie uzywamy -
                             // na naszej plytce cyfry 1..4 sa podlaczone do pb2..pb5)

// [zad. 1] wzory cyfr 0..9, bity: dp a b c d e f g, segment swieci przy 0
unsigned char cyfry[10] = {0b10000001, 0b11001111, 0b10010010, 0b10000110, 0b11001100,
                           0b10100100, 0b10100000, 0b10001111, 0b10000000, 0b10000100};
#define ZNAK_G 0b11111110    // [zad. 2] swieci tylko segment g (kreska -)

// [nowe] tabela konfiguracji z instrukcji (pkt 3.4, 3.5, 3.7):
//   wiersz:   0     1     2     3     4     5     6     7     8
//   znak:     F     G     H     L     M     N     T     U     V
//   kod:     C-01  C-02  C-05  L-10  L-30  L-60  O-16  O-08  O-01
// wiersze ida trojkami, wiec rodzaj pomiaru = wiersz / 3, a wariant = wiersz % 3
#define CZESTOTLIWOSC  0
#define ZDARZENIA      1
#define OKRES          2
char konf_znak[9] = {'F', 'G', 'H', 'L', 'M', 'N', 'T', 'U', 'V'};
unsigned char konf_liczba[9] = {1, 2, 5, 10, 30, 60, 16, 8, 1};   // czas [s] albo zegar [MHz]
char litera[3] = {'C', 'L', 'O'};                                  // litera kodu dla rodzaju
unsigned char znak_litery[3] = {0b10110001, 0b11110001, 0b10000001};   // C, L, O na wyswietlaczu

int nr_konfiguracji = -1;            // wybrany wiersz tabeli 0..8, -1 = brak
unsigned char nowa_konfiguracja = 0; // 1 = ustawiona, ale jeszcze nie zapisana (pkt 3.5)

#define ZNACZNIK 0xA5   // [nowe] eeprom: bajt 0 = 0xA5 (zapisal nasz program), bajt 1 = wiersz tabeli

// [nowe] stan pracy - od niego zaleza diody (czesc 3)
#define KONFIGURACJA 0  // led1 swieci, led2 mruga (pkt 3.2)
#define POMIAR       1  // led1 mruga, led2 swieci (pkt 3.8)
#define PO_POMIARZE  2  // led1 swieci, led2 zgaszona (pkt 3.10)
volatile unsigned char stan = KONFIGURACJA;

// [zad. 1] zmienne przerwania timera2 ("volatile" - zmieniaja sie w przerwaniu)
volatile unsigned char wyswietlacz[4];       // co swieci na cyfrach 1..4
volatile unsigned char nr_cyfry = 0;         // ktora cyfra swieci teraz (0..3)
volatile unsigned int  licznik_mrugania = 0; // ms od ostatniej zmiany migajacej diody
volatile unsigned char mruganie = 0;         // 1 / 0 - zmienia sie co 500 ms (1 hz)
volatile unsigned long czas_ms = 0;          // [zad. 2] ms od uruchomienia

// [nowe] bramka czasowa (czestotliwosc, zdarzenia): start i stop licznika T1 robi przerwanie
volatile unsigned char bramka_start = 0;     // 1 = wystartuj T1 w najblizszej ms
volatile unsigned char bramka_trwa = 0;      // 1 = T1 wlasnie liczy
volatile unsigned int  bramka_dlugosc = 0;   // czas pomiaru w ms
volatile unsigned int  bramka_ms = 0;        // ms od startu T1
volatile unsigned int  ms_sekundy = 0;       // ms w biezacej sekundzie
volatile unsigned int  sekundy = 0;          // pelne sekundy od startu T1
volatile unsigned char nowa_sekunda = 0;     // 1 = minela kolejna sekunda
volatile unsigned long zdarzenia = 0;        // zbocza od startu do konca ostatniej sekundy

// [nowe] licznik T1 - przepelnienia i pomiar okresu (czesc 4)
volatile unsigned long przepelnienia_t1 = 0; // ile razy T1 przeszedl z 65535 na 0
volatile unsigned char pierwsze_zbocze = 1;  // 1 = czekamy na poczatek okresu
volatile unsigned long poprzednie_zbocze = 0;// chwila poprzedniego zbocza (impulsy zegara)
volatile unsigned long okres_impulsy = 0;    // zmierzony okres (impulsy zegara)
volatile unsigned char okres_gotowy = 0;     // 1 = jest nowy wynik


/* ===== czesc 2 - funkcje z szablonu i pomocnicze ===== */

// [szablon] konfiguracja uart
void UART_init(long USART_BAUDRATE)
{
	UCSRB |= (1 << RXEN) | (1 << TXEN);/* Turn on transmission and reception */
	UCSRC |= (1 << URSEL) | (1 << UCSZ0) | (1 << UCSZ1);/* Use 8-bit character sizes */
	UBRRL = BAUD_PRESCALE;		/* Load lower 8-bits of the baud rate value */
	UBRRH = (BAUD_PRESCALE >> 8);	/* Load upper 8-bits*/
}

// [szablon] wyslanie jednego znaku
void UART_TxChar(char ch)
{
	while (! (UCSRA & (1<<UDRE)));	/* Wait for empty transmit buffer*/
	UDR = ch ;
}

// [szablon] wyslanie napisu z ram
void UART_SendString(char *str)
{
	unsigned char j=0;

	while (str[j]!=0)		/* Send string till null */
	{
		UART_TxChar(str[j]);
		j++;
	}
}

// [szablon] sprawdzenie mikrowylacznika (wcisniety = 0), po 20 ms jeszcze raz - drgania stykow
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

// [nowe] czekanie na puszczenie mikrowylacznika - jedno wcisniecie = jedna akcja
void Czekaj_Na_Puszczenie(uint8_t pin)
{
    while (!(PIND & (1 << pin)))
    {
    }
    _delay_ms(20);
}

// [nowe] wyslanie napisu z pamieci programu (flash), znak po znaku
void UART_SendString_P(const char *str)
{
    char znak = pgm_read_byte(str);

    while (znak != 0)
    {
        UART_TxChar(znak);
        str++;
        znak = pgm_read_byte(str);
    }
}

// [zad. 1] nowa linia - te dwa znaki co w szablonie: UART_TxChar(10);UART_TxChar(13);
void Nowa_Linia(void)
{
    UART_TxChar(10);
    UART_TxChar(13);
}

// [nowe] wyslanie liczby jako tekstu (zamiast sprintf - zajmuje duzo mniej pamieci).
// cyfry odcinamy od konca: liczba % 10 = ostatnia cyfra, liczba / 10 = reszta liczby,
// a potem wysylamy je w odwrotnej kolejnosci. min_cyfr = ile cyfr co najmniej
// (brakujace zera z przodu), np. Wyslij_Liczbe(5, 2) -> "05"
void Wyslij_Liczbe(unsigned long liczba, unsigned char min_cyfr)
{
    char cyfra[10];
    unsigned char ile = 0;

    do
    {
        cyfra[ile] = '0' + liczba % 10;
        liczba = liczba / 10;
        ile++;
    } while (liczba > 0 || ile < min_cyfr);

    while (ile > 0)
    {
        ile--;
        UART_TxChar(cyfra[ile]);
    }
}

// [nowe] liczba z kropka, np. Wyslij_Ulamek(1000, 5, 1) -> "1000.5"
void Wyslij_Ulamek(unsigned long calosc, unsigned long ulamek, unsigned char miejsca)
{
    Wyslij_Liczbe(calosc, 1);
    UART_TxChar('.');
    Wyslij_Liczbe(ulamek, miejsca);
}

// [zad. 2] wyrzucenie znakow, ktore przyszly z terminala w czasie pomiaru
void Wyczysc_Odbior(void)
{
    char smiec;

    while (UCSRA & (1 << RXC))
    {
        smiec = UDR;
        if (smiec == 0) { }       // (znaku nigdzie nie uzywamy)
    }
}


/* ===== czesc 3 - timer2 i przerwanie co 1 ms ===== */

// [zmienione] w zadaniach 1 i 2 przerwanie co 1 ms dawal timer1, ale tu timer1 mierzy
// (licznik T1), wiec 1 ms daje timer2 (instrukcja: "czas pomiaru generowany np. drugim
// licznikiem"): 16 000 000 / 64 = 250 000 impulsow na s -> 250 na 1 ms, czyli OCR2 = 249,
// tryb ctc. [wyklad] lista przerwan atmega32: wektor nr 5, TIMER2 COMP
void Timer2_init(void)
{
    OCR2 = 249;                              // liczy od 0 do 249 = 1 ms
    TCCR2 = (1 << WGM21) | (1 << CS22);      // tryb ctc, preskaler 64 (dla timera2 to bit cs22)
    TIMSK = (1 << OCIE2);                    // przerwanie TIMER2_COMP
}

// [nowe] stan licznika T1 jako liczba 32-bitowa: przepelnienia * 65536 + TCNT1.
// gdy T1 wlasnie sie przepelnil, a przerwanie TIMER1_OVF jeszcze sie nie wykonalo
// (flaga TOV1 = 1, TCNT1 male), to przepelnienie doliczamy tutaj
unsigned long Stan_T1(void)
{
    unsigned int tcnt = TCNT1;
    unsigned long przep = przepelnienia_t1;

    if ((TIFR & (1 << TOV1)) && tcnt < 0x8000)
    {
        przep = przep + 1;
    }
    return (przep << 16) + tcnt;             // << 16 to to samo co * 65536
}

// [zad. 1] przerwanie co 1 ms - [wyklad] ISR(nazwa_vect) { ... }
ISR(TIMER2_COMP_vect)
{
    // 1) [wyklad] multipleksowanie wyswietlacza: co 1 ms swieci nastepna cyfra
    PORTB = PORTB | 0b00111100;              // gasimy cyfry 1..4 (pb2..pb5 = 1)
    PORTC = wyswietlacz[nr_cyfry];           // segmenty tej cyfry
    PORTB = PORTB & ~(1 << (nr_cyfry + 2));  // zapalamy cyfre: nr 0 -> pb2, ... nr 3 -> pb5
    nr_cyfry = nr_cyfry + 1;
    if (nr_cyfry == 4) nr_cyfry = 0;

    // 2) [zad. 2] licznik milisekund
    czas_ms = czas_ms + 1;

    // 3) [nowe] bramka czasowa - T1 startuje i staje zawsze w tym samym miejscu przerwania,
    //    wiec liczy dokladnie bramka_dlugosc ms
    if (bramka_start == 1)
    {
        TCNT1 = 0;
        przepelnienia_t1 = 0;
        TIFR = (1 << TOV1);                  // kasujemy stara flage przepelnienia
        TCCR1B = (1 << CS12) | (1 << CS11);  // T1 liczy zbocza opadajace z nozki T1 (pb1)
        bramka_ms = 0;
        ms_sekundy = 0;
        sekundy = 0;
        bramka_start = 0;
        bramka_trwa = 1;
    }
    else if (bramka_trwa == 1)
    {
        bramka_ms = bramka_ms + 1;
        if (bramka_ms >= bramka_dlugosc)     // koniec czasu pomiaru - stop T1
        {
            TCCR1B = 0;
            bramka_trwa = 0;
        }
        ms_sekundy = ms_sekundy + 1;
        if (ms_sekundy == 1000)              // minela pelna sekunda -
        {
            ms_sekundy = 0;
            sekundy = sekundy + 1;
            zdarzenia = Stan_T1();           // - suma zboczy do tej chwili
            nowa_sekunda = 1;
        }
    }

    // 4) [nowe] diody led1 (pb6) i led2 (pb7), swieca przy 0; mruganie 500 ms / 500 ms = 1 hz.
    //    diody sa na porcie b razem z cyframi, dlatego ustawia je tylko przerwanie
    licznik_mrugania = licznik_mrugania + 1;
    if (licznik_mrugania >= 500)
    {
        licznik_mrugania = 0;
        mruganie = !mruganie;
    }
    if (stan == KONFIGURACJA)                // pkt 3.2: led1 swieci, led2 mruga
    {
        PORTB = PORTB & 0b10111111;
        if (mruganie == 1) PORTB = PORTB & 0b01111111;
        else               PORTB = PORTB | 0b10000000;
    }
    if (stan == POMIAR)                      // pkt 3.8: led1 mruga, led2 swieci
    {
        if (mruganie == 1) PORTB = PORTB & 0b10111111;
        else               PORTB = PORTB | 0b01000000;
        PORTB = PORTB & 0b01111111;
    }
    if (stan == PO_POMIARZE)                 // pkt 3.10: led1 swieci, led2 zgaszona
    {
        PORTB = PORTB & 0b10111111;
        PORTB = PORTB | 0b10000000;
    }
}


/* ===== czesc 4 - licznik T1: przepelnienie i przechwycenie ===== */

// [nowe] T1 przeszedl z 65535 na 0 - [wyklad] wektor nr 10, TIMER1 OVF
ISR(TIMER1_OVF_vect)
{
    przepelnienia_t1 = przepelnienia_t1 + 1;
}

// [nowe] pomiar okresu: przy zboczu opadajacym na ICP1 (pd6) uklad przechwytywania SAM
// przepisuje TCNT1 do ICR1. okres = roznica chwil dwoch kolejnych zboczy, czyli liczba
// impulsow zegara w jednym okresie sygnalu - [wyklad] wektor nr 7, TIMER1 CAPT
ISR(TIMER1_CAPT_vect)
{
    unsigned int icr = ICR1;
    unsigned long przep = przepelnienia_t1;
    unsigned long chwila;

    if ((TIFR & (1 << TOV1)) && icr < 0x8000)   // przepelnienie przed zboczem (jak w Stan_T1)
    {
        przep = przep + 1;
    }
    chwila = (przep << 16) + icr;

    if (pierwsze_zbocze == 1)                // poczatek okresu
    {
        poprzednie_zbocze = chwila;
        pierwsze_zbocze = 0;
    }
    else                                     // koniec okresu
    {
        okres_impulsy = chwila - poprzednie_zbocze;
        okres_gotowy = 1;
        TIMSK = TIMSK & ~(1 << TICIE1);      // jeden okres na raz
    }
}


/* ===== czesc 5 - wyswietlacz i komunikaty ===== */

// [nowe] kod = 0 albo brak konfiguracji: - - - - (pkt 3.3, 3.11), kod = 1: np. C-01 (pkt 3.7)
void Pokaz_Wyswietlacz(unsigned char kod)
{
    if (kod == 0 || nr_konfiguracji < 0)
    {
        wyswietlacz[0] = ZNAK_G;
        wyswietlacz[1] = ZNAK_G;
        wyswietlacz[2] = ZNAK_G;
        wyswietlacz[3] = ZNAK_G;
    }
    else
    {
        wyswietlacz[0] = znak_litery[nr_konfiguracji / 3];          // C, L albo O
        wyswietlacz[1] = ZNAK_G;                                     // -
        wyswietlacz[2] = cyfry[konf_liczba[nr_konfiguracji] / 10];   // dziesiatki
        wyswietlacz[3] = cyfry[konf_liczba[nr_konfiguracji] % 10];   // jednosci
    }
}

// [nowe] pkt 3.1 i 3.12
void Komunikat_Startowy(void)
{
    WYSLIJ("Inteligentny uklad licznikowy, oczekuje na instrukcje.");
    Nowa_Linia();
}

// [nowe] opis konfiguracji slowami z instrukcji, np. "pomiar czestotliwosci, czas pomiaru 1s"
void Wyslij_Opis(int nr)
{
    if (nr / 3 == CZESTOTLIWOSC) WYSLIJ("pomiar czestotliwosci, czas pomiaru ");
    if (nr / 3 == ZDARZENIA)     WYSLIJ("liczenie zdarzen, czas pomiaru ");
    if (nr / 3 == OKRES)         WYSLIJ("pomiar okresu, czestotliwosc sygnalu zegarowego ");
    Wyslij_Liczbe(konf_liczba[nr], 1);
    if (nr / 3 == OKRES) WYSLIJ(" MHz");
    else                 WYSLIJ("s");
}

// [nowe] znak i kod konfiguracji, np. "F (C-01)"
void Wyslij_Kod(int nr)
{
    UART_TxChar(konf_znak[nr]);
    WYSLIJ(" (");
    UART_TxChar(litera[nr / 3]);
    UART_TxChar('-');
    Wyslij_Liczbe(konf_liczba[nr], 2);
    UART_TxChar(')');
}

// [nowe] lista poprawnych instrukcji (pkt 3.4) - linie F..V skladamy z tabeli konfiguracji
void Lista_Instrukcji(void)
{
    int i;

    WYSLIJ("Niepoprawna instrukcja, przekaz znak z podanej listy:\n\r\n\rS - start pomiaru,\n\r");
    for (i = 0; i < 9; i++)
    {
        if (i % 3 == 0) Nowa_Linia();        // pusta linia przed kazdym rodzajem pomiaru
        UART_TxChar(konf_znak[i]);
        WYSLIJ(" - ");
        Wyslij_Opis(i);
        WYSLIJ(",\n\r");
    }
    WYSLIJ("\n\rZ - zapis nowoustawionej konfiguracji w nieulotnej pamieci mikrokontrolera\n\r");
}


/* ===== czesc 6 - konfiguracja i pamiec eeprom (pkt 3.5 - 3.7) ===== */

// [nowe] numer wiersza tabeli dla litery albo -1
int Szukaj_Konfiguracji(char znak)
{
    int i;

    for (i = 0; i < 9; i++)
    {
        if (konf_znak[i] == znak) return i;
    }
    return -1;
}

// [nowe] nowa konfiguracja - z terminala (F..V) albo uS3 / uS4
void Ustaw_Konfiguracje(int nr)
{
    nr_konfiguracji = nr;
    nowa_konfiguracja = 1;
    stan = KONFIGURACJA;
    Pokaz_Wyswietlacz(1);                    // kod na wyswietlaczu (pkt 3.7)

    WYSLIJ("Ustawiono konfiguracje ");
    Wyslij_Kod(nr);
    WYSLIJ(": ");
    Wyslij_Opis(nr);
    Nowa_Linia();
}

// [nowe] zapis w eeprom - Z albo uS2 (pkt 3.5). eeprom zostaje po wylaczeniu zasilania
void Zapisz_Konfiguracje(void)
{
    if (nowa_konfiguracja == 0 || nr_konfiguracji < 0)
    {
        WYSLIJ("Zapisu nie dokonano poniewaz nie ustawiono nowej konfiguracji.");
        Nowa_Linia();
        return;
    }
    eeprom_write_byte((uint8_t *) 1, nr_konfiguracji);   // wiersz tabeli
    eeprom_write_byte((uint8_t *) 0, ZNACZNIK);          // znacznik
    nowa_konfiguracja = 0;

    WYSLIJ("Zapisano konfiguracje ");
    Wyslij_Kod(nr_konfiguracji);
    WYSLIJ(" w nieulotnej pamieci mikrokontrolera (eeprom).");
    Nowa_Linia();
}

// [nowe] odczyt z eeprom po starcie (czysta eeprom ma 0xFF - znacznik sie nie zgadza)
void Wczytaj_Konfiguracje(void)
{
    unsigned char nr;

    if (eeprom_read_byte((uint8_t *) 0) == ZNACZNIK)
    {
        nr = eeprom_read_byte((uint8_t *) 1);
        if (nr < 9)
        {
            nr_konfiguracji = nr;
            WYSLIJ("Konfiguracja z pamieci nieulotnej: ");
            Wyslij_Kod(nr);
            WYSLIJ(": ");
            Wyslij_Opis(nr);
            Nowa_Linia();
        }
    }
}

// [nowe] uS3: rodzaj pomiaru - zdarzenia -> okres -> czestotliwosc -> zdarzenia ...
// (rodzaj = wiersz / 3, nastepny = rodzaj + 1, po 2 jest 0; zawsze pierwszy wariant)
void Zmien_Rodzaj(void)
{
    int rodzaj;

    if (nr_konfiguracji < 0)
    {
        Ustaw_Konfiguracje(3);               // nic nie wybrano - zaczynamy od L-10
        return;
    }
    rodzaj = nr_konfiguracji / 3 + 1;
    if (rodzaj == 3) rodzaj = 0;
    Ustaw_Konfiguracje(rodzaj * 3);
}

// [nowe] uS4: nastepny wariant tego samego rodzaju (1/2/5 s, 10/30/60 s, 16/8/1 MHz)
void Zmien_Wariant(void)
{
    int wariant;

    if (nr_konfiguracji < 0)
    {
        WYSLIJ("Najpierw wybierz rodzaj pomiaru (uS3 albo instrukcja z terminala).");
        Nowa_Linia();
        return;
    }
    wariant = nr_konfiguracji % 3 + 1;
    if (wariant == 3) wariant = 0;
    Ustaw_Konfiguracje(nr_konfiguracji / 3 * 3 + wariant);
}


/* ===== czesc 7 - pomiary (pkt 3.8 - 3.12) ===== */

// [nowe] T1 bedzie liczyl zbocza z nozki T1 przez "ms" milisekund (start i stop - przerwanie)
void Start_Bramki(unsigned int ms)
{
    cli();
    TCCR1A = 0;
    TCCR1B = 0;
    bramka_dlugosc = ms;
    nowa_sekunda = 0;
    zdarzenia = 0;
    TIMSK = TIMSK | (1 << TOIE1);            // przerwanie od przepelnienia T1
    bramka_start = 1;
    sei();
}

// [nowe] koniec pracy T1
void Stop_T1(void)
{
    cli();
    TCCR1B = 0;
    TIMSK = TIMSK & ~((1 << TOIE1) | (1 << TICIE1));
    bramka_start = 0;
    bramka_trwa = 0;
    sei();
}

// [nowe] "Pomiar  1: " - numer wyrownany do dwoch znakow
void Wyslij_Numer(int i)
{
    WYSLIJ("Pomiar ");
    if (i < 10) UART_TxChar(' ');
    Wyslij_Liczbe(i, 1);
    WYSLIJ(": N = ");
}

// [nowe] czestotliwosc (F, G, H): f = N / t - liczba zboczy w czasie pomiaru przez czas.
// bez liczb rzeczywistych: f * 10 (jedno miejsce po kropce), srednia * 100 (dwa miejsca)
void Pomiar_Czestotliwosci(void)
{
    unsigned int czas_s = konf_liczba[nr_konfiguracji];  // 1, 2 albo 5 s
    unsigned long n, f10, srednia100;
    unsigned long suma = 0;                  // suma N z 10 pomiarow
    int i;

    for (i = 1; i <= 10; i++)
    {
        Start_Bramki(czas_s * 1000U);
        while (bramka_start == 1 || bramka_trwa == 1)
        {
            Wyczysc_Odbior();                // czekamy na koniec czasu pomiaru
        }
        cli();
        n = zdarzenia;
        sei();
        suma = suma + n;
        f10 = n * 10 / czas_s;

        Wyslij_Numer(i);
        Wyslij_Liczbe(n, 1);
        WYSLIJ(" zmian w czasie ");
        Wyslij_Liczbe(czas_s, 1);
        WYSLIJ(" s, f = ");
        Wyslij_Ulamek(f10 / 10, f10 % 10, 1);
        WYSLIJ(" Hz");
        Nowa_Linia();
    }
    Stop_T1();

    srednia100 = suma * 10 / czas_s;         // (suma / 10) / czas_s * 100
    WYSLIJ("Srednia czestotliwosc z 10 pomiarow: f = ");
    Wyslij_Ulamek(srednia100 / 100, srednia100 % 100, 2);
    WYSLIJ(" Hz");
    Nowa_Linia();
}

// [nowe] zdarzenia (L, M, N): T1 liczy zbocza przez 10, 30 albo 60 s, co sekunde wynik
void Liczenie_Zdarzen(void)
{
    unsigned int czas_s = konf_liczba[nr_konfiguracji];
    unsigned int sek = 0;
    unsigned long n = 0;

    Start_Bramki(czas_s * 1000U);            // 60 s = 60000 ms - miesci sie w unsigned int
    while (sek < czas_s)
    {
        if (nowa_sekunda == 1)
        {
            cli();
            sek = sekundy;
            n = zdarzenia;
            nowa_sekunda = 0;
            sei();
            WYSLIJ("Czas pomiaru: ");
            if (sek < 10) UART_TxChar(' ');
            Wyslij_Liczbe(sek, 1);
            WYSLIJ(" s, liczba zdarzen: ");
            Wyslij_Liczbe(n, 1);
            Nowa_Linia();
        }
        Wyczysc_Odbior();
    }
    Stop_T1();

    WYSLIJ("Wynik: ");
    Wyslij_Liczbe(n, 1);
    WYSLIJ(" zdarzen w czasie ");
    Wyslij_Liczbe(czas_s, 1);
    WYSLIJ(" s");
    Nowa_Linia();
}

// [nowe] okres (T, U, V): T = N / fzeg - liczba impulsow zegara w jednym okresie przez
// czestotliwosc zegara. T1 przy kwarcu 16 MHz ma tylko preskalery 1, 8, 64 ... (16 MHz,
// 2 MHz ...), wiec 8 MHz = impulsy 16 MHz / 2, a 1 MHz = impulsy 2 MHz / 2.
// T w us: czesc calkowita = N / fzeg, trzy cyfry po kropce = (N % fzeg) * 1000 / fzeg.
// 10 pomiarow i srednia; 10 s bez zbocza na ICP1 -> pomiar przerwany
void Pomiar_Okresu(void)
{
    unsigned int f_mhz = konf_liczba[nr_konfiguracji];   // 16, 8 albo 1
    unsigned long n, start, teraz;
    unsigned long suma = 0;                  // suma N z 10 pomiarow
    unsigned long dzielnik = 10UL * f_mhz;   // do sredniej: T_sr = suma / (10 * fzeg)
    int i;

    cli();
    TCCR1A = 0;
    TCNT1 = 0;
    przepelnienia_t1 = 0;
    TIFR = (1 << ICF1) | (1 << TOV1);
    if (f_mhz == 1) TCCR1B = (1 << ICNC1) | (1 << CS11);   // 2 MHz (preskaler 8)
    else            TCCR1B = (1 << ICNC1) | (1 << CS10);   // 16 MHz (preskaler 1)
    // ices1 = 0 - zbocze opadajace, icnc1 = 1 - filtr zaklocen na ICP1
    TIMSK = TIMSK | (1 << TOIE1);
    sei();

    for (i = 1; i <= 10; i++)
    {
        cli();
        pierwsze_zbocze = 1;
        okres_gotowy = 0;
        TIFR = (1 << ICF1);
        TIMSK = TIMSK | (1 << TICIE1);       // czekamy na 2 zbocza
        start = czas_ms;
        sei();

        while (okres_gotowy == 0)
        {
            cli();
            teraz = czas_ms;
            sei();
            if (teraz - start > 10000)       // 10 s bez okresu - brak sygnalu
            {
                Stop_T1();
                WYSLIJ("Brak sygnalu na wejsciu ICP1 (nozka 20) przez 10 s - pomiar przerwany.");
                Nowa_Linia();
                return;
            }
            Wyczysc_Odbior();
        }

        cli();
        n = okres_impulsy;
        sei();
        if (f_mhz != 16) n = n / 2;          // 8 MHz z 16 MHz albo 1 MHz z 2 MHz
        suma = suma + n;

        Wyslij_Numer(i);
        Wyslij_Liczbe(n, 1);
        WYSLIJ(" okresow zegara ");
        Wyslij_Liczbe(f_mhz, 1);
        WYSLIJ(" MHz, T = ");
        Wyslij_Ulamek(n / f_mhz, (n % f_mhz) * 1000 / f_mhz, 3);
        WYSLIJ(" us");
        Nowa_Linia();
    }
    Stop_T1();

    WYSLIJ("Sredni okres z 10 pomiarow: T = ");
    Wyslij_Ulamek(suma / dzielnik, (suma % dzielnik) * 1000 / dzielnik, 3);
    WYSLIJ(" us (srednio N = ");
    Wyslij_Ulamek(suma / 10, suma % 10, 1);
    UART_TxChar(')');
    Nowa_Linia();
}

// [nowe] caly pomiar - S albo uS1 (pkt 3.8 - 3.12)
void Pomiar(void)
{
    if (nr_konfiguracji < 0)
    {
        WYSLIJ("Nie wybrano konfiguracji - wybierz ja instrukcja F..V albo mikrowylacznikami uS3, uS4.");
        Nowa_Linia();
        return;
    }
    stan = POMIAR;                           // led1 mruga, led2 swieci
    Pokaz_Wyswietlacz(1);

    WYSLIJ("Rozpoczynam ");                  // pkt 3.8
    Wyslij_Opis(nr_konfiguracji);
    UART_TxChar('.');
    Nowa_Linia();

    if (nr_konfiguracji / 3 == CZESTOTLIWOSC) Pomiar_Czestotliwosci();
    if (nr_konfiguracji / 3 == ZDARZENIA)     Liczenie_Zdarzen();
    if (nr_konfiguracji / 3 == OKRES)         Pomiar_Okresu();

    WYSLIJ("Pomiar zakonczony");             // pkt 3.9
    Nowa_Linia();
    stan = PO_POMIARZE;                      // pkt 3.10
    Pokaz_Wyswietlacz(0);                    // pkt 3.11
    Wyczysc_Odbior();
    Komunikat_Startowy();                    // pkt 3.12
}


/* ===== czesc 8 - terminal i mikrowylaczniki ===== */

// [nowe] instrukcja = jeden znak; 'F' (70) to nie 'f' (102), wiec male litery sa bledne
void Obsluga_Terminala(void)
{
    char znak;
    int nr;

    if (UCSRA & (1 << RXC))                  // przyszedl znak z terminala
    {
        znak = UDR;
        if (znak == 13 || znak == 10) return;    // enter - pomijamy

        nr = Szukaj_Konfiguracji(znak);
        if (nr >= 0)          Ustaw_Konfiguracje(nr);
        else if (znak == 'S') Pomiar();
        else if (znak == 'Z') Zapisz_Konfiguracje();
        else                  Lista_Instrukcji();   // pkt 3.4
    }
}

// [nowe] mikrowylaczniki (pkt 3.6) - sprawdzane poza pomiarem, akcja po puszczeniu.
// uS5 (pd6) programowo nic nie robi: jest na linii f/L/T, wiec sam podaje zbocza na T1 i ICP1
void Obsluga_Przyciskow(void)
{
    if (Is_Button_Pressed(PD2) == 1) { Czekaj_Na_Puszczenie(PD2); Pomiar(); }               // uS1
    if (Is_Button_Pressed(PD3) == 1) { Czekaj_Na_Puszczenie(PD3); Zapisz_Konfiguracje(); }  // uS2
    if (Is_Button_Pressed(PD4) == 1) { Czekaj_Na_Puszczenie(PD4); Zmien_Rodzaj(); }         // uS3
    if (Is_Button_Pressed(PD5) == 1) { Czekaj_Na_Puszczenie(PD5); Zmien_Wariant(); }        // uS4
}


/* ===== czesc 9 - main ===== */

int main()
{
    // [zad. 1] po bootloaderze and-load wektory przerwan na poczatek pamieci (ivce, potem 0)
    GICR = (1 << IVCE);
    GICR = 0;

    // [zad. 1] wylaczenie jtag (pc2..pc5 = segmenty) - bit jtd 2 razy pod rzad
    MCUCSR = MCUCSR | (1 << JTD);
    MCUCSR = MCUCSR | (1 << JTD);

    // [zad. 1] wylaczamy to, co mogl zostawic bootloader: przerwanie bez ISR resetowaloby
    // mikrokontroler, spi / twi / timery zajelyby linie cyfr, diod i segmentow,
    // a bit pud w SFIOR wylaczylby podciaganie linii mikrowylacznikow
    TIMSK = 0;
    TCCR0 = 0;
    TCCR1A = 0;
    TCCR1B = 0;
    TCCR2 = 0;
    SPCR = 0;
    TWCR = 0;
    ADCSRA = 0;
    ACSR = (1 << ACD);
    EECR = 0;
    SPMCR = 0;
    SFIOR = 0;

    // [wyklad] DDR = kierunek (1 = wyjscie), PORT = stan linii / podciaganie
    DDRC  = 0b11111111;		// [szablon] segmenty - wyjscia
    PORTC = 0b11111111; 	// [szablon] segmenty zgaszone
    DDRD  = 0b10000000;		// [zmienione] (w szablonie 0b11000001) wyjscie tylko pd7 (led3);
                            // pd2..pd6 = uS1..uS5, a pd6 to tez wejscie ICP1
    PORTD = 0b11111111; 	// [szablon] podciaganie (mikrowylaczniki, ICP1), led3 zgaszona
    DDRB  = 0b11111101;  	// [szablon] pb2..pb7 wyjscia, pb1 wejscie (T1)
    PORTB = 0b11111111;     // [szablon] wszystko zgaszone, pb1 podciagniete

    UART_init(9600); 		// [szablon]
    UCSRB = UCSRB & ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [zad. 1] bez przerwan uart

    // [szablon] kontrolne zaswiecenie wszystkich diod
    _delay_ms(1000);
    PORTB = 0b10111111; 	// [szablon] led1
    _delay_ms(1000);
    PORTB = 0b00111111; 	// [szablon] led1 i led2
    _delay_ms(1000);
    PORTC = array[0];		// [szablon] wszystkie segmenty
    PORTB = 0b00000011;		// [szablon] wszystkie cyfry
    _delay_ms(1000);
    PORTD = 0b01111111; 	// [szablon] led3
    _delay_ms(1000);
    PORTB = 0b11111111;     // [zad. 1] gasimy wszystko
    PORTC = 0b11111111;
    PORTD = 0b11111111;

    Komunikat_Startowy();                    // pkt 3.1
    Wczytaj_Konfiguracje();                  // konfiguracja z eeprom (jesli byla)
    stan = KONFIGURACJA;                     // pkt 3.2
    Pokaz_Wyswietlacz(0);                    // pkt 3.3: - - - -
    Timer2_init();
    sei();                                   // [wyklad] od teraz co 1 ms ISR(TIMER2_COMP_vect)

    while(1)
    {
        Obsluga_Terminala();
        Obsluga_Przyciskow();
    }
}
