#include <nrfx.h>
#include <nrf.h>
#include <nrf_gpio.h>
#include <string.h>
#include <stdio.h>
#include "functions.h"
#include "dwt.h"

#define LED1 28
#define LED2 29
#define LED3 30
#define LED4 31
#define LED_OFF 1
#define LED_ON  0

#define PIN_BB_TX 38
#define PIN_RTS_0 19    /* P0.19, RTS från nRF till J-link (VCOM0) */

#define BUTTON_1 23
#define BUTTON_2 24

/* Driver-instanser: UARTE0 = PC (USB), UARTE1 = Raspberry Pi */
nrfx_uarte_t instance_0 = NRFX_UARTE_INSTANCE(0);
nrfx_uarte_t instance_1 = NRFX_UARTE_INSTANCE(1);

/* Bygger rader tecken för tecken. Returnerar true när en hel rad är klar. */
typedef struct {
    char buf[MAX_STRING_LENGTH];
    uint8_t idx;
} line_t;

static bool line_feed(line_t *l, uint8_t c)
{
    if (c == '\r' || c == '\n')
    {
        if (l->idx == 0)
            return false;           /* ignorera tomma rader / \r\n-par */
        l->buf[l->idx] = '\0';
        l->idx = 0;
        return true;
    }
    if (l->idx < MAX_STRING_LENGTH - 1)
        l->buf[l->idx++] = (char)c;
    return false;
}

static void leds_init(void)
{
    const uint8_t leds[] = { LED1, LED2, LED3, LED4 };
    for (int i = 0; i < 4; i++)
    {
        nrf_gpio_cfg_output(leds[i]);
        nrf_gpio_pin_write(leds[i], LED_OFF);
    }
    nrf_gpio_cfg_input(BUTTON_1, NRF_GPIO_PIN_PULLUP);
    nrf_gpio_cfg_input(BUTTON_2, NRF_GPIO_PIN_PULLUP);
}

