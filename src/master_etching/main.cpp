/*============================================================
MASTER — ATmega328P
Controls: Motor 1 (Etching Unit), LCD, Button
Sends commands to Slave via I2C

Wiring:
    Button              → PB3 (press = GND, internal pull-up)
    Motor 1 IN1         → PD2 (Arduino pin 2)
    Motor 1 IN2         → PD3 (Arduino pin 3)
    Buzzer              → PB0 (Arduino pin 8)
    LCD SDA             → PC4 (shared I2C bus)
    LCD SCL             → PC5 (shared I2C bus)
    LCD addr            → 0x27
    Slave I2C addr      → 0x08
    Pull-ups            → ONE pair of 4.7kΩ to 5V on SDA & SCL
============================================================*/

#define F_CPU 16000000UL
#include <avr/io.h>
#include <avr/interrupt.h>
#include <util/twi.h>
#include <util/delay.h>
#include <stdio.h>

// ── Config ───────────────────────────────────────────────────
#define LCD_ADDR 0x27
#define SLAVE_ADDR 0x08
#define TWI_FREQ 100000UL
#define MOTOR1_TIME 20
#define DELAY_TIME 20
#define MOTOR2_TIME 20

// ── Motor 1 pins ──────────────────────────────────────────────
#define M1_IN1 PD2
#define M1_IN2 PD3

// ── Buzzer pin ────────────────────────────────────────────────
// #define BUZZER_PIN PB0

// ── I2C commands ──────────────────────────────────────────────
#define CMD_MOTOR2_ON 0x01
#define CMD_MOTOR2_OFF 0x02
#define CMD_RESET 0x03

// ── Macros ────────────────────────────────────────────────────
#define MOTOR1_ON()              \
    do                           \
    {                            \
        PORTD |= (1 << M1_IN1);  \
        PORTD &= ~(1 << M1_IN2); \
    } while (0)
#define MOTOR1_OFF()                               \
    do                                             \
    {                                              \
        PORTD &= ~((1 << M1_IN1) | (1 << M1_IN2)); \
    } while (0)
#define BUZZER_ON() (PORTB |= (1 << BUZZER_PIN))
#define BUZZER_OFF() (PORTB &= ~(1 << BUZZER_PIN))

// ── States ───────────────────────────────────────────────────
typedef enum
{
    ST_IDLE,
    ST_MOTOR1,
    ST_DELAY,
    ST_MOTOR2,
    ST_DONE
} State;

volatile State state = ST_IDLE;
volatile uint8_t sec_tick = 0;
volatile uint8_t countdown;
static volatile uint8_t ovf_cnt = 0;

// ── Timer2: 1-second tick ────────────────────────────────────
ISR(TIMER2_OVF_vect)
{
    if (++ovf_cnt >= 62)
    {
        ovf_cnt = 0;
        sec_tick = 1;
    }
}
static void timer2_init(void)
{
    TCCR2B = (1 << CS22) | (1 << CS21) | (1 << CS20);
    TIMSK2 = (1 << TOIE2);
}

// ── TWI Master ────────────────────────────────────────────────
static void twi_init(void)
{
    TWSR = 0x00;
    TWBR = (uint8_t)((F_CPU / TWI_FREQ - 16) / 2);
    TWCR = (1 << TWEN);
}
static uint8_t twi_start(void)
{
    TWCR = (1 << TWINT) | (1 << TWSTA) | (1 << TWEN);
    uint16_t timeout = 10000;
    while (!(TWCR & (1 << TWINT)) && --timeout)
        ;
    return (timeout > 0);
}
static void twi_write(uint8_t d)
{
    TWDR = d;
    TWCR = (1 << TWINT) | (1 << TWEN);
    uint16_t timeout = 10000;
    while (!(TWCR & (1 << TWINT)) && --timeout)
        ;
}
static void twi_stop(void)
{
    TWCR = (1 << TWINT) | (1 << TWSTO) | (1 << TWEN);
    uint16_t timeout = 10000;
    while ((TWCR & (1 << TWSTO)) && --timeout)
        ;
}

