#include <string.h>
#include <nrfx.h>
#include <nrfx_uarte.h>
#include <nrf.h>
#include <nrf_gpio.h>
#include "functions.h"
#include "dwt.h" 

/* =====================================================================
 *  uart.c  -  KOMMENTERAD VERSION FOR NYBORJARE
 *  (Koden ar identisk med uart.c, det ar bara kommentarer som lagts till)
 *
 *  VAD GOR DEN HAR FILEN?
 *  Den skÃ¶ter all kommunikation over tva UART-portar:
 *     UARTE0 = prat med PC:n (via USB-kabeln)
 *     UARTE1 = prat med Raspberry Pi (via TX/RX-sladdar)
 *
 *  TVA SAKER ATT FORSTA FORST:
 *
 *  1) UART skickar text TECKEN FOR TECKEN. Tecken kan komma in nar som
 *     helst, medan programmet gor nagot annat.
 *
 *  2) "EasyDMA": hardvaran (UARTE) kan flytta data till/fran minnet pa
 *     egen hand, utan att processorn jobbar. Vi sager "ta emot en byte
 *     och lagg den HAR" och sedan fortsatter programmet. Nar hardvaran
 *     ar klar ropar den pa en funktion (en "handler") via en INTERRUPT.
 *
 *  INTERRUPT = hardvaran avbryter huvudprogrammet, kor en kort funktion,
 *  och huvudprogrammet fortsatter sedan precis dar det slutade.
 *  Interrupt-funktioner ska vara KORTA och SNABBA.
 *
 *  Vart upplagg:
 *     - Interrupten sparar bara det inkomna tecknet i en "ringbuffert".
 *     - main() hamtar tecknen darifran nar den hinner.
 * ===================================================================== */


/* ---------------------------------------------------------------------
 *  VARIABLER
 * --------------------------------------------------------------------- */

/* rxByte0 / rxByte1 = DMA-maletvar. Hardvaran skriver det inkomna
 * tecknet precis hit. Det ar bara EN byte stor eftersom vi tar emot
 * ett tecken at gangen.
 *
 * "static" = variabeln ar privat for den har filen och lever hela
 *            programmets tid (forsvinner inte som en vanlig lokal variabel).
 * Viktigt: DMA-minnet maste finnas kvar tills hardvaran ar klar,
 * darfor far det INTE vara en lokal variabel i en funktion.            */
static uint8_t rxByte0, rxByte1;

/* RINGBUFFERT: en lista med BUF_SIZE platser (64 st) dar inkomna tecken
 * vantar tills main() hinner lasa dem. En ringbuffert per port.
 *
 * "volatile" betyder: "det har vardet kan andras bakom ryggen pa
 * programmet (av interrupten), kompilatorn far inte anta att det ar
 * oforandrat." Utan volatile kan kompilatorn optimera bort lasningar och
 * main() skulle aldrig se nya tecken.                                  */
static volatile uint8_t rb0[BUF_SIZE], rb1[BUF_SIZE];

/* head = platsen dar NASTA inkommande tecken ska SKRIVAS (interrupten).
 * tail = platsen dar NASTA tecken ska LASAS (main).
 *
 * Tank dig en cirkel med 64 platser:
 *    - nar ett tecken kommer in lagger vi det pa "head" och flyttar head ett steg
 *    - nar main laser ett tecken tar den fran "tail" och flyttar tail ett steg
 *    - efter plats 63 hoppar man tillbaka till 0 (darfor "ringbuffert")
 *
 *    head == tail             -> bufferten ar TOM
 *    head precis bakom tail   -> bufferten ar FULL
 *
 * Varfor funkar det utan lasning (lock)? Bara interrupten andrar head,
 * och bara main andrar tail. Varje variabel har EN skribent.            */
static volatile uint8_t head0, tail0, head1, tail1;


