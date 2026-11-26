/*  Szablon do wstepnego uruchomienia plytki EVB i testowania polaczen
    data aktualizacji pracy 2026-10-16

    ====================================================================
    przetworniki inteligentne - zadanie projektowe nr 2
    "inteligentny, mikroprocesorowy rejestrator napiecia"
    grupa izi ip 2.3, zespol nr 2: kropyva, lipsha, paukov
    ====================================================================

    etap 1 z 5: punkty 3.1 i 3.2 instrukcji
    - po uruchomieniu program jest w trybie oczekiwania na sygnal z pc (pkt 3.1)
    - w trybie oczekiwania na wszystkich 4 wyswietlaczach swieci tylko
      segment srodkowy "g", czyli widac: - - - -  (pkt 3.1)
    - sygnalem startu jest litera "B" wyslana z terminala - tylko duza litera,
      male "b" nie uruchamia rejestratora (pkt 3.2)
    - w etapie 1 po odebraniu "B" program potwierdza start w terminalu
      i wraca do oczekiwania - konfiguracja (pkt 3.3.1) bedzie w etapie 2

    plan kolejnych etapow:
      etap 2 - konfiguracja z terminala: liczba powtorzen serii (3-11), seria kanalow
               (0, 1, 3, 7, najwyzej 9), czas miedzy pomiarami (2-4 s co 0,25 s),
               kontrola zakresu, cyfry 1-3 na wyswietlaczu, podsumowanie ustawien
      etap 3 - przetwornik ac: napiecie odniesienia avcc, pomiar na wybranym kanale,
               napiecie z 3 miejscami po przecinku (bez liczb rzeczywistych)
      etap 4 - seria pomiarow: odstepy czasu, numer pomiaru, kanal, czas od startu,
               numer serii i pomiaru na wyswietlaczu (pkt 3.3.2)
      etap 5 - koniec rejestracji, komunikat i powrot do oczekiwania (pkt 3.3.3)

    terminal: 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu

    budowa programu (od gory do dolu, jak "uporzadkowana struktura kodu" z wykladu):
      czesc 1 - ustawienia, tablice i zmienne
      czesc 2 - funkcje z szablonu prowadzacego (uart)
      czesc 3 - timer1 i przerwanie co 1 ms (wyswietlacz)
      czesc 4 - wyswietlacz i komunikaty w terminalu
      czesc 5 - znaki z terminala (sygnal startu "B")
      czesc 6 - main: przygotowanie plytki i petla glowna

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
#include <avr/io.h>           // [szablon] nazwy rejestrow mikrokontrolera (PORTB, DDRB, UDR ...)
#include <util/delay.h>       // [szablon] funkcja _delay_ms() - czekanie podana liczbe milisekund
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] funkcja sprintf() - zamiana liczby na tekst
#include <avr/interrupt.h>    // [zad. 1] przerwania: ISR(), sei() - [wyklad] przerwania

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon] wzor na predkosc uart

char tekst[40];      // [zmienione] w szablonie bylo: char min_liczba [2];
                     // u nas bufor na napisy do terminala - 40 znakow
                     // (w szablonie byla tez zmienna "int minuty" - w zadaniu 2 jej nie potrzebujemy)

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

// [nowe] znaki dla wyswietlacza
// kolejnosc bitow: dp a b c d e f g (tak jak w szablonie)
// segment swieci, gdy jego bit = 0, i jest zgaszony, gdy bit = 1
// segment "g" to ostatni bit, wiec tylko on = 0 -> 0b11111110
// (wzory cyfr 0..9 dodamy w etapie 2 - beda potrzebne do cyfr 1-3 i numerow serii)
#define ZNAK_G      0b11111110   // swieci tylko segment srodkowy "g" (kreska -)
#define ZNAK_PUSTY  0b11111111   // nic nie swieci (wszystkie bity = 1)

// [zad. 1] zmienne, ktorych uzywa przerwanie (czesc 3).
// slowo "volatile" mowi kompilatorowi: ta zmienna moze sie zmienic "sama"
// (w przerwaniu), wiec za kazdym razem czytaj ja z pamieci
volatile unsigned char wyswietlacz[4];   // co ma swiecic na cyfrach 1, 2, 3, 4
volatile unsigned char nr_cyfry = 0;     // ktora cyfra swieci teraz: 0 = cyfra 1, ... 3 = cyfra 4

// [nowe] stan pracy rejestratora
// w etapie 1 jest tylko stan 0 (oczekiwanie). kolejne stany dojda w nastepnych etapach:
// 1 = konfiguracja (etap 2), 2 = pomiary (etap 4)
int stan = 0;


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
// (w etapie 4 ten sam timer bedzie tez odmierzal czas miedzy pomiarami)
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
// multipleksowanie wyswietlacza - [wyklad] "wyswietlacz led - tryb multipleksowania":
// segmenty wszystkich cyfr sa polaczone razem, wiec zapalamy zawsze tylko jedna cyfre,
// a co 1 ms przechodzimy do nastepnej. wszystkie 4 cyfry sa odswiezane co 4 ms,
// czyli 250 razy na sekunde (na wykladzie: wystarczy minimum 25 razy na sekunde),
// dlatego oko widzi wszystkie cyfry naraz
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
}


/* ====================================================================
   czesc 4 - wyswietlacz i komunikaty w terminalu
   ==================================================================== */

