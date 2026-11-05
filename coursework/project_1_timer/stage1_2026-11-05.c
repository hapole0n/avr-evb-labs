/*  Szablon do wstepnego uruchomienia plytki EVB i testowania polaczen
    data aktualizacji pracy 2026-10-16

    ------------------------------------------------------------------
    przetworniki inteligentne - zadanie projektowe nr 1
    aplikacja do zdalnego pomiaru czasu i generowania impulsow
    synchronizacyjnych (timer / synchronizator)
    grupa izi ip 2.3: kropyva, lipsha, paukov

    etap 1 (zajecia 05.11.2026): punkty 1-7 instrukcji
      - odmierzanie czasu do przodu i do tylu (pkt 1)
      - led1 mruga co 1 s (pkt 2)
      - led2 zmienia stan co 1 min (pkt 3)
      - krok czasu 250 ms (pkt 4)
      - sterowanie krotkimi wcisnieciami przyciskow (pkt 5)
      - s1: start / pauza (pkt 6)
      - s3: zmiana kierunku liczenia (pkt 7)
      na razie interwal jest staly: 5 min (wartosc z szablonu)
    etap 2 (nastepne zajecia): punkty 8-16
      - s5 dlugo = koniec pomiaru, wyswietlacz (interwal + znak stanu),
        terminal, sygnalizacja konca pomiaru, wybor interwalu 5/10/35/42 min

    program jest zrobiony na bazie szablonu prowadzacego (MMI_p1.c).
    oznaczenia w komentarzach:
      [szablon]   - wziete z szablonu bez zmian
      [zmienione] - z szablonu, ale zmienione (obok jest napisane dlaczego)
      [nowe]      - dopisane do zadania
      do protokolu: ...  - ta informacja idzie do protokolu

    sterowanie (etap 1):
      s1 krotko  - start / pauza / dalej
      s3 krotko  - kierunek liczenia: do przodu / do tylu
                   (w stopie: wybor, czy nastepny pomiar liczy od 0 w gore, czy od 5 min w dol)
    ------------------------------------------------------------------
*/

#define F_CPU 16000000UL      // [szablon] kwarc 16 mhz. do protokolu (sekcja 2): 16 mhz
#include <avr/io.h>           // [szablon]
#include <util/delay.h>       // [szablon] _delay_ms
#include <stdlib.h>           // [szablon]
#include <stdio.h>            // [szablon] sprintf
#include <avr/interrupt.h>    // [nowe] potrzebne do przerwania od timera (ISR, sei, cli)

#define BAUD_PRESCALE (((F_CPU / (USART_BAUDRATE * 16UL))) - 1)   // [szablon]

int minuty;          // [szablon] u nas to jest interwal w minutach (w etapie 1 staly: 5 min)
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

char Carray[]={0b01111111,0b10111110,0b11011100,0b11101000};   // [szablon] sterowanie uzywanym
                             // segmentem wyswietlacza led - w etapie 1 wyswietlacza jeszcze nie uzywamy

// [nowe] zmienne, ktorych uzywa przerwanie - musza byc "volatile",
// zeby program za kazdym razem czytal je z pamieci, a nie ze starej kopii
volatile unsigned int licznik_ms = 0;    // liczy milisekundy od 0 do 250
volatile unsigned char kroki = 0;        // ile razy minelo 250 ms (odbiera to petla glowna)

// [nowe] zmienne programu
int stan = 0;        // 0 = stop, 1 = praca, 2 = pauza
int wstecz = 0;      // 0 = liczymy do przodu, 1 = liczymy do tylu
int cwiartki = 0;    // zmierzony czas w krokach po 250 ms (4 kroki = 1 s, 240 krokow = 1 min)
int led2 = 0;        // stan diody led2: 0 = zgaszona, 1 = swieci


// [szablon] konfiguracja uart (w etapie 1 terminal wyswietla tylko napis startowy z szablonu)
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