/* ---------------------------------------------------------------------
 *  push() : LAGG ETT TECKEN I RINGBUFFERTEN  (anropas fran interrupten)
 *
 *  rb   = vilken buffert (rb0 eller rb1)
 *  head = pekare till head-variabeln for den bufferten
 *  tail = pekare till tail-variabeln
 *  byte = tecknet som ska sparas
 *
 *  Notera "*head": stjarnan betyder "vardet som pekaren pekar pa".
 *  Vi skickar pekare (&head0) sa att funktionen kan ANDRA originalet.
 * --------------------------------------------------------------------- */
static void push(volatile uint8_t *rb, volatile uint8_t *head,
                 volatile uint8_t *tail, uint8_t byte)
{
    /* Var hamnar head om vi flyttar den ett steg?
     * "% BUF_SIZE" (modulo) gor att 63 + 1 blir 0, dvs hoppar runt cirkeln. */
    uint8_t next = (uint8_t)((*head + 1) % BUF_SIZE);

    /* Om next == tail skulle vi "kora ikapp" laspekaren = bufferten full.
     * Da kastar vi tecknet hellre an att skriva over gamla, olasta tecken. */
    if (next != *tail)
    {
        rb[*head] = byte;   /* 1. SKRIV tecknet pa platsen head */
        *head = next;       /* 2. FLYTTA head forst efter */
        /* Ordningen ar viktig: skriv forst, flytta sen. Da kan main
         * aldrig se ett tecken som halvt ar pa plats.                  */
    }
}


/* ---------------------------------------------------------------------
 *  pop() : HAMTA ETT TECKEN UR RINGBUFFERTEN  (anropas fran main)
 *
 *  Returnerar true  = ett tecken fanns, det lagts i *out
 *  Returnerar false = bufferten var tom, ingenting att hamta
 * --------------------------------------------------------------------- */
static bool pop(volatile uint8_t *rb, volatile uint8_t *head,
                volatile uint8_t *tail, uint8_t *out)
{
    if (*head == *tail)         /* head == tail betyder tom */
        return false;

    *out = rb[*tail];                               /* lasa tecknet pa tail   */
    *tail = (uint8_t)((*tail + 1) % BUF_SIZE);      /* flytta tail ett steg   */
    return true;
}

/* Enkla "genvagar" som main() anvander, sa att main slipper kanna till
 * head, tail och buffertar. Exempel i main:
 *        uint8_t c;
 *        while (uart0_get_byte(&c)) { ... gor nagot med c ... }        */
bool uart0_get_byte(uint8_t *out) { 
    return pop(rb0, &head0, &tail0, out);
}
bool uart1_get_byte(uint8_t *out) { 
    return pop(rb1, &head1, &tail1, out); 
}


/* ---------------------------------------------------------------------
 *  INTERRUPT-HANDLERS
 *
 *  Drivern anropar dessa funktioner varje gang nagot hander pa UART:en.
 *  "p_event->type" talar om VAD som hande:
 *
 *    NRFX_UARTE_EVT_RX_DONE : en byte har tagits emot (ligger i rxByte)
 *    NRFX_UARTE_EVT_ERROR   : ett fel intraffade (t.ex. fel baudrate)
 *    NRFX_UARTE_EVT_TX_DONE : en sandning ar klar (vi bryr oss inte)
 *
 *  Handlern ska vara snabb: spara tecknet, starta nasta mottagning, klart.
 * --------------------------------------------------------------------- */
static void uarte_handler_0(nrfx_uarte_event_t const *p_event, void *p_context)
{
    (void)p_context;    /* vi anvander inte detta; raden tystar kompilatorvarning */

    switch (p_event->type)
    {
    case NRFX_UARTE_EVT_RX_DONE:
        rx0Ready = true;  /* flagga for main() att ett tecken kommit in */
        /* 1. Spara det mottagna tecknet i ringbufferten */
        push(rb0, &head0, &tail0, rxByte0);

        /* 2. VIKTIGT: starta mottagning av NASTA byte.
         *    Varje nrfx_uarte_rx()-anrop tar emot ETT tecken (har langd 1)
         *    och sen ar det klart. Glommer man den har raden tar porten
         *    aldrig emot mer an det forsta tecknet.                    */
        nrfx_uarte_rx(&instance_0, &rxByte0, 1);
        break;

    case NRFX_UARTE_EVT_ERROR:
        /* Vid fel stannar mottagningen. Starta om den, annars dor porten. */
        // uarte_handler_0(&p_event, p_context);  /* starta om mottagning */
        // uart_send_line(&instance_0, "UART0 ERROR!"); <-- Detta felmeddelande ges när man startar om/ jflash igen.
        nrfx_uarte_rx(&instance_0, &rxByte0, 1);
        break;

    default:
        /* Alla andra handelser (t.ex. TX_DONE): gor ingenting.
         * Starta INTE om rx har, den pagar redan -> skulle ge fel (BUSY). */
        break;
    }
}