// [nowe] ustala, co ma byc na wyswietlaczu
// samo zapalanie cyfr robi przerwanie - tutaj tylko wpisujemy wzory do tablicy wyswietlacz[]
void Pokaz_Wyswietlacz(void)
{
    if (stan == 0)                        // tryb oczekiwania (pkt 3.1):
    {
        wyswietlacz[0] = ZNAK_G;          // cyfra 1: -
        wyswietlacz[1] = ZNAK_G;          // cyfra 2: -
        wyswietlacz[2] = ZNAK_G;          // cyfra 3: -
        wyswietlacz[3] = ZNAK_G;          // cyfra 4: -
    }
    // kolejne stany (konfiguracja, pomiary) dojda w nastepnych etapach
}

// [zad. 1] przejscie do nowej linii w terminalu
// to dokladnie te dwie instrukcje z szablonu: UART_TxChar(10);UART_TxChar(13);
// (znak 10 = nowa linia, znak 13 = powrot na poczatek linii)
void Nowa_Linia(void)
{
    UART_TxChar(10);
    UART_TxChar(13);
}

// [nowe] komunikat o trybie oczekiwania - wysylamy go po starcie programu
// i po kazdym odebraniu sygnalu startu (bo w etapie 1 wracamy do oczekiwania)
void Komunikat_Oczekiwania(void)
{
    UART_SendString("tryb oczekiwania - wyslij duza litere B, aby uruchomic rejestrator");
    Nowa_Linia();
}


/* ====================================================================
   czesc 5 - znaki z terminala (sygnal startu "B")
   ==================================================================== */

// [nowe] obsluga znakow z terminala (pkt 3.1 i 3.2 instrukcji)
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
                UART_SendString("konfiguracja (pkt 3.3.1) zostanie dodana w etapie 2");
                Nowa_Linia();
                Komunikat_Oczekiwania();  // w etapie 1 wracamy do oczekiwania
            }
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

    DDRD  = 0b10000000;		// [zmienione] w szablonie bylo 0b11000001. wyjsciem jest tylko pd7 (led3).
                            // pd6 to przycisk s5, wiec musi byc wejsciem - jako wyjscie przy
                            // wcisnieciu s5 bylo by zwarcie do masy. pd0 (rxd) obsluguje sam uart
    PORTD = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v, wylaczenie swiecenia led3

    DDRB  = 0b11111101;  	// [szablon] pb2..pb7 wyjscia (cyfry 1..4, led1, led2), pb1 wejscie
    PORTB = 0b11111111;     // [szablon] podciagniecie linii portu do 5v (wszystko zgaszone)

    // [nowe] portu a nie ruszamy: po resecie wszystkie jego linie sa wejsciami bez podciagania.
    // tak ma zostac, bo port a to wejscia przetwornika ac (kanaly 0..7), do ktorych sa
    // podlaczone potencjometry pot1 i pot2, vcc i masa - podciaganie zaklocalo by pomiar (etap 3)

    // ----- 3. terminal -----
    UART_init(9600); 		// [szablon] konfiguracja szybkosci transmisji danych
    UCSRB = UCSRB & ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [zad. 1] wylaczamy przerwania
                            // od uart (gdyby zostawil je bootloader) - znaki z terminala
                            // sprawdzamy sami w petli glownej (funkcja Obsluga_Terminala)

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
        Obsluga_Terminala();             // 2. znaki z terminala - czekamy na "B" (czesc 5)
    }
}
