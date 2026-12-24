# ESP32-2432S028 — test płytki (Cheap Yellow Display)

Program testowy dla płytki **ESP32-2432S028** (CYD): ESP32-WROOM-32,
wyświetlacz TFT 2,8" 240×320 z dotykiem rezystancyjnym XPT2046,
dioda RGB, czujnik światła (LDR), slot microSD i wyjście głośnika.

Status: **potwierdzone na sprzęcie 23.12.2026** — wariant z micro-USB
i USB-C (ST7789) działa.

Hardware test for the **ESP32-2432S028** (Cheap Yellow Display) board:
2.8" 240×320 TFT with XPT2046 resistive touch, RGB LED, light sensor,
microSD slot and speaker output. Two variants share the same name:
micro-USB only = ILI9341, micro-USB + USB-C = ST7789 — pick the matching
firmware from Releases.

Status: hardware-verified on 2026-12-23 on the micro-USB + USB-C
(ST7789) variant.

## Zdjęcia / Photos

Tył płytki — widać oba porty USB (micro-USB i USB-C) /
Back of the board — note both USB ports (micro-USB and USB-C):

![Tył płytki ESP32-2432S028](images/01-board-back.jpg)

Działający test: dotyk, microSD, przycisk BOOT i dioda RGB /
The test running: touch, microSD, BOOT button and RGB LED:

![Ekran testu ESP32-2432S028](images/02-test-screen.jpg)

## Który plik wgrać? Dwa warianty pod tą samą nazwą

Pod nazwą ESP32-2432S028 sprzedawane są dwa warianty różniące się
sterownikiem wyświetlacza. Rozpoznasz je po portach USB:

| Porty USB | Sterownik | Plik |
|---|---|---|
| tylko micro-USB | ILI9341 | `ESP32-2432S028-test-ILI9341-1xUSB-merged.bin` |
| micro-USB + USB-C | ST7789 | `ESP32-2432S028-test-ST7789-2xUSB-merged.bin` |

Płytka Martina ze zdjęcia z 23.12.2026 ma **oba porty (micro-USB i USB-C)**,
więc właściwy jest plik **ST7789-2xUSB**.

Uwaga: port USB-C w tym wariancie nie ma rezystorów CC, więc kabel
USB-C ↔ USB-C może nie zasilić płytki. Użyj kabla USB-A ↔ USB-C albo
portu micro-USB.

Jeśli po wgraniu właściwego pliku ekran jest biały albo kolory wyglądają
jak negatyw (biały zamiast czarnego, żółty zamiast niebieskiego), wgraj
drugi wariant — partie paneli potrafią się różnić mimo tej samej nazwy.

## Wgrywanie

W web flasherze wybierz plik `...-merged.bin` jako **merged binary**
i wgraj go pod adres **0x0**.

Nie trzymaj przycisku BOOT podczas resetu ani podłączania zasilania,
bo płytka może wejść w tryb wgrywania zamiast uruchomić program.

## Co powinien pokazać test

1. Dioda RGB na płytce miga kolejno: czerwona → zielona → niebieska.
2. Na ekranie przez ok. 0,9 s widać cztery pasy: czerwony, zielony,
   niebieski i biały.
3. Potem pojawia się ekran `ESP32-2432S028 TEST` z nazwą sterownika.
4. **Dotyk:** dotknij ekranu — linia `Dotyk X/Y/Z` pokazuje surowe
   odczyty XPT2046, a w ramce na dole rysuje się żółta kropka pod palcem
   (mapowanie jest przybliżone; najważniejsze, że X/Y/Z się zmieniają).
5. **Dioda RGB** cyklicznie zmienia kolor co 0,8 s: czerwona, zielona,
   niebieska, biała, zgaszona — nazwa koloru jest też na ekranie.
6. **LDR:** wartość czujnika światła odświeża się co 0,5 s; zasłoń go
   palcem i sprawdź, czy liczba się zmienia.
7. **microSD:** jeśli karta jest włożona przed startem, ekran pokazuje
   `SD: OK` i jej rozmiar; bez karty pokazuje `SD: brak karty`.
8. **BOOT:** każde wciśnięcie zwiększa licznik, czyści ramkę rysowania
   i wydaje krótki sygnał na wyjściu głośnika (GPIO26), jeśli głośnik
   jest podłączony. Krótki sygnał słychać też przy starcie.
9. Na ekranie liczy się czas pracy, a zdarzenia dotyku i BOOT są też
   wypisywane na Serial Monitorze 115200 baud.

## Piny

- TFT (HSPI): MOSI GPIO13, MISO GPIO12, SCLK GPIO14, CS GPIO15,
  DC GPIO2, podświetlenie GPIO21, RST połączony z EN
- Dotyk XPT2046: CLK GPIO25, MOSI GPIO32, MISO GPIO39, CS GPIO33,
  IRQ GPIO36
- microSD (VSPI): SCK GPIO18, MISO GPIO19, MOSI GPIO23, CS GPIO5
- Dioda RGB: R GPIO4, G GPIO16, B GPIO17 (świeci w stanie LOW)
- LDR: GPIO34, głośnik: GPIO26, przycisk BOOT: GPIO0
- Wolne: GPIO22, GPIO27, GPIO35 (tylko wejście)

## Kompilacja źródła

- Płytka: **ESP32-2432S028R CYD** (`esp32:esp32:jczn_2432s028r`)
- Biblioteka: **TFT_eSPI** (konfiguracja przez flagi kompilacji,
  bez edycji `User_Setup.h`)
- Dotyk i SD obsługuje kod testu bezpośrednio (SPI + biblioteka SD
  z rdzenia ESP32), bez dodatkowych bibliotek.

Flagi wspólne:

```text
-DUSER_SETUP_LOADED -DTFT_WIDTH=240 -DTFT_HEIGHT=320
-DTFT_MISO=12 -DTFT_MOSI=13 -DTFT_SCLK=14 -DTFT_CS=15 -DTFT_DC=2
-DTFT_RST=-1 -DTFT_BL=21 -DTFT_BACKLIGHT_ON=HIGH -DUSE_HSPI_PORT
-DLOAD_GLCD -DLOAD_FONT2 -DLOAD_FONT4
-DSPI_FREQUENCY=40000000 -DSPI_READ_FREQUENCY=16000000
```

Wariant ILI9341 (1× USB): dodatkowo `-DILI9341_2_DRIVER`.

Wariant ST7789 (2× USB): dodatkowo
`-DST7789_DRIVER -DTFT_RGB_ORDER=0 -DTFT_INVERSION_OFF`
(`TFT_RGB_ORDER=0` to kolejność BGR).

## Pliki

- `esp32-2432s028-test.ino` — kod źródłowy Arduino (oba warianty).
- Gotowy firmware `.bin` znajduje się w zakładce **Releases** jako
  załącznik `esp32-2432s028-test-firmware-v0.1.0.zip`. W środku są oba
  warianty: `ESP32-2432S028-test-ST7789-2xUSB-merged.bin` (micro-USB +
  USB-C) i `ESP32-2432S028-test-ILI9341-1xUSB-merged.bin` (tylko
  micro-USB) oraz `SHA256SUMS.txt` z sumami kontrolnymi.

## Autor / Author

FlyLokietek — paramotoholik 🪂

Kod powstał przy pomocy AI (Muse); testy na sprzęcie i decyzje
projektowe: FlyLokietek.

Code created with the help of AI (Muse); hardware testing and design
decisions: FlyLokietek.

## Licencja / License

MIT — zobacz plik [`LICENSE`](LICENSE).