/* Exakt samma sak for UARTE1 (Raspberry Pi-porten), men med
 * rb1 / head1 / tail1 / rxByte1 / instance_1. */
static void uarte_handler_1(nrfx_uarte_event_t const *p_event, void *p_context)
{
    (void)p_context;
    // uart_send_line(&instance_0, "UART1 interrupt!");

    switch (p_event->type)
    {
    case NRFX_UARTE_EVT_RX_DONE:
        rx1Ready = true;  /* flagga for main() att ett tecken kommit in */
        push(rb1, &head1, &tail1, rxByte1);
        nrfx_uarte_rx(&instance_1, &rxByte1, 1);
        break;

    case NRFX_UARTE_EVT_ERROR:
        // uart_send_line(&instance_0, "UART1 ERROR!");
        nrfx_uarte_rx(&instance_1, &rxByte1, 1);
        break;

    default:
        break;
    }
}


/* ---------------------------------------------------------------------
 *  IRQ-KOPPLING  (att "koppla in" interrupten)
 *
 *  Kedjan nar ett tecken kommer in ser ut sa har:
 *
 *   Hardvara -> processorns interruptsystem (NVIC)
 *            -> nrfx_uarte_X_irq_handler()    (Nordics kod)
 *            -> uarte_handler_X()             (VAR kod ovan)
 *
 *  Lanken "NVIC -> nrfx_uarte_X_irq_handler" maste vi sjalva skapa.
 *  nrfx_uarte_init() gor INTE det. Saknas den har lanken anropas vara
 *  handlers aldrig -> inget tas emot. (Vanligaste orsaken till "det
 *  fungerar inte"!)
 *
 *  Hur man gor beror pa vilken miljo ni anvander:
 * --------------------------------------------------------------------- */
// #if defined(__ZEPHYR__)
// /* ---- Variant 1: Zephyr / nRF Connect SDK ----
//  * IRQ_CONNECT(irq-nummer, prioritet, funktion, argument, flaggor)
//  * Prioritet 5: lagre tal = viktigare interrupt.                        */
// #include <zephyr/irq.h>
// extern void nrfx_uarte_0_irq_handler(void);   /* finns i Nordics driver */
// extern void nrfx_uarte_1_irq_handler(void);

// static void connect_irqs(void)
// {
//     IRQ_CONNECT(NRFX_IRQ_NUMBER_GET(NRF_UARTE_INST_GET(0)), 5,
//                 nrfx_uarte_0_irq_handler, NULL, 0);
//     IRQ_CONNECT(NRFX_IRQ_NUMBER_GET(NRF_UARTE_INST_GET(1)), 5,
//                 nrfx_uarte_1_irq_handler, NULL, 0);
// }
// #else
/* ---- Variant 2: "bare-metal" (utan Zephyr) ----
 * Processorn har en tabell (vektortabell) med fardiga funktionsnamn.
 * Definierar vi en funktion med ratt namn anvands den vid interrupten.
 * KONTROLLERA namnen i er startup-fil, de kan skilja mellan SDK-versioner. */
void SPIM0_SPIS0_TWIM0_TWIS0_UARTE0_IRQHandler(void) { nrfx_uarte_0_irq_handler(); }
void SPIM1_SPIS1_TWIM1_TWIS1_UARTE1_IRQHandler(void) { nrfx_uarte_1_irq_handler(); }

static void connect_irqs(void) { }   /* inget mer att gora har */
// #endif


