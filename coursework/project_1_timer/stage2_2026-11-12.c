/*  Szablon do wstepnego uruchomienia plytki EVB i testowania polaczen
    data aktualizacji pracy 2026-10-16

    ------------------------------------------------------------------
    przetworniki inteligentne - zadanie projektowe nr 1
    aplikacja do zdalnego pomiaru czasu i generowania impulsow
    synchronizacyjnych (timer / synchronizator)
    grupa izi ip 2.3: kropyva, lipsha, paukov

    etap 1 (zajecia 05.11.2026): punkty 1-7 instrukcji
      - odmierzanie czasu do przodu i do tylu, krok 250 ms (pkt 1, 4)
      - led1 mruga co 1 s, led2 zmienia stan co 1 min (pkt 2, 3)
      - s1: start / pauza, s3: kierunek liczenia (pkt 5, 6, 7)
    etap 2 (zajecia 12.11.2026): punkty 8-12 instrukcji
      - s5 dlugo = koniec pomiaru (pkt 8)
      - wyswietlacz: interwal + znak stanu p / o / r / ii (pkt 9, 10)
      - terminal: czas "2min 42sek" i komunikaty np. "S1 - Pauza" (pkt 11, 12)
      - wybor interwalu 5/10/35/42 min przyciskiem s3 i z terminala (wstep instrukcji)
    etap 3 (nastepne zajecia): punkty 13-16
      - komunikat o koncu pomiaru i sygnalizacja led3 / brzeczyk
        (3 sygnaly na maksimum, 5 sygnalow na minimum)

    program jest zrobiony na bazie szablonu prowadzacego (MMI_p1.c).
    oznaczenia w komentarzach:
      [szablon]   - wziete z szablonu bez zmian
      [zmienione] - z szablonu, ale zmienione (obok jest napisane dlaczego)
      [nowe]      - dopisane do zadania
      do protokolu: ...  - ta informacja idzie do protokolu

    sterowanie:
      s1 krotko       - start / pauza / dalej
      s3 krotko       - kierunek liczenia: do przodu / do tylu
      s3 dlugo (1 s)  - nastepny interwal 5 -> 10 -> 35 -> 42 min (tylko w stopie)
      s5 dlugo (1 s)  - koniec pomiaru
      terminal: 1 = 5 min, 2 = 10 min, 3 = 35 min, 4 = 42 min,
                s = start/pauza, k = kierunek, e = koniec
    ------------------------------------------------------------------
*/

#define F_CPU 16000000UL      // [szablon] kwarc 16 mhz. do protokolu (sekcja 2): 16 mhz
#include <avr/io.h>           // [szablon]
#include <util/delay.h>       // [szablon] _delay_ms
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] sprintf
#include <avr/interrupt.h>    // [nowe] potrzebne do przerwania od timera (ISR, sei, cli)

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon]

int minuty;          // [szablon] u nas to jest wybrany interwal w minutach (5, 10, 35 albo 42)
char tekst[40];      // [zmienione] w szablonie bylo char min_liczba[2], ale sprintf dopisuje
                     // na koncu jeszcze znak 0 (koniec napisu), wiec 2 znaki to za malo

/* [szablon]
Uklad segmentow w wyswietlaczu
     a
f        b
     g
e        c
     d
           dp
Kolejnosc bitow dpabcdefg
*/

char array[]={0b00000000};   // [szablon] wszystkie segmenty swieca (segment swieci przy 0)

char Carray[]={0b01111111,0b10111110,0b11011100,0b11101000};   // [szablon] tej tablicy nie uzywamy,
                             // cyfry wlaczamy tak jak na rys. 1 instrukcji (cyfry 1..4 = pb2..pb5)

