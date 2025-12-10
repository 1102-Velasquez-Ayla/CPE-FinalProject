//Group 31
//Ammon Dold
//Sam Pizarro
//Ayla Velasquez
#include <LiquidCrystal.h>
#include <Stepper.h>
#include <RTClib.h>
#include <math.h>
#include <string.h>


#define LCD_LEN   16
#define LCD_RS    12
#define LCD_EN    11
#define LCD_D4    6
#define LCD_D5    5
#define LCD_D6    4
#define LCD_D7    3

#define REV_STEPS 2038


#define FAN_MASK  0x10

#define GLED_MASK 0x80
#define YLED_MASK 0x20
#define RLED_MASK 0x08
#define BLED_MASK 0x02

#define ST_BTN    0x08
#define RES_BTN   0x04
#define CTRL_BTN  0x02

#define PCI_MASK  0x0C    

typedef enum STATE {DISABLED, IDLE, ERROR, RUNNING} STATE;

LiquidCrystal lcd(LCD_RS, LCD_EN, LCD_D4, LCD_D5, LCD_D6, LCD_D7);
Stepper step = Stepper(REV_STEPS, 28, 26, 24, 22); 
RTC_DS3231 rtc;

STATE dev_state = DISABLED;
STATE prev_state = DISABLED; 

char lcd_buf[LCD_LEN], err_msg[LCD_LEN];
char state_map[4][16] = {"(DISABLED)", "IDLE", "ERROR", "RUNNING"};
unsigned char led_mask_map[4] = {YLED_MASK, GLED_MASK, RLED_MASK, BLED_MASK};

const unsigned int temp_threshold = 42;    
const unsigned int wtr_threshold = 200;
unsigned int wtr_level = 0;

unsigned long last_ctrl_press_ms = 0;
const unsigned long CTRL_DEBOUNCE_MS = 200;

void setup() {
  lcd.begin(16, 2);
  if (!rtc.begin()) {
   
  }
  lcd.clear();
  step.setSpeed(5);

  IO_INIT();
  ADC_INIT();
  UART0_INIT(9600);

  snprintf(lcd_buf, LCD_LEN, "Init...");
  lcd.setCursor(0,0);
  lcd.print(lcd_buf);
}

void loop() {
  DateTime now = rtc.now();


  wtr_level = ADC_READ(0);

  if (now.second() == 0) {
    load_ht(lcd_buf);
  }

  lcd.setCursor(0, 1);
  lcd.print(state_map[dev_state]);

  LED_UPDATE(dev_state);

  switch (dev_state) {
    case DISABLED:
      
      PORTB &= ~FAN_MASK;
      break;
    case IDLE:
      
      PORTB &= ~FAN_MASK;
      lcd.setCursor(0, 0);
      lcd.print(lcd_buf);

      {
        float t = read_sim_temp_f(); 
        if (t >= (float)temp_threshold) {
          dev_state = RUNNING;
        }
      }

      if (wtr_level < wtr_threshold) {
        snprintf(err_msg, LCD_LEN, "Low water!");
        dev_state = ERROR;
      }
      break;

    case ERROR:
     
      PORTB &= ~FAN_MASK;
      lcd.setCursor(0, 0);
      lcd.print(err_msg);
      break;
    case RUNNING:
      lcd.setCursor(0, 0);
      lcd.print(lcd_buf);
      
      PORTB |= FAN_MASK;

      {
        float t = read_sim_temp_f(); 
        if (t < (float)temp_threshold) {
          dev_state = IDLE;
        }
      }

      if (wtr_level < wtr_threshold) {
        snprintf(err_msg, LCD_LEN, "Low water!");
        dev_state = ERROR;
      }
      break;
  }

 
  if (!(PINB & CTRL_BTN)) {
    unsigned long now_ms = millis();
    if (now_ms - last_ctrl_press_ms > CTRL_DEBOUNCE_MS) {
      UART0_PUTSTR("\nVENT POSITION UPDATED\n");
      step.step(50);
      last_ctrl_press_ms = now_ms;
    }
  }

  if (prev_state != dev_state) {
    char serial_buf[256];
    snprintf(serial_buf, sizeof(serial_buf), "\nSTATE TRANSITION: %s -> %s\n", state_map[prev_state], state_map[dev_state]);
    UART0_PUTSTR(serial_buf);

    snprintf(serial_buf, sizeof(serial_buf), "Current Time: %02d:%02d:%02d\nCurrent Date: %d/%d/%d\n",
             now.hour(), now.minute(), now.second(), now.day(), now.month(), now.year());
    UART0_PUTSTR(serial_buf);

    if (dev_state == IDLE || dev_state == RUNNING) load_ht(lcd_buf);
    lcd.clear();
  }

  prev_state = dev_state;

  
}