/* ---------------------------------------------------------------------
 *  uart_init() : STARTA OCH STALL IN BADA UART-PORTARNA
 *  Anropas EN gang i borjan av main().
 * --------------------------------------------------------------------- */
void uart_init(void)
{
    nrfx_err_t err;   /* hamtar returvardet (felkod) fran init-funktionerna */

    /* ---- UARTE0 (PC) ----
     * NRFX_UARTE_DEFAULT_CONFIG(TX-pinne, RX-pinne) fyller i standardinstallningar:
     *   115200 baud, 8 databitar, ingen paritet, 1 stoppbit, ingen flodeskontroll.
     * (Samma installningar maste Raspberry Pi/terminalen ha!)          */
    nrfx_uarte_config_t cfg0 = NRFX_UARTE_DEFAULT_CONFIG(PIN_TXD_0, PIN_RXD_0);
// /* nrfx 2.x: */
// cfg0.pselrts = 19;
// cfg0.pselcts = 21;
// cfg0.hwfc    = NRF_UARTE_HWFC_ENABLED;
/* nrfx 3.x heter fälten i stället: cfg0.rts_pin, cfg0.cts_pin, cfg0.config.hwfc */

    /* nrfx_uarte_init: konfigurerar hardvaran och registrerar vilken
     * handler som ska kallas vid handelser. */
    err = nrfx_uarte_init(&instance_0, &cfg0, uarte_handler_0);

    /* Gick det fel? Da hanger vi oss har sa att felet blir tydligt
     * (enklare att hitta an att programmet "bara inte funkar").
     * Tips: byt mot att tanda en LED.                                  */
    if (err != NRFX_SUCCESS) { while (1) {/*nrf_systick_delay_ms(100); nrf_toggle_led(LED); //LAMPAN KMR BLINKA VID FEL!*/} }

    /* ---- UARTE1 (Raspberry Pi) ----
     * OBS: UARTE1 maste vara aktiverat i konfigurationen
     * (t.ex. CONFIG_NRFX_UARTE1=y eller NRFX_UARTE1_ENABLED 1),
     * annars finns drivern for den inte med i bygget.                  */
    nrfx_uarte_config_t cfg1 = NRFX_UARTE_DEFAULT_CONFIG(PIN_TXD_1, PIN_RXD_1);
    err = nrfx_uarte_init(&instance_1, &cfg1, uarte_handler_1);
    if (err != NRFX_SUCCESS) { while (1) {/*nrf_systick_delay_ms(100); nrf_toggle_led(LED); //LAMPAN KMR BLINKA VID FEL!*/} }

    /* Koppla interrupten till nrfx-drivern (se forklaringen ovan) */
    connect_irqs();

    /* NVIC = processorns interruptkontroll.
     *   ClearPending: rensa ev. gamla vantande interrupts
     *   Enable:       "slapp in" interrupten sa att den faktiskt kan avbryta main */
    NVIC_ClearPendingIRQ(NRFX_IRQ_NUMBER_GET(NRF_UARTE_INST_GET(0)));
    NVIC_EnableIRQ(NRFX_IRQ_NUMBER_GET(NRF_UARTE_INST_GET(0)));
    NVIC_ClearPendingIRQ(NRFX_IRQ_NUMBER_GET(NRF_UARTE_INST_GET(1)));
    NVIC_EnableIRQ(NRFX_IRQ_NUMBER_GET(NRF_UARTE_INST_GET(1)));

    /* Starta den FORSTA mottagningen. Darefter sager handlern
     * till om nasta (se handlers ovan). Arg: port, buffert, antal bytes. */
    nrfx_uarte_rx(&instance_0, &rxByte0, 1); //FORSTA mottagningen uarte0
    nrfx_uarte_rx(&instance_1, &rxByte1, 1); //FORSTA mottagningen uarte1
}


