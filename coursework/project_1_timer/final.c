/*
    ====================================================================
    przetworniki inteligentne - zadanie projektowe nr 1
    "aplikacja do zdalnego pomiaru czasu i generowania impulsow
    synchronizacyjnych" (timer / synchronizator)
    grupa izi ip 2.3, zespol nr 2: kropyva, lipsha, paukov
    ====================================================================

    co robi program (w skrocie):
    - odmierza czas 5, 10, 35 albo 42 minuty, do przodu albo do tylu
    - czas liczymy krokami po 250 ms (4 kroki = 1 sekunda)
    - led1 mruga co 1 sekunde, led2 zmienia stan co 1 minute
    - wyswietlacz: cyfry 1 i 2 = wybrany interwal (np. 35),
      cyfra 4 = stan pracy: P = praca, r = liczenie do tylu, II = pauza, o = stop
    - terminal: co sekunde czas ("2min 42sek") i komunikaty (np. "S1 - Pauza")
    - koniec pomiaru: komunikat w terminalu i mruganie diody led3
      (maksimum = 3 sygnaly, zero = 5 sygnalow, koniec przyciskiem s5 = 1 sygnal)

    sterowanie:
      s1 krotko        - start / pauza / dalej
      s3 krotko        - kierunek liczenia: do przodu / do tylu
      s3 dlugo (1 s)   - nastepny interwal 5 -> 10 -> 35 -> 42 (tylko gdy stop)
      s5 dlugo (1 s)   - koniec pomiaru
      terminal (9600 bit/s): 1 = 5 min, 2 = 10 min, 3 = 35 min, 4 = 42 min,
                             s = start/pauza, k = kierunek, e = koniec

    budowa programu (od gory do dolu, jak "uporzadkowana struktura kodu" z wykladu):
      czesc 1 - ustawienia, tablice i zmienne
      czesc 2 - funkcje z szablonu prowadzacego (uart, przycisk)
      czesc 3 - timer1 i przerwanie co 1 ms (wyswietlacz + odliczanie 250 ms)
      czesc 4 - wyswietlacz i terminal
      czesc 5 - odmierzanie czasu, koniec pomiaru, sygnalizacja led3
      czesc 6 - przyciski i znaki z terminala
      czesc 7 - main: przygotowanie plytki i petla glowna

    oznaczenia w komentarzach:
      [szablon]   - wziete z pliku MMI_p1.c prowadzacego bez zmian
      [zmienione] - z szablonu, ale zmienione (obok jest napisane dlaczego)
      [nowe]      - dopisane przez nas do zadania
      [wyklad]    - zrobione tak, jak pokazano na wykladzie
*/


/* ====================================================================
   czesc 1 - ustawienia, tablice i zmienne
   ==================================================================== */

#define F_CPU 16000000UL      // [szablon] kwarc 16 mhz = 16 milionow taktow zegara na sekunde
#include <avr/io.h>           // [szablon] nazwy rejestrow mikrokontrolera (PORTB, DDRB, PIND ...)
#include <util/delay.h>       // [szablon] funkcja _delay_ms() - czekanie podana liczbe milisekund
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] funkcja sprintf() - zamiana liczby na tekst
#include <avr/interrupt.h>    // [nowe] przerwania: ISR(), sei(), cli() - [wyklad] przerwania

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon] wzor na predkosc uart

int minuty;          // [szablon] u nas: wybrany interwal w minutach (5, 10, 35 albo 42)
char tekst[40];      // [zmienione] w szablonie bylo: char min_liczba [2];
                     // sprintf dopisuje na koncu jeszcze znak 0 (koniec napisu),
                     // wiec 2 znaki to za malo - dlatego tablica ma 40 znakow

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

// [nowe] wzory cyfr 0..9 dla wyswietlacza
// kolejnosc bitow: dp a b c d e f g (tak jak w szablonie)
// segment swieci, gdy jego bit = 0, i jest zgaszony, gdy bit = 1
// przyklad: cyfra 1 to segmenty b i c -> bity b i c = 0, reszta = 1 -> 0b11001111
// [wyklad] te same wzory sa w przykladzie "wyswietlacz led - tryb multipleksowania"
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

