/*============================================================
SLAVE — ATmega328P
Controls: Motor 2 (Travelator Unit)

Wiring:
    Motor 2 IN3  → PD4 (Arduino pin 4)
    Motor 2 IN4  → PD5 (Arduino pin 5)
    SDA          → PC4
    SCL          → PC5
    Slave addr   → 0x08
============================================================*/

#define F_CPU 16000000UL
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/delay.h>

#define SLAVE_ADDR 0x08
#define CMD_MOTOR2_ON 0x01
#define CMD_MOTOR2_OFF 0x02
#define CMD_RESET 0x03

#define M2_IN3 PD4
#define M2_IN4 PD5

#define MOTOR2_ON()              \
    do                           \
    {                            \
        PORTD |= (1 << M2_IN3);  \
        PORTD &= ~(1 << M2_IN4); \
    } while (0)
#define MOTOR2_OFF()                               \
    do                                             \
    {                                              \
        PORTD &= ~((1 << M2_IN3) | (1 << M2_IN4)); \
    } while (0)

volatile uint8_t cmd_received = 0;
volatile uint8_t pending_cmd = 0xFF;

// ── TWI Slave ISR ─────────────────────────────────────────────
ISR(TWI_vect)
{
    uint8_t status = TWSR & 0xF8;
    switch (status)
    {
    case 0x60:
    case 0x68:
        TWCR = (1 << TWEN) | (1 << TWIE) | (1 << TWINT) | (1 << TWEA);
        break;
    case 0x80:
    case 0x88:
        pending_cmd = TWDR;
        cmd_received = 1;
        TWCR = (1 << TWEN) | (1 << TWIE) | (1 << TWINT) | (1 << TWEA);
        break;
    case 0xA0:
        TWCR = (1 << TWEN) | (1 << TWIE) | (1 << TWINT) | (1 << TWEA);
        break;
    default:
        TWCR = (1 << TWEN) | (1 << TWIE) | (1 << TWINT) | (1 << TWEA) | (1 << TWSTO);
        break;
    }
}

// ── TWI Slave init ────────────────────────────────────────────
static void twi_slave_init(void)
{
    TWAR = (SLAVE_ADDR << 1);
    TWCR = (1 << TWEN) | (1 << TWIE) | (1 << TWINT) | (1 << TWEA);
}

// ── Motor 2 init ─────────────────────────────────────────────
static void motor_init(void)
{
    DDRD |= (1 << M2_IN3) | (1 << M2_IN4);
    MOTOR2_OFF();
}

// ── Bus lockup recovery ───────────────────────────────────────
static void twi_recover(void)
{
    TWCR = 0;
    DDRC |= (1 << PC5);
    PORTC &= ~(1 << PC5);
    for (uint8_t i = 0; i < 9; i++)
    {
        PORTC |= (1 << PC5);
        _delay_us(5);
        PORTC &= ~(1 << PC5);
        _delay_us(5);
    }
    PORTC |= (1 << PC5);
    DDRC &= ~(1 << PC5);
    _delay_ms(1);
    twi_slave_init();
}

// ── Main ─────────────────────────────────────────────────────
int main(void)
{
    motor_init();
    twi_slave_init();
    sei();

    uint16_t lockup_timer = 0;
    uint32_t motor2_on_ticks = 0;
    uint8_t motor2_running = 0;

    while (1)
    {

        // ── Process received command ──────────────────────────
        if (cmd_received)
        {
            cmd_received = 0;
            uint8_t cmd = pending_cmd;
            pending_cmd = 0xFF;

            switch (cmd)
            {
            case CMD_MOTOR2_ON:
                MOTOR2_ON();
                motor2_running = 1;
                motor2_on_ticks = 0;
                break;
            case CMD_MOTOR2_OFF:
            case CMD_RESET:
                MOTOR2_OFF();
                motor2_running = 0;
                motor2_on_ticks = 0;
                break;
            default:
                break;
            }
            lockup_timer = 0;
        }

        // ── Safety cutoff: force OFF after 25 seconds ─────────
        if (motor2_running)
        {
            if (++motor2_on_ticks >= 25000UL)
            {
                MOTOR2_OFF();
                motor2_running = 0;
                motor2_on_ticks = 0;
            }
        }

        // ── Bus lockup watchdog ───────────────────────────────
        _delay_ms(1);
        if (++lockup_timer >= 500)
        {
            lockup_timer = 0;
            if (!(PINC & (1 << PC4)))
            {
                twi_recover();
            }
        }
    }
}