// [nowe] wzory cyfr 0..9 dla wyswietlacza
// kolejnosc bitow dpabcdefg (tak jak w szablonie), 0 = segment swieci, 1 = zgaszony
// przyklad: cyfra 1 to segmenty b i c, wiec tylko te dwa bity sa 0 -> 0b11001111
unsigned char cyfry[10] = {
    0b10000001,   // 0  (a b c d e f)
    0b11001111,   // 1  (b c)
    0b10010010,   // 2  (a b d e g)
    0b10000110,   // 3  (a b c d g)
    0b11001100,   // 4  (b c f g)
    0b10100100,   // 5  (a c d f g)
    0b10100000,   // 6  (a c d e f g)
    0b10001111,   // 7  (a b c)
    0b10000000,   // 8  (wszystkie)
    0b10000100    // 9  (a b c d f g)
};

// [nowe] znaki stanu pracy na 4 cyfrze (pkt 10 instrukcji), zrobione tak samo jak cyfry
#define ZNAK_P      0b10011000   // praca            (a b e f g)
#define ZNAK_r      0b11111010   // liczenie do tylu (e g)
#define ZNAK_II     0b11001001   // pauza            (b c e f - dwie pionowe kreski)
#define ZNAK_o      0b11100010   // stop             (c d e g)
#define ZNAK_PUSTY  0b11111111   // nic nie swieci

// [nowe] zmienne, ktorych uzywa przerwanie - musza byc "volatile",
// zeby program za kazdym razem czytal je z pamieci, a nie ze starej kopii
volatile unsigned char wyswietlacz[4];   // co ma swiecic na cyfrach 1..4
volatile unsigned char nr_cyfry = 0;     // ktora cyfra jest teraz wlaczona (0..3)
volatile unsigned int licznik_ms = 0;    // liczy milisekundy od 0 do 250
volatile unsigned char kroki = 0;        // ile razy minelo 250 ms (odbiera to petla glowna)

// [nowe] zmienne programu
int stan = 0;        // 0 = stop, 1 = praca, 2 = pauza
int wstecz = 0;      // 0 = liczymy do przodu, 1 = liczymy do tylu
int cwiartki = 0;    // zmierzony czas w krokach po 250 ms (4 kroki = 1 s, 240 krokow = 1 min)
int led2 = 0;        // stan diody led2: 0 = zgaszona, 1 = swieci


// [szablon] konfiguracja uart
// do protokolu (sekcja 2): 9600 bit/s, 8 bitow danych, bez parzystosci, 1 bit stopu
void UART_init(long USART_BAUDRATE)
{
    UCSRB |= (1 << RXEN) | (1 << TXEN);/* Turn on transmission and reception */
    UCSRC |= (1 << URSEL) | (1 << UCSZ0) | (1 << UCSZ1);/* Use 8-bit character sizes */
    UBRRL = BAUD_PRESCALE;        /* Load lower 8-bits of the baud rate value */
    UBRRH = (BAUD_PRESCALE >> 8);    /* Load upper 8-bits*/
}

// [szablon] wyslanie jednego znaku
void UART_TxChar(char ch)
{
    while (! (UCSRA & (1<<UDRE)));  /* Wait for empty transmit buffer*/
    UDR = ch ;
}

// [szablon] wyslanie napisu
void UART_SendString(char *str)
{
    unsigned char j=0;

    while (str[j]!=0)        /* Send string till null */
    {
        UART_TxChar(str[j]);
        j++;
    }
}

// [nowe] nowa linia w terminalu - to samo co w szablonie: UART_TxChar(10); UART_TxChar(13);
// zrobione jako funkcja, zeby nie pisac za kazdym razem dwoch linijek
void Nowa_Linia(void)
{
    UART_TxChar(10);
    UART_TxChar(13);
}

// [szablon] funkcja obslugi przycisku
// czeka 20 ms i sprawdza jeszcze raz - to jest eliminacja drgan stykow
// do protokolu (sekcja 4): eliminacja drgan stykow 20 ms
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