// [nowe] znaki stanu pracy na 4 cyfrze (pkt 10 instrukcji) - zrobione tak samo jak cyfry
#define ZNAK_P      0b10011000   // P  = praca             (swieca: a b e f g)
#define ZNAK_r      0b11111010   // r  = liczenie do tylu  (swieca: e g)
#define ZNAK_II     0b11001001   // II = pauza             (swieca: b c e f - dwie pionowe kreski)
#define ZNAK_o      0b11100010   // o  = stop              (swieca: c d e g)
#define ZNAK_PUSTY  0b11111111   // nic nie swieci         (wszystkie bity = 1)

// [nowe] zmienne, ktorych uzywa przerwanie (czesc 3) i reszta programu.
// slowo "volatile" mowi kompilatorowi: ta zmienna moze sie zmienic "sama"
// (w przerwaniu), wiec za kazdym razem czytaj ja z pamieci
volatile unsigned char wyswietlacz[4];   // co ma swiecic na cyfrach 1, 2, 3, 4
volatile unsigned char nr_cyfry = 0;     // ktora cyfra swieci teraz: 0 = cyfra 1, ... 3 = cyfra 4
volatile unsigned int  licznik_ms = 0;   // liczy milisekundy od 0 do 250
volatile unsigned char kroki = 0;        // ile razy minelo 250 ms (odbiera to petla glowna)

// [nowe] zmienne programu
int stan = 0;        // stan pracy: 0 = stop, 1 = praca, 2 = pauza
int wstecz = 0;      // kierunek liczenia: 0 = do przodu, 1 = do tylu
int cwiartki = 0;    // zmierzony czas w krokach po 250 ms (4 kroki = 1 s, 240 krokow = 1 min)
int led2 = 0;        // stan diody led2: 0 = zgaszona, 1 = swieci


/* ====================================================================
   czesc 2 - funkcje z szablonu prowadzacego
   ==================================================================== */

// [szablon] konfiguracja uart (polaczenie z terminalem)
// rxen = wlaczenie odbioru, txen = wlaczenie nadawania, ucsz0 + ucsz1 = 8 bitow danych,
// UBRRL i UBRRH = predkosc transmisji liczona wzorem BAUD_PRESCALE (dla 9600 wychodzi 103)
// do protokolu: 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu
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

// [szablon] funkcja obslugi przycisku
// przycisk zwiera linie do masy, wiec wcisniety przycisk daje 0, puszczony daje 1.
// jesli widzimy 0, czekamy 20 ms i sprawdzamy jeszcze raz - to jest eliminacja
// drgan stykow (styki przycisku przez chwile "skacza"). zwraca 1 = wcisniety, 0 = nie
// do protokolu: eliminacja drgan stykow 20 ms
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

// [nowe] czeka, az puscimy przycisk, i mierzy, jak dlugo byl trzymany.
// pomysl z szablonu: w Is_Button_Pressed jest zakomentowana linijka
// while(!(PIND & (1 << pin)));  czyli "czekaj, dopoki przycisk jest wcisniety".
// my w tej petli dodatkowo liczymy czas: co 10 ms dodajemy 1,
// wiec wynik 100 oznacza 1 sekunde trzymania (100 x 10 ms = 1000 ms)
// do protokolu: dlugie wcisniecie = co najmniej 1000 ms
int Czas_Wcisniecia(uint8_t pin)
{
    int czas = 0;                       // na poczatku 0

    while (!(PIND & (1 << pin)))        // dopoki przycisk jest wcisniety (daje 0)
    {
        _delay_ms(10);                  // czekamy 10 ms
        czas = czas + 1;                // i dodajemy 1 do licznika
    }
    _delay_ms(20);                      // drgania stykow przy puszczeniu przycisku
    return czas;                        // np. 100 = trzymalismy 1 sekunde
}


/* ====================================================================
   czesc 3 - timer1 i przerwanie co 1 ms
   ==================================================================== */