ISR(PCINT0_vect) {
  
  if (!(PINB & RES_BTN)) {
  
    if (dev_state == ERROR && ADC_READ(0) >= wtr_threshold) {
      dev_state = IDLE;
    }
  } else if (!(PINB & ST_BTN)) {
    
    if (dev_state == RUNNING || dev_state == IDLE || dev_state == ERROR) {
      dev_state = DISABLED;
    } else if (dev_state == DISABLED) {
      dev_state = IDLE;
    }
  }
}


float read_sim_temp_f() {
  unsigned int adc = ADC_READ(1); 
  float temp = 30.0f + ( (float)adc * (90.0f / 1023.0f) ); 
  return temp;
}

int read_sim_humidity() {
  unsigned int adc = ADC_READ(2); 
  int hum = (int)roundf( (float)adc * (100.0f / 1023.0f) );
  if (hum < 0) hum = 0;
  if (hum > 100) hum = 100;
  return hum;
}

void load_ht(char *buf) {
  
  int h_read = read_sim_humidity();
  int t_read = (int)roundf(read_sim_temp_f());

  
  snprintf(buf, LCD_LEN, "H:%d T:%dF", h_read, t_read);
}

void LED_UPDATE(STATE state) {
  unsigned char all_leds_mask = (GLED_MASK | YLED_MASK | RLED_MASK | BLED_MASK);
  unsigned char current = PORTC & ~all_leds_mask;
  current |= (led_mask_map[state] & all_leds_mask);
  PORTC = current;
}


void IO_INIT() {

  DDRC |= GLED_MASK;
  DDRC |= YLED_MASK;
  DDRC |= RLED_MASK;
  DDRC |= BLED_MASK;


  DDRB |= FAN_MASK;

  DDRB &= ~(ST_BTN);
  PORTB |= ST_BTN;

  DDRB &= ~(RES_BTN);
  PORTB |= RES_BTN;

  DDRB &= ~(CTRL_BTN);
  PORTB |= CTRL_BTN;

 
  PCICR |= (1 << PCIE0);   
  PCMSK0 |= PCI_MASK;         
}


void ADC_INIT() {
  
  ADMUX = (ADMUX & 0x7F) | (1 << REFS0);
  
  ADCSRB &= ~(1 << MUX5);
  
  ADCSRA = (1 << ADEN) | (1 << ADPS2) | (1 << ADPS1) | (1 << ADPS0);
}


unsigned int ADC_READ(unsigned char adc_channel_num) {
 
  unsigned char admux_base = ADMUX & 0xE0; 
  unsigned char adcsrb_val = ADCSRB & ~(1 << MUX5); 

  if (adc_channel_num > 7) {
    adc_channel_num -= 8;
    adcsrb_val |= (1 << MUX5);
  }

  ADCSRB = adcsrb_val;
  ADMUX = admux_base | (adc_channel_num & 0x07);

  
  ADCSRA |= (1 << ADSC);

  
  while (ADCSRA & (1 << ADSC)) {}

  
  return ADC;
}

void UART0_INIT(unsigned long baud) {
  unsigned long FCPU = 16000000UL;
  unsigned int ubrr = (unsigned int)(FCPU / 16UL / baud - 1UL);

 
  UCSR0A = 0x00;
 
  UCSR0B = (1 << TXEN0) | (1 << RXEN0);
 
  UCSR0C = (1 << UCSZ01) | (1 << UCSZ00);

 
  UBRR0L = (uint8_t)(ubrr & 0xFF);
  UBRR0H = (uint8_t)((ubrr >> 8) & 0xFF);
}

void UART0_PUTCHAR(unsigned char c) {
 
  while (!(UCSR0A & (1 << UDRE0))) {}
  UDR0 = c;
}

void UART0_PUTSTR(const char *s) {
  for (const char *p = s; *p; ++p) {
    UART0_PUTCHAR((unsigned char)*p);
  }
}