// ── Send command to Slave (with retry) ───────────────────────
static void slave_send(uint8_t cmd)
{
    uint8_t attempts = 3;
    while (attempts--)
    {
        if (!twi_start())
        {
            twi_stop();
            _delay_ms(1);
            continue;
        }
        uint8_t status = TWSR & 0xF8;
        if (status != 0x08 && status != 0x10)
        {
            twi_stop();
            _delay_ms(1);
            continue;
        }

        twi_write((SLAVE_ADDR << 1) | 0);
        status = TWSR & 0xF8;
        if (status != 0x18)
        {
            twi_stop();
            _delay_ms(1);
            continue;
        }

        twi_write(cmd);
        twi_stop();
        return;
    }
    twi_stop();
}

// ── LCD ───────────────────────────────────────────────────────
#define LCD_BL 0x08
#define LCD_EN 0x04
#define LCD_RS 0x01

static void lcd_pcf_write(uint8_t b)
{
    twi_start();
    twi_write(LCD_ADDR << 1);
    twi_write(b | LCD_BL);
    twi_stop();
}
static void lcd_pulse(uint8_t b)
{
    lcd_pcf_write(b | LCD_EN);
    _delay_us(1);
    lcd_pcf_write(b & ~LCD_EN);
    _delay_us(50);
}
static void lcd_send(uint8_t data, uint8_t rs)
{
    uint8_t f = rs ? LCD_RS : 0;
    lcd_pulse((data & 0xF0) | f);
    lcd_pulse(((data << 4) & 0xF0) | f);
}
static void lcd_cmd(uint8_t c)
{
    lcd_send(c, 0);
    _delay_ms(2);
}
static void lcd_char(char c) { lcd_send((uint8_t)c, 1); }
static void lcd_init(void)
{
    _delay_ms(50);
    lcd_pcf_write(0x30);
    _delay_ms(5);
    lcd_pulse(0x30);
    _delay_ms(1);
    lcd_pulse(0x30);
    _delay_ms(1);
    lcd_pulse(0x20);
    _delay_ms(1);
    lcd_cmd(0x28);
    lcd_cmd(0x0C);
    lcd_cmd(0x06);
    lcd_cmd(0x01);
}
static void lcd_goto(uint8_t col, uint8_t row)
{
    lcd_cmd(0x80 | (col + (row ? 0x40 : 0)));
}
static void lcd_print(const char *s)
{
    while (*s)
        lcd_char(*s++);
}
static void lcd_clear(void)
{
    lcd_cmd(0x01);
    _delay_ms(2);
}

// ── Buzzer: 3 short beeps ─────────────────────────────────────
// static void buzzer_beep(void)
// {
//     uint8_t i;
//     for (i = 0; i < 3; i++)
//     {
//         BUZZER_ON();
//         _delay_ms(200);
//         BUZZER_OFF();
//         _delay_ms(150);
//     }
// }

// ── Button ────────────────────────────────────────────────────
static void button_init(void)
{
    DDRB &= ~(1 << PB3);
    PORTB |= (1 << PB3);
}
static uint8_t button_pressed(void)
{
    if (!(PINB & (1 << PB3)))
    {
        _delay_ms(30);
        if (!(PINB & (1 << PB3)))
        {
            while (!(PINB & (1 << PB3)))
                ;
            return 1;
        }
    }
    return 0;
}

// ── Reset ─────────────────────────────────────────────────────
static void do_reset(void)
{
    MOTOR1_OFF();
    // BUZZER_OFF();
    slave_send(CMD_MOTOR2_OFF);
    _delay_ms(10);
    slave_send(CMD_MOTOR2_OFF);
    _delay_ms(10);
    countdown = 0;
    ovf_cnt = 0;
    sec_tick = 0;
    state = ST_IDLE;
    lcd_clear();
    lcd_goto(0, 0);
    lcd_print("  SYSTEM READY  ");
    lcd_goto(0, 1);
    lcd_print(" Press Button.. ");
}

static void motor_init(void)
{
    DDRD |= (1 << M1_IN1) | (1 << M1_IN2);
    MOTOR1_OFF();
}
// static void buzzer_init(void)
// {
//     DDRB |= (1 << BUZZER_PIN);
//     BUZZER_OFF();
// }