// [nowe] ustawienie timera1, zeby co 1 ms zglaszal przerwanie
// timer1 to licznik wbudowany w mikrokontroler - sam liczy impulsy zegara,
// nawet gdy program robi cos innego.
// zegar 16 mhz jest za szybki, wiec dzielimy go przez 64 (to jest preskaler):
//     16 000 000 / 64 = 250 000 impulsow na sekunde  ->  250 impulsow na 1 ms
// timer liczy od 0 w gore. gdy dojdzie do wartosci OCR1A = 249, minelo dokladnie
// 250 impulsow (0, 1, 2 ... 249), czyli 1 ms. wtedy timer sam wraca do 0 (tryb ctc)
// i zglasza przerwanie TIMER1_COMPA
// [wyklad] "lista przerwan mikrokontrolera atmega32": wektor nr 8, TIMER1 COMPA
// do protokolu: timer1 w trybie ctc, preskaler 64, OCR1A = 249, przerwanie co 1 ms
void Timer_init(void)
{
    TCCR1A = 0;                                          // zwykla praca timera (bez pwm)
    OCR1A = 249;                                         // timer liczy od 0 do 249 = 1 ms
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);   // wgm12 = tryb ctc (po 249 wraca do 0)
                                                         // cs11 + cs10 = preskaler 64
                                                         // od tej chwili timer liczy
    TIMSK = (1 << OCIE1A);                               // pozwalamy na przerwanie TIMER1_COMPA
}

// [nowe] przerwanie od timera1 - ta funkcja wykonuje sie sama, co 1 ms
// [wyklad] przerwania: funkcja ISR(nazwa_vect) { ... } - tak samo jak ISR(INT0_vect) na wykladzie
// robi dwie rzeczy:
// 1) multipleksowanie wyswietlacza - [wyklad] "wyswietlacz led - tryb multipleksowania":
//    segmenty wszystkich cyfr sa polaczone razem, wiec zapalamy zawsze tylko jedna cyfre,
//    a co 1 ms przechodzimy do nastepnej. wszystkie 4 cyfry sa odswiezane co 4 ms,
//    czyli 250 razy na sekunde (na wykladzie: wystarczy minimum 25 razy na sekunde),
//    dlatego oko widzi wszystkie cyfry naraz.
//    na wykladzie zmiana cyfry byla w petli z _delay_ms(5) - u nas robi to przerwanie,
//    bo w tym czasie program obsluguje tez terminal i przyciski, a wyswietlacz nie moze mrugac
// 2) odmierzanie czasu - liczymy milisekundy i co 250 ms dodajemy 1 do zmiennej "kroki"
// do protokolu: wyswietlacz - 1 ms na cyfre, caly wyswietlacz co 4 ms
ISR(TIMER1_COMPA_vect)
{
    // ----- 1) wyswietlacz -----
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

    // ----- 2) odmierzanie czasu -----
    licznik_ms = licznik_ms + 1;          // minela kolejna milisekunda
    if (licznik_ms == 250)                // minelo 250 ms
    {
        licznik_ms = 0;                   // liczymy milisekundy od nowa
        kroki = kroki + 1;                // zapisujemy: minal jeden krok 250 ms
    }                                     // (petla glowna to odbierze w funkcji Licz_Czas)
}


/* ====================================================================
   czesc 4 - wyswietlacz i terminal
   ==================================================================== */

// [nowe] ustala, co ma byc na wyswietlaczu (pkt 9 i 10 instrukcji)
// samo zapalanie cyfr robi przerwanie - tutaj tylko wpisujemy wzory do tablicy wyswietlacz[]
void Pokaz_Wyswietlacz(void)
{
    int dziesiatki = minuty / 10;         // np. 35 / 10 = 3 (dzielenie calkowite, bez reszty)
    int jednosci   = minuty % 10;         // np. 35 % 10 = 5 (% to reszta z dzielenia)

    wyswietlacz[0] = cyfry[dziesiatki];   // cyfra 1: dziesiatki interwalu (np. 3)
    wyswietlacz[1] = cyfry[jednosci];     // cyfra 2: jednosci interwalu (np. 5)
    wyswietlacz[2] = ZNAK_PUSTY;          // cyfra 3: nic nie swieci

    // cyfra 4: znak stanu pracy (pkt 10)
    if (stan == 0)                 wyswietlacz[3] = ZNAK_o;    // stop
    if (stan == 1 && wstecz == 0)  wyswietlacz[3] = ZNAK_P;    // praca, liczymy do przodu
    if (stan == 1 && wstecz == 1)  wyswietlacz[3] = ZNAK_r;    // praca, liczymy do tylu
    if (stan == 2)                 wyswietlacz[3] = ZNAK_II;   // pauza
}