// [nowe] czeka, az puscimy przycisk - zeby jedno wcisniecie dzialalo tylko raz
// (w szablonie jest do tego zakomentowana linijka while w Is_Button_Pressed)
void Czekaj_Na_Puszczenie(uint8_t pin)
{
    while (!(PIND & (1 << pin)))    // dopoki przycisk jest wcisniety (wcisniety = 0)
    {
    }
    _delay_ms(20);                  // drgania stykow przy puszczeniu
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
// odmierza czas: co 250 ms zwieksza zmienna "kroki"
// do protokolu (sekcja 4): rozdzielczosc pomiaru 250 ms (pkt 4 instrukcji)
ISR(TIMER1_COMPA_vect)
{
    licznik_ms++;
    if (licznik_ms >= 250)                // minelo 250 ms
    {
        licznik_ms = 0;
        kroki++;                          // petla glowna to zobaczy i przesunie czas
    }
}

// [nowe] koniec pomiaru po dojsciu do 5 min albo do zera - zatrzymanie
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

    if (wstecz == 0 && cwiartki >= minuty * 240) Koniec();   // doszlismy do 5 min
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
void Akcja_S1(void)
{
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
    }
    else if (stan == 1)                      // praca -> pauza
    {
        stan = 2;
    }
    else                                     // pauza -> praca
    {
        stan = 1;
    }
}

// [nowe] s3 krotko: zmiana kierunku liczenia (pkt 7 instrukcji)
void Akcja_S3(void)
{
    if (wstecz == 0) wstecz = 1;
    else wstecz = 0;
}


int main()
{
    // [nowe] po bootloaderze ustawiamy wektory przerwan na poczatek pamieci,
    // inaczej przerwanie od timera moglo by nie dzialac
    GICR = (1 << IVCE);
    GICR = 0;

    // [nowe] wylaczenie jtag - jtag zajmuje piny pc2..pc5 (segmenty wyswietlacza).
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
    // do protokolu (sekcja 3): led1 = pb6, led2 = pb7, s1 = pd2, s3 = pd4 (swieca przy 0,
    // przyciski daja 0 przy wcisnieciu). wyswietlacz (pb2..pb5, port c) - w etapie 2

    UART_init(9600);         // [szablon] konfiguracja szybkosci transmisji danych
    UCSRB &= ~((1 << RXCIE) | (1 << TXCIE) | (1 << UDRIE));   // [nowe] wylaczamy przerwania od uart
                             // (gdyby zostawil je bootloader) - nie mamy dla nich funkcji ISR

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

    minuty = 5;                          // [szablon] interwal 5 min
    sprintf(tekst, "%2d", minuty);       // [zmienione] konwersja liczby minut w ciag znakow (tekst zamiast min_liczba)
    UART_SendString(tekst);              // [szablon] wyslanie utworzonego ciagu znakow
    UART_SendString("min ");             // [szablon] dodanie ciagu "min"
    UART_TxChar(10);UART_TxChar(13);     // [szablon] koniec linii, przejscie do kolejnej

    Timer_init();            // [nowe] timer1 - przerwanie co 1 ms
    sei();                   // [nowe] wlaczenie wszystkich przerwan

    while(1)                 // [szablon] glowna petla programu
    {
        // 1. czas: doliczamy kazde 250 ms odmierzone przez timer
        Licz_Czas();

        // 2. s1 (pd2): start / pauza / dalej
        if (Is_Button_Pressed(PD2)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s1
        {
            Akcja_S1();                       // od razu po wcisnieciu
            Czekaj_Na_Puszczenie(PD2);        // czekamy az puscimy, zeby nie przelaczalo kilka razy
        }

        // 3. s3 (pd4): zmiana kierunku
        if (Is_Button_Pressed(PD4)==1)        // [szablon] kontrola wcisniecia mikrowylacznika s3
        {
            Licz_Czas();                      // najpierw doliczamy czas do chwili wcisniecia
            Akcja_S3();
            Czekaj_Na_Puszczenie(PD4);
        }
    }
}
