/*
 * Laboratorio 6
 * Josué Castro
 */
#define F_CPU 16000000UL
#include <avr/io.h>
#include <avr/interrupt.h>
#include <stdint.h>

// UART 
#define BAUD 115200UL
static inline void uart_init(void) {
    // 115200 de baudrate
    UCSR0A |= _BV(U2X0);
    uint16_t ubrr = (uint16_t)(F_CPU / (8UL * BAUD) - 1UL);
    UBRR0H = (uint8_t)(ubrr >> 8);
    UBRR0L = (uint8_t)(ubrr & 0xFF);
    //TX habilitado
	
    UCSR0B = _BV(TXEN0); 
    UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
}

// Cola TX sin bloqueo (usa interrupción UDRE)
volatile char tx_q[16];
volatile uint8_t q_head = 0, q_tail = 0;

static inline uint8_t q_next(uint8_t i){ return (uint8_t)((i+1u) & 0x0F); }

static inline void tx_start_if_idle(void){
    // Si registro vacío y no hay transmisión en curso, dispare UDRE si hay datos
    if ( (UCSR0A & _BV(UDRE0)) && (q_head != q_tail) ) {
        UDR0 = tx_q[q_tail];
        q_tail = q_next(q_tail);
        // habilitar interrupción UDRE para continuar sacando datos 
        UCSR0B |= _BV(UDRIE0);
    }
}

static inline void uart_write_char(char c){
    uint8_t next = q_next(q_head);
    while (next == q_tail) { /* cola llena ? espera breve (muy raro) */ }
    tx_q[q_head] = c;
    q_head = next;
    tx_start_if_idle();
}

ISR(USART_UDRE_vect){
    if (q_head == q_tail) {
        // detener interrupción si la cola esta vacía 
        UCSR0B &= (uint8_t)~_BV(UDRIE0);
    } else {
        UDR0 = tx_q[q_tail];
        q_tail = q_next(q_tail);
    }
}

/* ========= Botones PD2..PD7 con pull-up ========= */
#define BTN_MASK  ((1<<PD2)|(1<<PD3)|(1<<PD4)|(1<<PD5)|(1<<PD6)|(1<<PD7))
#define CODE_UP     'U'   // PD2
#define CODE_DOWN   'D'   // PD3
#define CODE_LEFT   'L'   // PD4
#define CODE_RIGHT  'R'   // PD5
#define CODE_A      'A'   // PD6
#define CODE_B      'B'   // PD7

volatile uint8_t prev_state = 0xFF;   // estado anterior de PD2..PD7 (idle=1) 
volatile uint8_t pending_mask = 0;    
volatile uint8_t debounce_ms = 0;     // contador de debounce


// Timer0 CTC a 1 ms para debounce
static inline void t0_init_1ms(void){
    //OCR0A comparará cada 1 ms
    TCCR0A = _BV(WGM01);              /* CTC */
    TCCR0B = _BV(CS01) | _BV(CS00);   /* prescaler 64 */
    OCR0A  = 249;                     /* 1 ms */
    TIMSK0 = _BV(OCIE0A);             /* habilitar interrupción compare A */
}

// Pin Change Interrupt en PORTD 
static inline void buttons_init_pcint(void){
    // PD2..PD7 entradas con pull-up
    DDRD  &= (uint8_t)~BTN_MASK;
    PORTD |= BTN_MASK;

    prev_state = (PIND & BTN_MASK);

    // Habilitar pin change en PORTD
    PCICR  |= _BV(PCIE2);             
    // Habilitar PCINT en bits PD2..PD7 (PCINT18..PCINT23) */
    PCMSK2 |= (uint8_t)(BTN_MASK);   
}

/* ===== Mapeo pin->código ===== */
static inline char code_for_bit(uint8_t bit){
    switch (bit){
        case PD2: return CODE_UP;
        case PD3: return CODE_DOWN;
        case PD4: return CODE_LEFT;
        case PD5: return CODE_RIGHT;
        case PD6: return CODE_A;
        case PD7: return CODE_B;
        default:  return 0;
    }
}

/* ===== ISR: cambio en PORTD (cualquier flanco) ===== */
ISR(PCINT2_vect){
    uint8_t cur = (PIND & BTN_MASK);
    /* flancos 1->0 = presionado (activo-bajo) */
    uint8_t pressed_edges = (uint8_t)((prev_state ^ cur) & (~cur) & BTN_MASK);
    if (pressed_edges){
        pending_mask |= pressed_edges;    /* marca para validar con debounce */
        debounce_ms = 20;                 /* 20 ms de antirrebote */
    }
    prev_state = cur;
}

/* ===== ISR: Timer0 cada 1 ms para validar debounce ===== */
ISR(TIMER0_COMPA_vect){
    if (debounce_ms){
        if (--debounce_ms == 0){
            uint8_t cur = (PIND & BTN_MASK);
            /* confirma LOW sostenido tras debounce */
            uint8_t confirmed = (uint8_t)((~cur) & pending_mask & BTN_MASK);
            if (confirmed){
                //emitir un carácter por cada botón confirmado 
                if (confirmed & (1<<PD2)) uart_write_char(code_for_bit(PD2));
                if (confirmed & (1<<PD3)) uart_write_char(code_for_bit(PD3));
                if (confirmed & (1<<PD4)) uart_write_char(code_for_bit(PD4));
                if (confirmed & (1<<PD5)) uart_write_char(code_for_bit(PD5));
                if (confirmed & (1<<PD6)) uart_write_char(code_for_bit(PD6));
                if (confirmed & (1<<PD7)) uart_write_char(code_for_bit(PD7));
            }
            pending_mask = 0; // limpiar pendientes
        }
    }
}

int main(void){
    uart_init();
    t0_init_1ms();
    buttons_init_pcint();
    sei(); 
}