// [nowe] przejscie do nowej linii w terminalu
// to dokladnie te dwie instrukcje z szablonu: UART_TxChar(10);UART_TxChar(13);
// (znak 10 = nowa linia, znak 13 = powrot na poczatek linii)
// zrobione jako funkcja, bo uzywamy tego w wielu miejscach
void Nowa_Linia(void)
{
    UART_TxChar(10);
    UART_TxChar(13);
}

// [nowe] wysyla do terminala czas w formacie "2min 42sek" (pkt 11 i 12 instrukcji)
// tak jak w szablonie: sprintf zamienia liczby na tekst, UART_SendString wysyla tekst
void Wyslij_Czas(void)
{
    int sekundy = cwiartki / 4;           // 4 kroki po 250 ms = 1 sekunda
    int ile_minut = sekundy / 60;         // pelne minuty, np. 162 s / 60 = 2
    int ile_sekund = sekundy % 60;        // reszta sekund, np. 162 s % 60 = 42

    sprintf(tekst, "%dmin %dsek", ile_minut, ile_sekund);   // np. tekst = "2min 42sek"
    UART_SendString(tekst);               // wysylamy tekst
    Nowa_Linia();                         // i przechodzimy do nowej linii
}

// [nowe] wypisuje w terminalu wybrany interwal i kierunek
// (instrukcja: "wybor konfiguracji powinien byc prezentowany w terminalu")
void Wyslij_Konfiguracje(void)
{
    sprintf(tekst, "interwal: %d min, kierunek: ", minuty);   // np. "interwal: 35 min, kierunek: "
    UART_SendString(tekst);
    if (wstecz == 0) UART_SendString("do przodu");
    if (wstecz == 1) UART_SendString("do tylu");
    Nowa_Linia();
}


/* ====================================================================
   czesc 5 - odmierzanie czasu, koniec pomiaru, sygnalizacja led3
   ==================================================================== */

// [nowe] sygnalizacja konca pomiaru dioda led3 (pkt 13, 14, 15 instrukcji)
// jeden sygnal = led3 swieci 1 s, potem 1 s przerwy
// led3 swieci przy 0 - widac to w szablonie: PORTD = 0b01111111 "zaswiecenie led3"
// w tym czasie wyswietlacz dalej swieci, bo zapala go przerwanie, a nie ta funkcja
// (gdyby zamiast led3 byl brzeczyk, ktory dziala przy 1, trzeba zamienic miejscami & i |)
void Sygnal(int ile)
{
    int i;

    for (i = 0; i < ile; i++)             // powtarzamy "ile" razy
    {
        PORTD = PORTD & ~(1 << PD7);      // led3 swieci (pd7 = 0)    [wyklad] PORTB = PORTB & ~(1 << 1)
        _delay_ms(1000);                  // przez 1 sekunde
        PORTD = PORTD | (1 << PD7);       // led3 zgaszona (pd7 = 1)  [wyklad] PORTB = PORTB | (1 << 1)
        _delay_ms(1000);                  // 1 sekunda przerwy
    }
}