/* ---------------------------------------------------------------------
 *  SANDNING
 *
 *  Problem: nrfx_uarte_tx() STARTAR bara sandningen och returnerar direkt.
 *  Hardvaran (DMA) laser sedan data ur minnet i bakgrunden. Darfor maste:
 *     1) data ligga kvar i RAM tills sandningen ar klar
 *        (inte en lokal variabel som forsvinner nar funktionen slutar)
 *     2) data ligga i RAM och inte i flash. En text som "Hej" skriven
 *        direkt i koden ligger i flash, och DMA kan inte lasa darifran.
 *        Darfor kopierar vi till en RAM-buffert (txbuf) forst.
 *     3) vi vanta tills sandningen ar klar innan vi anvander bufferten igen
 * --------------------------------------------------------------------- */
static void write_blocking(nrfx_uarte_t *inst, const uint8_t *data, size_t len)
{
    /* Var sin sandbuffert per port. "static" = ligger kvar i minnet hela tiden. */
    static uint8_t txbuf0[BUF_SIZE], txbuf1[BUF_SIZE];

    /* Valj ratt buffert beroende pa vilken port (inst) vi skickar pa.
     * Syntax: villkor ? om_sant : om_falskt                            */
    uint8_t *txbuf = (inst == &instance_0) ? txbuf0 : txbuf1; 
    /* Om *txbuf perkar pÃ¥ instance_0, sÃ¥ txbuf = txbuf0, annars 
     * txbuf = txbuf1 (aka anvÃ¤nd instance_1).
    */

    /* Bufferten ar bara BUF_SIZE stor, sa langa meddelanden skickas
     * i bitar ("chunks") tills allt ar skickat.                        */
    while (len > 0)
    {
        /* Hur manga bytes tar vi den har gangen? Max BUF_SIZE. */
        size_t chunk = (len > BUF_SIZE) ? BUF_SIZE : len;
        /* om len Ã¤r stÃ¶rre en BUF_SIZE, chunk Ã¤r dÃ¥ BUF_SIZE, 
        annars om len Ã¤r mindre Ã¤n BUF_SIZE, chunk = len*/

        /* 1. Vanta tills ev. tidigare sandning ar klar */
        while (nrfx_uarte_tx_in_progress(inst)) {}

        /* 2. Kopiera data till RAM-bufferten */
        memcpy(txbuf, data, chunk);

        /* 3. Starta sandningen (sista argumentet 0 = inga extra flaggor) */
        nrfx_err_t err = nrfx_uarte_tx(inst, txbuf, chunk, 0);
        (void)err;   /* vi kontrollerar inte felet; man kan jamfora err == NRFX_SUCCESS */

        /* 4. Vanta tills sandningen ar klar, sa bufferten ar saker att ateranvanda */
        while (nrfx_uarte_tx_in_progress(inst)) {}

        /* Flytta fram i datan och rakna ner det som aterstar */
        data += chunk;
        len  -= chunk; //osÃ¤ker pÃ¥ hur denna funkar till 100%
    }
}

/* Skicka en text. "strlen" raknar antal tecken fram till slutmarkeringen '\0'. */
void uart_send(nrfx_uarte_t *inst, const char *str)
{
    write_blocking(inst, (const uint8_t *)str, strlen(str));
}

/* Skicka en text + radbrytning.
 *   "\r" = ga till radens borjan,  "\n" = ga ner en rad.
 * Terminalprogram (minicom, PuTTY) behover dessa for att visa en ny rad. */
void uart_send_line(nrfx_uarte_t *inst, const char *str)
{
    uart_send(inst, str);
    uart_send(inst, "\r\n");


}

/* =====================================================================
 *  SAMMANFATTNING: vad hander nar "Hej" kommer fran Raspberry Pi?
 *
 *   1. 'H' kommer in pa RX-pinnen. DMA lagger den i rxByte1.
 *   2. Interrupt! uarte_handler_1 kors med typ RX_DONE.
 *   3. push() lagger 'H' i ringbufferten rb1. Ny rx startas.
 *   4. Samma sak for 'e' och 'j'.
 *   5. Nar main() har tid anropar den uart1_get_byte() -> pop()
 *      och far tecknen ett i taget, och bygger ihop raden "Hej".
 * ===================================================================== */