// [nowe] mierzy, jak dlugo trzymamy przycisk (w krokach po 10 ms) i czeka az go puscimy
// potrzebne, bo s3 i s5 maja dzialac inaczej przy dlugim wcisnieciu
// 100 krokow po 10 ms = 1 sekunda
// do protokolu (sekcja 4): prog dlugiego wcisniecia 1000 ms
int Czas_Wcisniecia(uint8_t pin)
{
    int czas = 0;

    while (!(PIND & (1 << pin)))    // dopoki przycisk jest wcisniety (wcisniety = 0)
    {
        _delay_ms(10);
        czas++;
    }
    _delay_ms(20);                  // drgania stykow przy puszczeniu
    return czas;
}

// [nowe] ustawienie timera1 tak, zeby przerwanie bylo co 1 ms
// 16 000 000 hz / 64 (preskaler) = 250 000 impulsow na sekunde
// 250 000 / 1000 = 250 impulsow na 1 ms, timer liczy od 0, wiec OCR1A = 249
// do protokolu (sekcja 4): timer1 w trybie ctc, preskaler 64, ocr1a = 249, przerwanie co 1 ms
void Timer_init(void)
{
    TCCR1A = 0;
    OCR1A = 249;                                          // najpierw wartosc porownania,
    TCCR1B = (1 << WGM12) | (1 << CS11) | (1 << CS10);   // potem start: tryb ctc, preskaler 64
    TIMSK = (1 << OCIE1A);                                // wlaczenie przerwania od porownania
}

// [nowe] przerwanie od timera1 - wykonuje sie samo co 1 ms
// robi dwie rzeczy:
// 1) multipleksowanie wyswietlacza: co 1 ms zapala nastepna cyfre.
//    wszystkie 4 cyfry sa zapalane co 4 ms (250 razy na sekunde), dlatego oko nie widzi migania
//    do protokolu (sekcja 4): 1 ms na cyfre, caly wyswietlacz co 4 ms
// 2) odmierza czas: co 250 ms zwieksza zmienna "kroki"
//    do protokolu (sekcja 4): rozdzielczosc pomiaru 250 ms (pkt 4 instrukcji)
ISR(TIMER1_COMPA_vect)
{
    PORTB |= 0b00111100;                  // gasimy wszystkie cyfry (pb2..pb5 = 1, cyfra swieci przy 0)
    PORTC = wyswietlacz[nr_cyfry];        // wystawiamy segmenty dla tej cyfry
    PORTB &= ~(1 << (nr_cyfry + 2));      // zapalamy jedna cyfre: cyfra 1 = pb2, cyfra 2 = pb3 itd.
    nr_cyfry++;
    if (nr_cyfry > 3) nr_cyfry = 0;       // po 4 cyfrze wracamy do 1

    licznik_ms++;
    if (licznik_ms >= 250)                // minelo 250 ms
    {
        licznik_ms = 0;
        kroki++;                          // petla glowna to zobaczy i przesunie czas
    }
}

// [nowe] co ma byc na wyswietlaczu (pkt 9 i 10 instrukcji):
// cyfry 1 i 2 = interwal (np. 35), cyfra 3 = pusta, cyfra 4 = znak stanu pracy
void Pokaz_Wyswietlacz(void)
{
    wyswietlacz[0] = cyfry[minuty / 10];   // dziesiatki, np. 3 z 35
    wyswietlacz[1] = cyfry[minuty % 10];   // jednosci, np. 5 z 35
    wyswietlacz[2] = ZNAK_PUSTY;

    if (stan == 0) wyswietlacz[3] = ZNAK_o;
    if (stan == 1 && wstecz == 0) wyswietlacz[3] = ZNAK_P;
    if (stan == 1 && wstecz == 1) wyswietlacz[3] = ZNAK_r;
    if (stan == 2) wyswietlacz[3] = ZNAK_II;
}

// [nowe] wysyla do terminala czas w formacie "2min 42sek" (pkt 12 instrukcji)
// sprintf tak jak w szablonie
void Wyslij_Czas(void)
{
    int sekundy = cwiartki / 4;            // 4 kroki po 250 ms = 1 sekunda

    sprintf(tekst, "%dmin %dsek", sekundy / 60, sekundy % 60);
    UART_SendString(tekst);
    Nowa_Linia();
}