// [nowe] koniec pomiaru (pkt 13 i 16 instrukcji)
// powod = tekst, dlaczego pomiar sie skonczyl; ile_sygnalow = ile razy mrugnie led3
void Koniec(char *powod, int ile_sygnalow)
{
    stan = 0;                             // stan: stop
    PORTB = PORTB | (1 << PB6);           // gasimy led1 (pb6 = 1)
    Pokaz_Wyswietlacz();                  // na wyswietlaczu od razu znak "o"

    UART_SendString(powod);               // np. "Koniec pomiaru - osiagnieto maksimum"
    Nowa_Linia();
    UART_SendString("zmierzony czas: ");  // i zmierzony czas
    Wyslij_Czas();

    Sygnal(ile_sygnalow);                 // led3 mruga 3, 5 albo 1 raz

    UART_SendString("gotowy do kolejnego pomiaru, ");   // pkt 16: mozna mierzyc od nowa
    Wyslij_Konfiguracje();
}

// [nowe] jeden krok czasu = 250 ms (pkt 1, 2, 3 i 4 instrukcji)
void Jeden_Krok(void)
{
    // 1. przesuwamy czas o jeden krok
    if (wstecz == 0)                      // liczymy do przodu
    {
        cwiartki = cwiartki + 1;
    }
    if (wstecz == 1 && cwiartki > 0)      // liczymy do tylu (ponizej zera nie schodzimy)
    {
        cwiartki = cwiartki - 1;
    }

    // 2. czy minela pelna sekunda? (4 kroki po 250 ms; cwiartki % 4 == 0 -> dzieli sie przez 4)
    if (cwiartki % 4 == 0)
    {
        PORTB = PORTB & ~(1 << PB6);      // led1 zapalona (pkt 2) - zgasnie w nastepnym kroku
        Wyslij_Czas();                    // co sekunde czas do terminala (pkt 11, 12)

        // 3. czy minela pelna minuta? (240 krokow po 250 ms = 60 s)
        if (cwiartki % 240 == 0)
        {
            if (led2 == 0)                // led2 zmienia stan co minute (pkt 3)
            {
                led2 = 1;
                PORTB = PORTB & ~(1 << PB7);   // led2 swieci (pb7 = 0)
            }
            else
            {
                led2 = 0;
                PORTB = PORTB | (1 << PB7);    // led2 zgaszona (pb7 = 1)
            }
        }
    }
    else
    {
        PORTB = PORTB | (1 << PB6);       // to nie jest pelna sekunda -> led1 zgaszona
    }                                     // (led1 swieci przez 250 ms raz na sekunde = mruga)

    // 4. czy pomiar sie skonczyl?
    if (wstecz == 0 && cwiartki >= minuty * 240)        // do przodu: doszlismy do maksimum (pkt 14)
    {
        Koniec("Koniec pomiaru - osiagnieto maksimum", 3);
    }
    else if (wstecz == 1 && cwiartki == 0)              // do tylu: doszlismy do zera (pkt 15)
    {
        Koniec("Koniec pomiaru - osiagnieto minimum", 5);
    }
}

// [nowe] odbiera kroki po 250 ms, ktore odliczylo przerwanie, i wykonuje je po kolei
// dlaczego tak: program czasem czeka (np. az puscimy przycisk albo az skonczy sie sygnal),
// a timer w tym czasie liczy dalej - wiec krokow moze sie uzbierac kilka.
// dzieki temu zaden krok sie nie gubi i czas jest dokladny
// do protokolu: rozdzielczosc pomiaru 250 ms (pkt 4)
void Licz_Czas(void)
{
    unsigned char ile;
    unsigned char i;

    cli();                                // na chwile wylaczamy przerwania, zeby przerwanie
    ile = kroki;                          // nie zmienilo zmiennej "kroki" w trakcie odczytu
    kroki = 0;                            // zabieramy wszystkie uzbierane kroki i zerujemy licznik
    sei();                                // wlaczamy przerwania z powrotem

    for (i = 0; i < ile; i++)             // dla kazdego uzbieranego kroku
    {
        if (stan == 1)                    // czas leci tylko w stanie "praca"
        {                                 // (w stopie i w pauzie kroki sa pomijane)
            Jeden_Krok();
        }
    }
}


/* ====================================================================
   czesc 6 - przyciski i znaki z terminala
   ==================================================================== */