int main(void)
{
    static line_t line_pc, line_pi;
    uint8_t c;
    bool btn1_prev = true;   /* knappar är active-low (1 = ej nedtryckt) */


    char echoBuffer[2];
    char msg[4];
    leds_init();

    nrf_gpio_cfg_output(PIN_RTS_0);   /* RTS = Request To Send, signal från nRF till J-link */
    nrf_gpio_pin_clear(PIN_RTS_0);      /* sätt låg = "jag vill skicka" */

    uart_init();
    // dwt_init();
    // uint32_t t = dwt_get_cycle();

    // char msg[100];
    // sprintf((char *)msg, "Startar main() vid cykel %lu\n", t + SystemCoreClock);
    // uart_send_line(&instance_0, msg);

    // dwt_delay_until_cycle(t + SystemCoreClock);   /* ca 1 sekund */
    nrf_gpio_pin_write(LED3, LED_ON);             /* tänds om väntan returnerar */

    nrfx_systick_init();

    // Initiera bit-bang-pinnen en gång och låt linjen vara hög en stund
    nrf_gpio_cfg_output(PIN_BB_TX);
    nrf_gpio_pin_set(PIN_BB_TX);
    nrfx_systick_delay_ms(10);

    // uart_send(&instance_0, "\033c");
    // uart_send_line(&instance_1, "Hej fran nRF5340!");
    // uart_send_line(&instance_0, "Skicka till Raspberry Pi:");
    uart_bb_send(PIN_BB_TX, "Hej med Bit-Bang!", 115200);
    uart_bb_send(PIN_BB_TX, "\r\nTest 1", 115200);

    /*
    Bit-Conv(data){
        for (i stega){
            (data >> i) & 1;
            if((data >> i) & 1){
                skicka över 1;
            }
            else
                skicka över 0;
        }
    }
    */
    
    void bitConv(uint8_t data){
        
    }



    while (1)
    {
        // uart_send_line(&instance_0, "Skriv nÃ¥got i PuTTY\0");
        // nrf_gpio_pin_toggle(LED4);  /* tänds/släcks per loopvarv */
        // printf("Skriv nÃ¥got i PuTTY (eller annan terminal) och tryck Enter: ");
        // while (uart0_get_byte(&c))  /* vänta tills ett tecken kommer in */
        if (uart0_get_byte(&c))  /* vänta tills ett tecken kommer in */
        {
            // c = c & 4;
            echoBuffer[0] = c;
            echoBuffer[1] = '\0';

            // msg[0] = 'r';
            // msg[1] = '\0';
            // uart_send(&instance_0, echoBuffer);           /* eko tillbaka till PuTTY */
            uart_bb_tx(PIN_BB_TX, echoBuffer[0], 115200);
            while(nrfx_uarte_tx_in_progress(&instance_1)) {}  /* vänta tills sändning är klar */
            nrf_gpio_pin_toggle(LED1);  /* tänd LED1 när vi skickar via bit-bang */
            uart_send(&instance_0, "\r\nFran PC: ");
            uart_send_line(&instance_0, echoBuffer);          /* lägg på radb
            
            // if (c == '\r'){
            //     // uart_send_line(&instance_0, "in c==r");          /* lägg på radbrytning */
            //     uart_bb_send(PIN_BB_TX, "\r\n", 115200);
            // }
            // else{
            //     // nrf_gpio_pin_toggle(LED4);           /* tänds/släcks per mottaget tecken */
            //     uart_bb_tx(PIN_BB_TX, echoBuffer[0], 115200); // <-- Här så stannar den och skickar inget till Raspberry Pi. Det är som att den fastnar i uart_bb_send och inte kommer vidare. Kanske fast i uart_handlers
            //     // nrf_gpio_pin_toggle(LED4);  /* tänd LED4 när vi skickar via bit-bang */
            // }
            // uart_send(&instance_0, "Fran PC: ");
            // // uart_send_line(&instance_0, (char[]){(char)c, '\0'});
            // nrf_gpio_pin_toggle(LED1);              /* tänds/släcks per mottaget tecken */
            // nrf_gpio_pin_toggle(LED2);              /* tänds/släcks per mottaget tecken */
        
            // char echo[2] = { (char)c, '\0' };       /* uart_send vill ha en '\0'-terminerad sträng */
            // uart_send(&instance_0, echo);           /* eko tillbaka till PuTTY */
        }

        /*
        
        Gå in till Tredje biten, men kanske tvärtom.
        If(1) switch to 0.
        
        */

        if (uart1_get_byte(&c))  /* vänta tills ett tecken kommer in */
        {
            echoBuffer[0] = c;
            echoBuffer[1] = '\0';

            // msg[0] = 'p';
            // msg[1] = '\0';
            c = c & 0xDF;

            uart_bb_tx(PIN_BB_TX, c, 115200);
            while(nrfx_uarte_tx_in_progress(&instance_0)) {}  /* vänta tills sändning är klar */
            nrf_gpio_pin_toggle(LED2);  /* tänd LED2 när vi skickar via bit-bang */
            uart_send(&instance_0, "\r\nFran Pi: ");
            uart_send_line(&instance_0, echoBuffer);     
            
            //Bit-Conv func
            // bitConv(c);
            uint8_t bitmap[10]; //= { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
        
            for(int i=0; i<8; i++){
                // 7-i
                bitmap[i] = (c & (1 << i)) ? 1 : 0;
                // if((data >> i) & 1){
                //     uart_bb_tx(PIN_BB_TX, "1", 115200);
                // }
                // else{
                //     uart_bb_tx(PIN_BB_TX, "0", 115200);
                // }
                //uart_bb_send
                //uart_send(&instance_0, 1/0");
            }
            // sprintf("Bitmap: ", bitmap);
            // uart_send_line(&instance_0, bitmap);
            bitmap[8] = '\r';
            bitmap[9] = '\n';
            // uart_bb_send(PIN_BB_TX, bitmap, 115200);

            uart_send(&instance_0, "\r\nBitmap: ");
            for(int i=0; i<8; i++){
                sprintf(msg, "%d", bitmap[i]);
                uart_send(&instance_0, msg);
            }
            
            //uart_bb
            uart_bb_send(PIN_BB_TX, "\r\nBITMAP: ", 115200);
            while(nrfx_uarte_tx_in_progress(&instance_0)) {}  /* vänta tills sändning är klar */

            for(int i=0; i<8; i++){
                if(bitmap[i] == 1){
                    uart_bb_send(PIN_BB_TX, "1", 115200);
                }
                else{
                    uart_bb_send(PIN_BB_TX, "0", 115200);
                }
                while(nrfx_uarte_tx_in_progress(&instance_0)) {}
            }
            uart_bb_send(PIN_BB_TX, "\r\n", 115200);
            while(nrfx_uarte_tx_in_progress(&instance_0)) {}  /* vänta tills sändning är klar */  

            // uart_bb_send(PIN_BB_TX, bitmap, 115200);
            // while(nrfx_uarte_tx_in_progress(&instance_0)) {}  /* vänta tills sändning är klar */
            // nrf_gpio_pin_toggle(LED4);


        }
        // while (1)
        // {
        // }


        // /* PC (UARTE0) -> Raspberry Pi (UARTE1) */
        // while (uart0_get_byte(&c))
        // {
        //     if (line_feed(&line_pc, c))
        //     {
        //         uart_send_line(&instance_1, line_pc.buf);
        //         nrf_gpio_pin_toggle(LED1);
        //     }
        // }

        // /* Raspberry Pi (UARTE1) -> PC (UARTE0) */
        // while (uart1_get_byte(&c))
        // {
        //     if (line_feed(&line_pi, c))
        //     {
        //         uart_send(&instance_0, "Fran Pi: ");
        //         uart_send_line(&instance_0, line_pi.buf);
        //         nrf_gpio_pin_toggle(LED2);
        //     }
        // }

        // /* Knapp 1: skicka testmeddelande till Pi:n */
        // bool btn1 = nrf_gpio_pin_read(BUTTON_1);
        // if (btn1_prev && !btn1)
        // {
        //     uart_send_line(&instance_1, "Knapp 1 nedtryckt pa nRF5340");
        //     nrf_gpio_pin_toggle(LED3);
        //     for (volatile uint32_t d = 0; d < 300000; d++) {}   /* enkel debounce */
        // }
        // btn1_prev = btn1;
        // if(uart0_get_byte(&c))
        // {
        //     uart_bb_tx(PIN_BB_TX, 'H', 115200);
        // }

        // if(uart1_get_byte(&c))
        // {
        //     // uart_bb_tx(PIN_BB_TX, 'H', 115200);
        //     uart_bb_tx(PIN_BB_TX, 'e', 115200);
        //     // uart_bb_tx(PIN_BB_TX, 'j', 115200);

        // }
    }
}