// [nowe] wypisuje w terminalu wybrana konfiguracje (instrukcja: wybor ma byc widoczny w terminalu)
void Wyslij_Konfiguracje(void)
{
    sprintf(tekst, "interwal: %d min, kierunek: ", minuty);
    UART_SendString(tekst);
    if (wstecz == 0) UART_SendString("do przodu");
    else UART_SendString("do tylu");
    Nowa_Linia();
}

// [nowe] koniec pomiaru - zatrzymanie, na wyswietlaczu znak "o".
// komunikat o koncu pomiaru i sygnalizacja led3 (pkt 13-15) beda w etapie 3
void Koniec(void)
{
    stan = 0;
    PORTB |= (1 << PB6);            // led1 zgaszona
}

// [nowe] jeden krok czasu = 250 ms
void Jeden_Krok(void)
{
    if (wstecz == 0) cwiartki++;                 // do przodu
    else if (cwiartki > 0) cwiartki--;           // do tylu (ponizej zera nie schodzimy)

    if (cwiartki % 4 == 0)                       // pelna sekunda (4 x 250 ms)
    {
        PORTB &= ~(1 << PB6);                    // led1 zapalona (pkt 2) - zgasnie w nastepnym kroku
        Wyslij_Czas();                           // czas do terminala (pkt 11 i 12)

        if (cwiartki % 240 == 0)                 // pelna minuta (240 x 250 ms)
        {
            if (led2 == 0)                       // led2 zmienia stan co minute (pkt 3)
            {
                led2 = 1;
                PORTB &= ~(1 << PB7);            // led2 swieci
            }
            else
            {
                led2 = 0;
                PORTB |= (1 << PB7);             // led2 zgaszona
            }
        }
    }
    else
    {
        PORTB |= (1 << PB6);                     // led1 zgaszona, wiec led1 mruga raz na sekunde
    }

    if (wstecz == 0 && cwiartki >= minuty * 240) Koniec();   // doszlismy do pelnego interwalu
    else if (wstecz == 1 && cwiartki == 0) Koniec();         // doszlismy do zera
}

// [nowe] dolicza wszystkie kroki po 250 ms, ktore odmierzylo przerwanie.
// krokow moze byc kilka naraz, jesli program czekal np. na puszczenie przycisku -
// dzieki temu czas sie nie gubi, bo liczy go timer, a nie petla programu
void Licz_Czas(void)
{
    while (kroki > 0)
    {
        cli();               // wylaczamy przerwania na chwile, zeby przerwanie
        kroki--;             // nie zmienilo "kroki" w polowie odejmowania
        sei();

        if (stan == 1)       // czas leci tylko w stanie praca
        {
            Jeden_Krok();
        }
    }
}

// [nowe] s1: start / pauza / dalej (pkt 6 instrukcji)
void Akcja_S1(char *skad)
{
    UART_SendString(skad);

    if (stan == 0)                           // byl stop -> start
    {
        if (wstecz == 0) cwiartki = 0;       // do przodu liczymy od zera
        else cwiartki = minuty * 240;        // do tylu od pelnego interwalu (1 min = 240 krokow)
                                             // do protokolu (sekcja 4): przy liczeniu wstecz start od pelnego interwalu
        led2 = 0;
        PORTB |= (1 << PB7);                 // na starcie led2 zgaszona

        cli();                               // zerujemy liczniki z przerwania,
        licznik_ms = 0;                      // zeby pierwszy krok byl rowno po 250 ms
        kroki = 0;
        sei();

        stan = 1;
        UART_SendString(" - Start, ");
        Wyslij_Konfiguracje();
    }
    else if (stan == 1)                      // praca -> pauza
    {
        stan = 2;
        UART_SendString(" - Pauza, czas: ");
        Wyslij_Czas();
    }
    else                                     // pauza -> praca
    {
        stan = 1;
        UART_SendString(" - Dalej");
        Nowa_Linia();
    }
}