// [nowe] s1: start / pauza / dalej (pkt 6 instrukcji)
// skad = kto to wywolal: "S1" (przycisk) albo "terminal" (znak s) - to idzie do komunikatu
void Akcja_S1(char *skad)
{
    UART_SendString(skad);                // np. "S1"

    if (stan == 0)                        // byl stop -> START
    {
        if (wstecz == 0) cwiartki = 0;                 // do przodu liczymy od zera
        if (wstecz == 1) cwiartki = minuty * 240;      // do tylu od pelnego interwalu (1 min = 240 krokow)
                                                       // do protokolu: wstecz start od pelnego interwalu
        led2 = 0;
        PORTB = PORTB | (1 << PB7);       // na starcie led2 zgaszona

        cli();                            // zerujemy liczniki przerwania (przerwania na chwile
        licznik_ms = 0;                   // wylaczone), zeby pierwszy krok byl rowno 250 ms po starcie
        kroki = 0;
        sei();

        stan = 1;                         // stan: praca
        UART_SendString(" - Start, ");    // komunikat, np. "S1 - Start, interwal: 5 min, ..."
        Wyslij_Konfiguracje();
    }
    else if (stan == 1)                   // byla praca -> PAUZA
    {
        stan = 2;                         // stan: pauza
        UART_SendString(" - Pauza, czas: ");   // komunikat, np. "S1 - Pauza, czas: 2min 42sek"
        Wyslij_Czas();
    }
    else                                  // byla pauza -> DALEJ
    {
        stan = 1;                         // stan: praca
        UART_SendString(" - Dalej");
        Nowa_Linia();
    }
}

// [nowe] s3 krotko: zmiana kierunku liczenia (pkt 7 instrukcji)
void Akcja_S3(char *skad)
{
    if (wstecz == 0)                      // bylo "do przodu" ...
    {
        wstecz = 1;                       // ... teraz "do tylu"
    }
    else                                  // bylo "do tylu" ...
    {
        wstecz = 0;                       // ... teraz "do przodu"
    }

    UART_SendString(skad);                // komunikat, np. "S3 - Kierunek: do tylu"
    if (wstecz == 1) UART_SendString(" - Kierunek: do tylu");
    if (wstecz == 0) UART_SendString(" - Kierunek: do przodu");
    Nowa_Linia();
}

// [nowe] s5 dlugo: koniec pomiaru (pkt 8 instrukcji)
void Akcja_S5(char *skad)
{
    UART_SendString(skad);

    if (stan == 0)                        // nie ma pomiaru - nie ma czego konczyc
    {
        UART_SendString(" - nie ma pomiaru");
        Nowa_Linia();
    }
    else                                  // jest pomiar (praca albo pauza) -> konczymy
    {
        UART_SendString(" - Koniec pomiaru");
        Nowa_Linia();
        Koniec("pomiar zakonczony przyciskiem", 1);   // przy koncu przyciskiem 1 sygnal led3
    }
}

// [nowe] nastepny interwal po kolei: 5 -> 10 -> 35 -> 42 -> 5 ...
void Nastepny_Interwal(void)
{
    if (minuty == 5)       minuty = 10;
    else if (minuty == 10) minuty = 35;
    else if (minuty == 35) minuty = 42;
    else                   minuty = 5;
}