/* --- bit-bang-timer: TIMER0, 16 MHz, 32 bitar --- */
static void bb_timer_init(void)
{
    NRF_TIMER0->TASKS_STOP  = 1;
    NRF_TIMER0->MODE        = TIMER_MODE_MODE_Timer;
    NRF_TIMER0->BITMODE     = TIMER_BITMODE_BITMODE_32Bit;
    NRF_TIMER0->PRESCALER   = 0;               /* 16 MHz */
    NRF_TIMER0->TASKS_CLEAR = 1;
    NRF_TIMER0->TASKS_START = 1;
}

static inline uint32_t bb_now(void)
{
    NRF_TIMER0->TASKS_CAPTURE[0] = 1;
    return NRF_TIMER0->CC[0];
}

static inline void bb_wait_until(uint32_t t)
{
    while ((int32_t)(bb_now() - t) < 0) { }
}


void uart_bb_tx(uint32_t pin, uint8_t data, float baudrate)
{

    //bitshifta data vid lowercase
    // uint8_t temp = 0xFB;
    // data = data & 0xFB;

    static bool timer_ok = false;
    if (!timer_ok) { bb_timer_init(); timer_ok = true; }

    const float tpb = 16000000.0f / baudrate;      /* ticks per bit */

    uint32_t primask = __get_PRIMASK();
    __disable_irq();

    uint32_t t0 = bb_now();

    nrf_gpio_pin_clear(pin);                        /* startbit */
    bb_wait_until(t0 + (uint32_t)(1 * tpb + 0.5f));

    for (int i = 0; i < 8; i++)                     /* LSB först */
    {
        // if (i==3 && ((data>>3) & 1)) nrf_gpio_pin_clear(pin);
        if ((data >> i) & 1) nrf_gpio_pin_set(pin);
        else                 nrf_gpio_pin_clear(pin);
        bb_wait_until(t0 + (uint32_t)((i + 2) * tpb + 0.5f));
    }

    nrf_gpio_pin_set(pin);                          /* 2 stoppbitar */
    bb_wait_until(t0 + (uint32_t)(11 * tpb + 0.5f));

    __set_PRIMASK(primask);
}

void HOLD_uart_bb_tx_BARA_EN_TEMP_DEV_FUNKTION(uint32_t pin, uint8_t data, float baudrate){
    
    // uint32_t cycles_per_bit = SystemCoreClock / baudrate;

    /* Antal klockcykler per bit, avrundat (64 MHz / 115200 ≈ 556) */
    uint32_t cycles_per_bit = (uint32_t)((float)SystemCoreClock / baudrate + 0.5f);
    // uint32_t cycles_per_bit = 556;

    uint32_t primask = __get_PRIMASK();   /* spara interruptstatus */
    __disable_irq();                      /* stang av interrupts */
 
    uint32_t next = dwt_get_cycle();

    /*
    
    NOTE TO SELF: När jag avkommentarar alla dwt_delay_until_cycle(next) kommandon 
    så skickas tecknen kontinuerligt till Raspberry Pi, men det blir då "fel" tecken.
    Det funkar även Raspb pi -> PC.

    */
    
    // Startbit
    nrf_gpio_pin_clear(pin);
    next += cycles_per_bit;
    dwt_delay_until_cycle(next); // <-- Här så stannar den och skickar inget till Raspberry Pi. Det är som att den fastnar i uart_bb_send och inte kommer vidare. Kanske fast i uart_handlers
    
    // 8 databitar, LSB först
    for (int i = 0; i < 8; i++)
    {
        if ((data >> i) & 1)
            nrf_gpio_pin_set(pin);
        else
            nrf_gpio_pin_clear(pin);

        next += cycles_per_bit;
        dwt_delay_until_cycle(next);
    }

    // Stoppbit
    nrf_gpio_pin_set(pin);
    next += 2 * cycles_per_bit;   /* 2 stoppbitar */
    dwt_delay_until_cycle(next);

    __set_PRIMASK(primask);   /* aakta interruptstatus */
    
}

 void uart_bb_send(uint32_t pin, const char *str, float baudrate)
{
    while (*str)
        uart_bb_tx(pin, (uint8_t)*str++, baudrate);
}