// ── Main ─────────────────────────────────────────────────────
int main(void)
{
    twi_init();
    timer2_init();
    button_init();
    motor_init();
    // buzzer_init();
    sei();

    lcd_init();
    lcd_clear();
    lcd_goto(0, 0);
    lcd_print("  SYSTEM READY  ");
    lcd_goto(0, 1);
    lcd_print(" Press Button.. ");

    char buf[17];

    while (1)
    {

        // ── IDLE ─────────────────────────────────────────────
        if (state == ST_IDLE && button_pressed())
        {
            MOTOR1_ON();
            countdown = MOTOR1_TIME;
            ovf_cnt = 0;
            sec_tick = 0;
            state = ST_MOTOR1;
            lcd_clear();
            lcd_goto(0, 0);
            lcd_print("Etching Unit ON ");
            lcd_goto(0, 1);
            lcd_print("Time left: 20s  ");
        }

        // ── MOTOR 1 ───────────────────────────────────────────
        if (state == ST_MOTOR1)
        {
            if (button_pressed())
            {
                do_reset();
                continue;
            }
            if (sec_tick)
            {
                sec_tick = 0;
                if (countdown > 0)
                    countdown--;
                lcd_goto(0, 0);
                lcd_print("Etching Unit ON ");
                lcd_goto(0, 1);
                snprintf(buf, sizeof(buf), "Time left: %2ds  ", (int)countdown);
                lcd_print(buf);

                if (countdown == 0)
                {
                    MOTOR1_OFF();

                    // beep BEFORE transitioning to delay
                    lcd_clear();
                    lcd_goto(0, 0);
                    lcd_print("Etching Unit    ");
                    lcd_goto(0, 1);
                    lcd_print(" Etching Ready! ");
                    // buzzer_beep();

                    countdown = DELAY_TIME;
                    ovf_cnt = 0;
                    sec_tick = 0;
                    state = ST_DELAY;
                    lcd_clear();
                    lcd_goto(0, 0);
                    lcd_print("Etching: STOPPED");
                    lcd_goto(0, 1);
                    lcd_print("Delay:     20s  ");
                }
            }
        }

        // ── DELAY ─────────────────────────────────────────────
        if (state == ST_DELAY)
        {
            if (button_pressed())
            {
                do_reset();
                continue;
            }
            if (sec_tick)
            {
                sec_tick = 0;
                if (countdown > 0)
                    countdown--;
                lcd_goto(0, 0);
                lcd_print("Etching: STOPPED");
                lcd_goto(0, 1);
                snprintf(buf, sizeof(buf), "Delay:     %2ds  ", (int)countdown);
                lcd_print(buf);

                if (countdown == 0)
                {
                    // send command FIRST, then update display
                    slave_send(CMD_MOTOR2_ON);
                    _delay_ms(10);
                    countdown = MOTOR2_TIME;
                    ovf_cnt = 0;
                    sec_tick = 0;
                    state = ST_MOTOR2;
                    lcd_clear();
                    lcd_goto(0, 0);
                    lcd_print("Travelator ON   ");
                    lcd_goto(0, 1);
                    lcd_print("Time left: 20s  ");
                }
            }
        }

        // ── MOTOR 2 (master times, slave drives) ─────────────
        if (state == ST_MOTOR2)
        {
            if (button_pressed())
            {
                do_reset();
                continue;
            }
            if (sec_tick)
            {
                sec_tick = 0;
                if (countdown > 0)
                    countdown--;
                lcd_goto(0, 0);
                lcd_print("Travelator ON   ");
                lcd_goto(0, 1);
                snprintf(buf, sizeof(buf), "Time left: %2ds  ", (int)countdown);
                lcd_print(buf);

                if (countdown == 0)
                {
                    // stop slave FIRST, then beep
                    slave_send(CMD_MOTOR2_OFF);
                    _delay_ms(10);
                    slave_send(CMD_MOTOR2_OFF); // double send for reliability
                    _delay_ms(10);

                    lcd_clear();
                    lcd_goto(0, 0);
                    lcd_print("Travelator STOP ");
                    lcd_goto(0, 1);
                    lcd_print("   ** DONE! **  ");
                    buzzer_beep(); // short beep, no blocking issue

                    state = ST_DONE;
                    lcd_clear();
                    lcd_goto(0, 0);
                    lcd_print("Travelator STOP ");
                    lcd_goto(0, 1);
                    lcd_print("Press to RESET! ");
                }
            }
        }

        // ── DONE ──────────────────────────────────────────────
        if (state == ST_DONE)
        {
            if (button_pressed())
            {
                do_reset();
            }
        }
    }
}