// [nowe] obsluga przyciskow s1, s3 i s5 (pkt 5, 6, 7, 8 instrukcji)
// sprawdzanie wcisniecia - funkcja Is_Button_Pressed z szablonu (tak jak w petli szablonu)
// do protokolu: s3 krotko = kierunek, s3 przytrzymany 1 s = zmiana interwalu (tylko w stopie)
void Obsluga_Przyciskow(void)
{
    int czas;                             // jak dlugo przycisk byl trzymany (100 = 1 s)

    // ----- s1 (pd2): start / pauza / dalej -----
    if (Is_Button_Pressed(PD2)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s1
    {
        Akcja_S1("S1");                   // dzialamy od razu po wcisnieciu
        Czas_Wcisniecia(PD2);             // czekamy az puscimy, zeby jedno wcisniecie = jedna akcja
    }

    // ----- s3 (pd4): krotko = kierunek, dlugo = nastepny interwal -----
    if (Is_Button_Pressed(PD4)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s3
    {
        czas = Czas_Wcisniecia(PD4);      // czekamy az puscimy i sprawdzamy, jak dlugo trzymalismy

        if (czas < 100)                   // krocej niz 1 s -> zmiana kierunku
        {
            Licz_Czas();                  // najpierw doliczamy czas, ktory minal przy trzymaniu
            Akcja_S3("S3");
        }
        else                              // 1 s albo dluzej -> nastepny interwal
        {
            if (stan == 0)                // interwal zmieniamy tylko w stopie
            {
                Nastepny_Interwal();
                UART_SendString("S3 dlugo - wybrano ");
                Wyslij_Konfiguracje();
            }
            else
            {
                UART_SendString("S3 dlugo - interwal mozna zmienic tylko w stopie");
                Nowa_Linia();
            }
        }
    }

    // ----- s5 (pd6): przytrzymany 1 s = koniec pomiaru -----
    if (Is_Button_Pressed(PD6)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s5
    {
        czas = Czas_Wcisniecia(PD6);

        if (czas >= 100)                  // trzymany co najmniej 1 s -> koniec pomiaru
        {
            Akcja_S5("S5");
        }
        else                              // za krotko - tylko podpowiedz
        {
            UART_SendString("S5 - trzeba przytrzymac 1 s");
            Nowa_Linia();
        }
    }
}

// [nowe] obsluga znakow z terminala
// (instrukcja: wybor interwalu ma byc mozliwy przyciskiem s3 i z terminala)
// UCSRA & (1 << RXC) - flaga "przyszedl nowy znak" (rxc = receive complete, odbior zakonczony)
// do protokolu (komendy terminala): 1 = 5 min, 2 = 10 min, 3 = 35 min, 4 = 42 min,
//                                   s = start/pauza, k = kierunek, e = koniec pomiaru
void Obsluga_Terminala(void)
{
    char znak;

    if (UCSRA & (1 << RXC))               // czy przyszedl nowy znak z terminala?
    {
        znak = UDR;                       // tak - odczytujemy go z rejestru UDR

        // ----- 1, 2, 3, 4 = wybor interwalu -----
        if (znak == '1' || znak == '2' || znak == '3' || znak == '4')
        {
            if (stan == 0)                // interwal zmieniamy tylko w stopie
            {
                if (znak == '1') minuty = 5;
                if (znak == '2') minuty = 10;
                if (znak == '3') minuty = 35;
                if (znak == '4') minuty = 42;
                UART_SendString("terminal - wybrano ");
                Wyslij_Konfiguracje();
            }
            else
            {
                UART_SendString("terminal - interwal mozna zmienic tylko w stopie");
                Nowa_Linia();
            }
        }

        // ----- s, k, e = to samo co przyciski -----
        if (znak == 's')                  // s = jak przycisk s1
        {
            Akcja_S1("terminal");
        }
        if (znak == 'k')                  // k = jak krotkie s3
        {
            Licz_Czas();
            Akcja_S3("terminal");
        }
        if (znak == 'e')                  // e = jak dlugie s5
        {
            Akcja_S5("terminal");
        }
    }
}


/* ====================================================================
   czesc 7 - main: przygotowanie plytki i petla glowna
   ==================================================================== */

int main()
{
    // ----- 1. przygotowanie mikrokontrolera -----

    // [nowe] program wgrywamy przez and-load (bootloader). po bootloaderze ustawiamy
    // wektory przerwan na poczatek pamieci programu - inaczej przerwanie od timera
    // moglo by nie dzialac (najpierw bit ivce, zaraz potem 0 - tak wymaga atmega32)
    GICR = (1 << IVCE);
    GICR = 0;

    // [nowe] wylaczamy jtag - jtag zajmuje piny pc2..pc5, a tam sa segmenty e, d, c, b.
    // bit jtd trzeba wpisac 2 razy pod rzad (tak jest w dokumentacji atmega32)
    // do protokolu: jtag wylaczony programowo (bit jtd)
    MCUCSR = MCUCSR | (1 << JTD);
    MCUCSR = MCUCSR | (1 << JTD);

    // ----- 2. porty - [wyklad] DDR = kierunek (1 = wyjscie), PORT = stan linii -----
    DDRC  = 0b11111111;		// [szablon] konfiguracja linii portu c jako wyjscia (segmenty a..g, dp)
    PORTC = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v (1 = segment zgaszony)

    DDRD  = 0b10000000;		// [zmienione] w szablonie bylo 0b11000001. u nas wyjsciem jest tylko
                            // pd7 (led3). pd6 to przycisk s5, wiec musi byc wejsciem - jako wyjscie
                            // przy wcisnieciu s5 bylo by zwarcie do masy. pd0 (rxd) obsluguje sam uart
    PORTD = 0b11111111; 	// [szablon] podciagniecie linii portu do 5v (przyciski: puszczony = 1,
                            // wcisniety = 0), wylaczenie swiecenia led3

    DDRB  = 0b11111101;  	// [szablon] pb2..pb7 wyjscia (cyfry 1..4, led1, led2), pb1 wejscie
    PORTB = 0b11111111;     // [szablon] podciagniecie linii portu do 5v (wszystko zgaszone)

    // do protokolu (polaczenia, rysunek 1): segmenty pc7..pc0 = dp a b c d e f g,
    // cyfry 1..4 = pb2..pb5, led1 = pb6, led2 = pb7, led3 = pd7,
    // s1 = pd2, s3 = pd4, s5 = pd6. segmenty, cyfry i diody swieca przy 0

    // ----- 3. terminal -----
    UART_init(9600); 		// [szablon] konfiguracja szybkosci transmisji danych
    UCSRB = UCSRB & ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [nowe] wylaczamy przerwania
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

    PORTB = 0b11111111;     // [nowe] po tescie gasimy wszystko
    PORTC = 0b11111111;
    PORTD = 0b11111111;

    // ----- 5. [szablon] napis startowy w terminalu -----
    minuty = 5;                          // [szablon] na start interwal 5 min
    sprintf(tekst,"%2d",minuty);         // [zmienione] konwersja liczby minut w ciag znakow
                                         // (tekst zamiast min_liczba - patrz czesc 1)
    UART_SendString(tekst);              // [szablon] wyslanie utworzonego ciagu znakow
    UART_SendString("min ");             // [szablon] dodanie ciagu "min"
    UART_TxChar(10);UART_TxChar(13);     // [szablon] dodanie znaku konca linii, przejscie do kolejnej

    // [nowe] krotka pomoc w terminalu
    UART_SendString("timer / synchronizator - zadanie projektowe nr 1");
    Nowa_Linia();
    UART_SendString("S1 - start/pauza, S3 - kierunek, S3 dlugo - interwal, S5 dlugo - koniec");
    Nowa_Linia();
    UART_SendString("terminal: 1=5min 2=10min 3=35min 4=42min s=start/pauza k=kierunek e=koniec");
    Nowa_Linia();
    Wyslij_Konfiguracje();               // np. "interwal: 5 min, kierunek: do przodu"

    // ----- 6. start timera i przerwan -----
    Timer_init();                        // timer1 zaczyna liczyc (czesc 3)
    sei();                               // [wyklad] sei() wlacza przerwania -
                                         // od teraz co 1 ms dziala ISR(TIMER1_COMPA_vect)

    // ----- 7. petla glowna - powtarza sie bez konca -----
    // [zmienione] w szablonie w petli byl test przyciskow (zapalanie diod),
    // u nas sa tu wlasciwe zadania programu - kazde w osobnej funkcji
    while(1)
    {
        Licz_Czas();                     // 1. czas: wykonujemy uzbierane kroki po 250 ms (czesc 5)
        Pokaz_Wyswietlacz();             // 2. wyswietlacz: wpisujemy, co ma swiecic (czesc 4)
        Obsluga_Przyciskow();            // 3. przyciski s1, s3, s5 (czesc 6)
        Obsluga_Terminala();             // 4. znaki z terminala (czesc 6)
    }
}