// [nowe] s3 krotko: zmiana kierunku liczenia (pkt 7 instrukcji)
void Akcja_S3(char *skad)
{
    if (wstecz == 0) wstecz = 1;
    else wstecz = 0;

    UART_SendString(skad);
    if (wstecz == 1) UART_SendString(" - Kierunek: do tylu");
    else UART_SendString(" - Kierunek: do przodu");
    Nowa_Linia();
}

// [nowe] s5 dlugo: koniec pomiaru (pkt 8 instrukcji)
void Akcja_S5(char *skad)
{
    UART_SendString(skad);

    if (stan == 0)
    {
        UART_SendString(" - nie ma pomiaru");
        Nowa_Linia();
    }
    else
    {
        Koniec();
        UART_SendString(" - Koniec pomiaru, czas: ");
        Wyslij_Czas();
    }
}

// [nowe] nastepny interwal po kolei: 5 -> 10 -> 35 -> 42 -> 5 ...
void Nastepny_Interwal(void)
{
    if (minuty == 5) minuty = 10;
    else if (minuty == 10) minuty = 35;
    else if (minuty == 35) minuty = 42;
    else minuty = 5;
}


int main()
{
    // [nowe] po bootloaderze ustawiamy wektory przerwan na poczatek pamieci,
    // inaczej przerwanie od timera moglo by nie dzialac
    GICR = (1 << IVCE);
    GICR = 0;

    // [nowe] wylaczenie jtag - jtag zajmuje piny pc2..pc5, a tam sa segmenty e, d, c, b.
    // bit jtd trzeba zapisac 2 razy pod rzad (tak jest w dokumentacji atmega32)
    // do protokolu (sekcja 2): jtag wylaczony programowo (bit jtd)
    MCUCSR |= (1 << JTD);
    MCUCSR |= (1 << JTD);

    DDRC  = 0b11111111;      // [szablon] konfiguracja linii portu c jako wyjscia (segmenty)
    PORTC = 0b11111111;      // [szablon] podciagniecie linii portu do 5v (segmenty zgaszone)

    DDRD  = 0b10000000;      // [zmienione] w szablonie bylo 0b11000001. pd6 to przycisk s5,
                             // wiec musi byc wejsciem (jako wyjscie przy wcisnieciu bylo by zwarcie
                             // do masy). pd0 to rxd - tym steruje sam uart. wyjsciem zostaje pd7 (led3)
    PORTD = 0b11111111;      // [szablon] podciagniecie linii portu do 5v (przyciski), led3 zgaszona

    DDRB  = 0b11111101;      // [szablon] pb2..pb7 wyjscia (cyfry, led1, led2), pb1 wejscie
    PORTB = 0b11111111;      // [szablon] podciagniecie linii portu do 5v (wszystko zgaszone)
    // do protokolu (sekcja 3): cyfry 1..4 = pb2..pb5, led1 = pb6, led2 = pb7,
    // segmenty pc7..pc0 = dp a b c d e f g, s1 = pd2, s3 = pd4, s5 = pd6, led3 = pd7.
    // segmenty, cyfry i diody swieca przy 0, przyciski daja 0 przy wcisnieciu

    UART_init(9600);         // [szablon] konfiguracja szybkosci transmisji danych
    UCSRB &= ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [nowe] wylaczamy przerwania od uart
                             // (gdyby zostawil je bootloader) - nie mamy dla nich funkcji ISR,
                             // a terminal sprawdzamy w petli glownej flaga rxc

    // [szablon] kontrolne zaswiecenie wszystkich diod (czasy skrocone z 1000 do 500 ms)
    _delay_ms(500);
    PORTB = 0b10111111;      // [szablon] zaswiecenie led1
    _delay_ms(500);
    PORTB = 0b00111111;      // [szablon] zaswiecenie led1 i led2
    _delay_ms(500);
    PORTC = array[0];        // [szablon] zaswiecenie wszystkich segmentow
    PORTB = 0b00000011;      // [szablon] wszystkie cyfry wlaczone
    _delay_ms(500);
    PORTD = 0b01111111;      // [szablon] zaswiecenie led3
    _delay_ms(500);

    PORTB = 0b11111111;      // [nowe] po tescie wszystko gasimy
    PORTC = 0b11111111;
    PORTD = 0b11111111;

    minuty = 5;                          // [szablon] na start interwal 5 min
    sprintf(tekst, "%2d", minuty);       // [zmienione] konwersja liczby minut w ciag znakow (tekst zamiast min_liczba)
    UART_SendString(tekst);              // [szablon] wyslanie utworzonego ciagu znakow
    UART_SendString("min ");             // [szablon] dodanie ciagu "min"
    UART_TxChar(10);UART_TxChar(13);     // [szablon] koniec linii, przejscie do kolejnej

    // [nowe] krotka pomoc w terminalu
    UART_SendString("timer / synchronizator - zadanie projektowe nr 1");
    Nowa_Linia();
    UART_SendString("S1 - start/pauza, S3 - kierunek, S3 dlugo - interwal, S5 dlugo - koniec");
    Nowa_Linia();
    UART_SendString("terminal: 1=5min 2=10min 3=35min 4=42min s=start/pauza k=kierunek e=koniec");
    Nowa_Linia();
    Wyslij_Konfiguracje();

    Timer_init();            // [nowe] timer1 - przerwanie co 1 ms
    sei();                   // [nowe] wlaczenie wszystkich przerwan

    while(1)                 // [szablon] glowna petla programu
    {
        // 1. czas: doliczamy kazde 250 ms odmierzone przez timer
        Licz_Czas();

        // 2. wyswietlacz: wpisujemy co ma swiecic (samo swiecenie robi przerwanie)
        Pokaz_Wyswietlacz();

        // 3. s1 (pd2): start / pauza / dalej
        if (Is_Button_Pressed(PD2)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s1
        {
            Akcja_S1("S1");                   // od razu po wcisnieciu
            Czas_Wcisniecia(PD2);             // czekamy az puscimy, zeby nie przelaczalo kilka razy
        }

        // 4. s3 (pd4): krotko = kierunek, dlugo = nastepny interwal
        // do protokolu (sekcja 4): s3 krotko - kierunek, s3 przytrzymany 1 s - zmiana interwalu (tylko w stopie)
        if (Is_Button_Pressed(PD4)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s3
        {
            int czas = Czas_Wcisniecia(PD4);  // ile trzymalismy (w krokach po 10 ms)

            if (czas < 100)                   // krocej niz 1 s -> zmiana kierunku
            {
                Licz_Czas();                  // najpierw doliczamy czas, ktory minal przy trzymaniu
                Akcja_S3("S3");
            }
            else if (stan == 0)               // 1 s albo dluzej, w stopie -> nastepny interwal
            {
                Nastepny_Interwal();
                UART_SendString("S3 dlugo - wybrano ");
                Wyslij_Konfiguracje();
            }
            else                              // 1 s albo dluzej w trakcie pomiaru
            {
                UART_SendString("S3 dlugo - interwal mozna zmienic tylko w stopie");
                Nowa_Linia();
            }
        }

        // 5. s5 (pd6): przytrzymany 1 s = koniec pomiaru
        if (Is_Button_Pressed(PD6)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s5
        {
            int czas = Czas_Wcisniecia(PD6);

            if (czas >= 100) Akcja_S5("S5");
            else
            {
                UART_SendString("S5 - trzeba przytrzymac 1 s");
                Nowa_Linia();
            }
        }

        // 6. terminal: sprawdzamy, czy przyszedl znak (flaga rxc, bez przerwania)
        // do protokolu (sekcja 4, komendy terminala): 1, 2, 3, 4, s, k, e
        if (UCSRA & (1 << RXC))
        {
            char znak = UDR;                  // odczyt znaku z terminala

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
            if (znak == 's') Akcja_S1("terminal");
            if (znak == 'k')
            {
                Licz_Czas();
                Akcja_S3("terminal");
            }
            if (znak == 'e') Akcja_S5("terminal");
        }
    }
}
