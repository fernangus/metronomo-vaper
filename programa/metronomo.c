/* Metronomo - placa MRG009-Y54-V1.3 (Puya C616EE15, familia PY32F0, 24 KB / 2 KB)
 *
 * Encoder HW-040 con la alimentacion INVERTIDA a proposito (contactos a positivo):
 *   + -> M1-   GND -> M1+   CLK -> M1G   DT -> M2G   SW -> H2+
 *
 *   girar                   -> BPM (30-199); rapido, de 4 en 4
 *   pulsar                  -> siguiente compas (2,3,4,5,6)
 *   mantener pulsado y girar-> volumen 0-6 (0 = mudo)
 *   mantener pulsado 6 s    -> apagar (desde el segundo 2, cuenta atras 4,3,2,1)
 *   apagado: pulsar o girar -> encender
 * Zumbador magnetico con diodo entre H1+ y H1-.
 */
#include <stdint.h>
#define R(a)   (*(volatile uint32_t *)(a))
#define GA 0x50000000u
#define GB 0x50000400u
#define GF 0x50001400u
#define MODER 0x00
#define PUPDR 0x0C
#define IDR   0x10
#define BSRR  0x18
#define RCC   0x40021000u
#define ADC   0x40012400u
#define EXTI  0x40021800u
#define PWR   0x40007000u
#define SYST  0xE000E010u
#define SCB   0xE000ED00u
#define TIM3  0x40000400u
#define MINUTO 600000u               /* pasos de 100 us en un minuto */
#define MOSFETS ((1u<<1)|(1u<<3))    /* PA1 y PA3: alto = apagado */
#define MV_CORTE 3100u               /* por debajo se apaga */

#define M1(m,p) (((uint32_t)((m)>>(p))&1u)<<(2*(p)))
#define M2(m) (M1(m,0)|M1(m,1)|M1(m,2)|M1(m,3)|M1(m,4)|M1(m,5)|M1(m,6)|M1(m,7)|\
  M1(m,8)|M1(m,9)|M1(m,10)|M1(m,11)|M1(m,12)|M1(m,13)|M1(m,14)|M1(m,15))
#define L(a,b,f) {a,b,f,0,M2(a),M2(b),M2(f)}
#define ALLA 0x9F01u   /* PA0, PA8-PA12, PA15 */
#define ALLB 0x01FCu   /* PB2-PB8 */
#define ALLF 0x0018u   /* PF3, PF4 */

typedef struct { uint16_t a,b,f,x; uint32_t ma,mb,mf; } linea_t;
static const linea_t LIN[10] = {
  L(1u<<8, 1u<<2, 0), L((1u<<9)|(1u<<10),0,0), L((1u<<11)|(1u<<12),0,0),
  L(1u<<15,0,0), L(0,1u<<3,0), L(0,1u<<4,0), L(0,1u<<5,0),
  L(0,(1u<<6)|(1u<<7),0), L(0,1u<<8,1u<<4), L(1u<<0,0,1u<<3) };
static const uint8_t DIG[10] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};

static volatile uint16_t cuadro[8];  /* lo que muestra la interrupcion */
static uint16_t nuevo[8];            /* donde se dibuja */
static volatile uint32_t tic, tono, tono_si, tono_no, vol = 6, sw;   /* sw = encoder pulsado */
static volatile int32_t clics;       /* pasos del encoder, con signo */
static uint32_t bpm = 90, compas = 4, tiempo, acc, visto, previa;

uint32_t __aeabi_uidiv(uint32_t n, uint32_t d);
__attribute__((noinline,used)) uint32_t __aeabi_uidiv(uint32_t n, uint32_t d) {
  uint32_t q = 0, r = 0;
  for (int i = 31; i >= 0; i--) { r = (r << 1) | ((n >> i) & 1u); q <<= 1; if (r >= d) { r -= d; q |= 1u; } }
  return q;
}

__attribute__((naked,used)) void __aeabi_uidivmod(void) {   /* r0 = cociente, r1 = resto */
  __asm volatile("push {r0, r1, r4, lr}\n bl __aeabi_uidiv\n pop {r2, r3, r4}\n"
                 "muls r3, r0, r3\n subs r1, r2, r3\n pop {pc}\n");
}

/* ---------- pantalla ---------- */
static void luz(uint32_t i) {
  i--; uint32_t p = i / 9u, k = i - p * 9u;
  if (k >= p) k++;
  nuevo[p] |= (uint16_t)(1u << k);
}
static void digito(uint32_t base, uint32_t n) {
  for (uint32_t s = 0; s < 7; s++) if (DIG[n] & (1u << s)) luz(base + s);
}
static void numero(uint32_t n) {
  uint32_t c = n / 100u, d, u; n -= c * 100u; d = n / 10u; u = n - d * 10u;
  if (c) { luz(0x08); luz(0x09); }
  if (c || d) digito(0x01, d);
  digito(0x0A, u);
}
static void limpia(void) { for (uint32_t i = 0; i < 8; i++) nuevo[i] = 0; }
static void ensena(void) { for (uint32_t i = 0; i < 8; i++) cuadro[i] = nuevo[i]; }
static void suelta_pantalla(void) {
  R(GA+MODER) &= ~(3u*M2(ALLA)); R(GB+MODER) &= ~(3u*M2(ALLB)); R(GF+MODER) &= ~(3u*M2(ALLF));
}

/* Tono: TIM3 alterna encendido y apagado. Tiene mas prioridad que la pantalla y no toca el ritmo. */
__attribute__((used)) void TIM3_Handler(void) {
  static uint32_t alto;
  R(TIM3+0x10) = 0;
  if (tono && tono_si < 500u) {                        /* volumen bajo: pulso corto, contado aqui mismo */
    uint32_t k = tono_si / 4u;
    alto = 0; R(TIM3+0x2C) = tono_no + tono_si + 1u;
    R(GA+BSRR) = MOSFETS << 16;
    __asm volatile("1: subs %0, #1\n bne 1b" : "+l"(k) : : "cc");
    R(GA+BSRR) = MOSFETS; }
  else if (tono && !alto) { alto = 1; R(GA+BSRR) = MOSFETS << 16; R(TIM3+0x2C) = tono_si; }
  else { alto = 0; R(GA+BSRR) = MOSFETS; R(TIM3+0x2C) = tono_no; }
}

__attribute__((used)) void SysTick_Handler(void) {
  static uint32_t p;
  static uint32_t espera_sw, cnt, cuad; static int32_t cuarto;
  if (tono) { espera_sw = 600; if (!--tono) { R(TIM3) = 0; R(GA+BSRR) = MOSFETS; } }
  else R(GA+BSRR) = MOSFETS;                           /* seguro: en silencio, siempre apagado */
  uint32_t in = R(GA+IDR);
  /* pulsador por H2 (PA2 o PA4): solo se lee en silencio, porque los pitidos tambien mueven H2 */
  if (espera_sw) espera_sw--;
  else { uint32_t w = (in & 0x14u) ? 1u : 0u; if (w == sw) cnt = 0; else if (++cnt > 200u) { sw = w; cnt = 0; } }
  /* giro: cuatro cuartos por clic, con reposo en 00 */
  uint32_t q = (in >> 6) & 3u;
  if (q != (cuad & 3u)) {
    cuad = ((cuad << 2) | q) & 15u;
    if (cuad == 1u || cuad == 7u || cuad == 14u || cuad == 8u) cuarto++;
    else if (cuad == 2u || cuad == 11u || cuad == 13u || cuad == 4u) cuarto--;
    if (!q) { if (cuarto >= 2) clics--; else if (cuarto <= -2) clics++;   /* a la derecha sube */ cuarto = 0; }
  }
  tic++;
  uint32_t a=0,b=0,f=0, h=cuadro[p], ma=LIN[p].ma, mb=LIN[p].mb, mf=LIN[p].mf;
  suelta_pantalla();
  p = (p + 1) & 7;
  if (!h) return;
  const linea_t *l = LIN;
  for (; h; h >>= 1, l++) if (h & 1u) { a|=l->a; b|=l->b; f|=l->f; ma|=l->ma; mb|=l->mb; mf|=l->mf; }
  R(GA+BSRR) = a | ((ALLA & ~a) << 16);
  R(GB+BSRR) = b | ((ALLB & ~b) << 16);
  R(GF+BSRR) = f | ((ALLF & ~f) << 16);
  R(GA+MODER) |= ma; R(GB+MODER) |= mb; R(GF+MODER) |= mf;
}

/* ---------- entradas, reloj y bateria ---------- */
static uint32_t cargando(void) { return (R(GB+IDR) >> 1) & 1u; }
static void espera(uint32_t t) { uint32_t i = tic; while (tic - i < t) { } }
static void reloj(void) {                              /* HSI 24 MHz con el ajuste de fabrica */
  R(RCC+0x04) = (R(RCC+0x04) & ~0xFFFFu) | 0x8000u | (*(volatile uint16_t *)0x1FFF0F10u & 0x1FFFu);
  R(SYST+4) = 2399; R(SYST+8) = 0; R(SYST) = 7;
}
static uint32_t milivoltios(void) {                    /* 0 = no se ha podido medir */
  uint32_t s = 0, n, g;
  R(RCC+0x40) |= 1u<<20; (void)R(RCC+0x40);
  R(RCC+0x30) |= 1u<<20; R(RCC+0x30) &= ~(1u<<20);
  R(ADC+0x0C) = 0; R(ADC+0x10) = 0x10000000u; R(ADC+0x14) = 7;
  R(ADC+0x28) = 1u<<12; R(ADC+0x308) |= 1u<<22;        /* referencia interna de 1,2 V */
  R(ADC+0x08) |= 1u<<31;
  for (g = 0; (R(ADC+0x08) >> 31) && g < 20000; g++) { }
  espera(1);
  for (n = 0; n < 20; n++) {
    R(ADC+0x08) |= 1u; espera(2);                      /* el ADC se apaga solo tras cada lectura */
    R(ADC) = 0x1Fu; R(ADC+0x08) |= 4u;
    for (g = 0; !(R(ADC) & 4u) && g < 5000; g++) { }
    if (g >= 5000) { s = 0; break; }
    uint32_t v = R(ADC+0x40); if (n >= 4) s += v;
  }
  R(RCC+0x30) |= 1u<<20; R(RCC+0x30) &= ~(1u<<20);
  R(RCC+0x40) &= ~(1u<<20);
  return s < 16000u ? 0 : (1200u * 4096u * 16u) / s;
}
#define SIN_MEDIDA 255u                                 /* solo se ve el %, sin numero */
static uint32_t porciento(uint32_t mv) {
  if (!mv) return SIN_MEDIDA;
  if (mv >= 4050u) return 100u;
  return mv <= 3200u ? 0u : ((mv - 3200u) * 2u) / 17u;
}
static void pita(uint32_t acento) {
  static const uint16_t PULSO[7] = { 0, 200, 370, 680, 1250, 2300, 65535 };   /* volumen: ciclos encendido */
  uint32_t v = vol, medio = acento ? 5455u : 5854u;    /* 2200 Hz y 2050 Hz: donde mejor suena */
  if (!v) return;
  tono = 0; R(TIM3) = 0; R(GA+BSRR) = MOSFETS;
  uint32_t si = PULSO[v] < medio ? PULSO[v] : medio;   /* como mucho 244 us seguidos */
  tono_si = si - 1u; tono_no = 2u * medio - si - 1u;
  R(RCC+0x3C) |= 1u<<1; (void)R(RCC+0x3C);
  R(TIM3+0x28) = 0; R(TIM3+0x2C) = 100; R(TIM3+0x24) = 0; R(TIM3+0x14) = 1; R(TIM3+0x10) = 0;
  R(TIM3+0x0C) = 1; R(0xE000E100u) = 1u<<16;
  tono = acento ? 600u : 350u;                         /* 60 ms el tiempo 1, 35 ms el resto */
  R(TIM3) = 1;
}

/* ---------- dibujos ---------- */
static void pinta(uint32_t carga, uint32_t solo) {
  uint32_t i;
  limpia();
  numero(previa ? previa : bpm);
  if (solo) { ensena(); return; }
  if (carga) luz(0x11);
  for (i = 0; i <= tiempo; i++) luz(0x21 - i);         /* hexagono izquierdo: tiempo del compas */
  uint32_t k = acc / (MINUTO/6), w = acc / (MINUTO/8);
  for (i = 0; i <= k && i < 6; i++) luz(0x2A - i);     /* derecho: avance del tiempo */
  if (w > 7) w = 7;
  if (tiempo & 1) w = 7 - w;                           /* bordes: pendulo */
  luz(0x35 - w); luz(0x3E - w);
  if (visto) {
    luz(0x22); luz(0x23); luz(0x2B); luz(0x2C);        /* gotas en cada golpe */
    if (!tiempo) { luz(0x24); luz(0x2D);               /* remolinos rojos y logo en el tiempo 1 */
      for (i = 0x13; i <= 0x1B; i++) luz(i);
      for (i = 0x3F; i <= 0x42; i++) luz(i);
      luz(0x36); }
  }
  ensena();
}
static void pinta_bateria(uint32_t pc, uint32_t carga, uint32_t paso) {
  uint32_t n = carga ? paso : pc == SIN_MEDIDA ? 0u : (pc + 16u) / 17u;
  limpia(); luz(0x12);
  if (pc != SIN_MEDIDA) numero(pc);
  if (carga) luz(0x11);
  for (uint32_t i = 0; i < n && i < 6; i++) { luz(0x21 - i); luz(0x2A - i); }
  ensena();
}
static void golpe(void) { visto = 900; pita(tiempo == 0); }

/* ---------- reposo ---------- */
static void suelta_boton(void) { while (sw) { } }

static void duerme(void) {                             /* STOP hasta boton o cargador */
  tono = 0; limpia(); ensena(); espera(20);
  __asm volatile("cpsid i");
  R(TIM3) = 0;
  R(SYST) = 0; R(GA+BSRR) = MOSFETS;
  suelta_pantalla();
  R(GA+PUPDR) = (R(GA+PUPDR) & ~(3u*M2(ALLA))) | 2u*M2(ALLA);
  R(GB+PUPDR) = (R(GB+PUPDR) & ~(3u*M2(ALLB))) | 2u*M2(ALLB);
  R(GF+PUPDR) = (R(GF+PUPDR) & ~(3u*M2(ALLF))) | 2u*M2(ALLF);
  R(RCC+0x3C) |= 1u<<28; (void)R(RCC+0x3C);
  R(EXTI+0x60) = (R(EXTI+0x60) & ~0xFFFF00u) | 0x0100u; /* linea 1 = PB1, 2 = PA2 */
  R(EXTI+0x64) &= ~0xFFFF00FFu;                        /* lineas 4, 6 y 7 = PA4, PA6, PA7 */
  R(EXTI+0x00) |= 0xD6u; R(EXTI+0x80) &= ~0xD6u; R(EXTI+0x84) |= 0xD6u;
  R(EXTI+0x0C) = 0xD6u;
  if (!(R(GA+IDR) & 0x14u) && !cargando()) {
    R(PWR) |= 1u<<14; R(SCB+0x10) |= 4u;
    __asm volatile("sev\n wfe\n wfe");
    R(SCB+0x10) &= ~4u;
  }
  R(EXTI+0x0C) = 0xD6u;
  R(GA+PUPDR) &= ~(3u*M2(ALLA)); R(GB+PUPDR) &= ~(3u*M2(ALLB)); R(GF+PUPDR) &= ~(3u*M2(ALLF));
  reloj();
  __asm volatile("cpsie i");
}

/* Apagado: duerme, o ensena la carga si hay cable. Vuelve al pulsar el boton. */
static void apagado(void) {
  tono = 0; R(TIM3) = 0; limpia(); ensena();           /* en negro: ya se puede soltar */
  suelta_boton();
  int32_t c0 = clics;
  for (;;) {
    if (!cargando()) {
      duerme();
      for (uint32_t i = 0; i < 25u; i++) { espera(100); if (sw || clics != c0) return; }   /* 250 ms */
    } else {
      uint32_t t = 0, pc = porciento(milivoltios());
      while (cargando()) {
        pinta_bateria(pc, 1, t % 7u);
        for (uint32_t i = 0; i < 30u; i++) { espera(100); if (sw || clics != c0) return; }
        if (++t >= 70u) { t = 0; pc = porciento(milivoltios()); }
      }
      limpia(); ensena();
    }
  }
}
/* Al encender: nivel de bateria 1,5 s. Devuelve 0 si no hay bateria suficiente. */
static uint32_t saludo(void) {
  uint32_t mv = milivoltios();
  pinta_bateria(porciento(mv), cargando(), 6);
  espera(15000);
  suelta_boton();
  return !(mv && mv < MV_CORTE && !cargando());
}

static void pinta_volumen(void) {
  limpia(); digito(0x0A, vol);
  for (uint32_t i = 0; i < vol; i++) { luz(0x21 - i); luz(0x2A - i); luz(0x35 - i); luz(0x3E - i); }
  ensena();
}
static void metronomo(void) {                          /* vuelve al apagar */
  uint32_t est = 0, dur = 0, girado = 0, r = 0, vervol = 0, vercom = 0, ultimo = 0;
  uint32_t quieto = 0, medir = 0, bajas = 0, ult = tic;
  int32_t cl = clics;
  tiempo = 0; acc = 0; previa = 0; golpe();
  for (;;) {
    if (ult == tic) continue;
    ult++;
    if (visto) visto--;
    if (vervol && !--vervol) r = 0;
    if (vercom && !--vercom) { previa = 0; r = 0; }
    if (ultimo < 60000u) ultimo++;
    acc += bpm;
    if (acc >= MINUTO) { acc -= MINUTO; if (++tiempo >= compas) tiempo = 0; golpe(); r = 0; }

    uint32_t s = sw;
    if (s != est) { est = s; quieto = 0; r = 0;
      if (s) { dur = 0; girado = 0; }
      else {
        previa = 0; vercom = 0;
        if (!girado && dur < 20000u) {                                   /* pulsacion: compas */
          compas = compas >= 6 ? 2 : compas + 1; previa = compas; vercom = 10000;
          tiempo = 0; acc = 0; golpe(); } } }
    else if (s && !girado) {
      dur++;
      if (dur >= 60000u) { previa = 0; return; }
      if (dur == 20000u || dur == 30000u || dur == 40000u || dur == 50000u) { previa = 6u - dur / 10000u; vercom = 0; r = 0; }
    }
    int32_t d = clics - cl;
    if (d) { cl += d; quieto = 0; r = 0;
      if (s) {                                                           /* pulsado y girando: volumen */
        int32_t v = (int32_t)vol + d;
        vol = v < 0 ? 0u : v > 6 ? 6u : (uint32_t)v;
        girado = 1; previa = 0; vervol = 12000; pita(1);
      } else {
        int32_t b = (int32_t)bpm + (ultimo < 500u ? d * 4 : d);          /* menos de 50 ms entre clics */
        bpm = b < 30 ? 30u : b > 199 ? 199u : (uint32_t)b;
        previa = 0; vercom = 0; vervol = 0; }
      ultimo = 0; }

    if (++quieto >= 36000000u && !cargando()) return;                    /* 1 h sin tocarlo */
    if (++medir >= 100000u) { medir = 0;                                 /* cada 10 s */
      uint32_t mv = milivoltios();
      if (mv && mv < MV_CORTE && !cargando()) { if (++bajas >= 3) return; } else bajas = 0; }
    if (!r) { if (vervol) pinta_volumen(); else pinta(cargando(), est && !girado && dur >= 20000u); }
    if (++r >= 100u) r = 0;
  }
}

__attribute__((noreturn,used)) void principal(void) {
  R(RCC+0x34) |= 0x23; (void)R(RCC+0x34);
  R(GA+BSRR) = MOSFETS;                                /* lo primero: salidas H apagadas */
  R(GA+MODER) = (R(GA+MODER) & ~(3u*M2(MOSFETS))) | M2(MOSFETS);
  R(GA+PUPDR) = (R(GA+PUPDR) & ~((3u<<4)|(3u<<8)|(3u<<12)|(3u<<14)|3u*M2(ALLA)))
              | (2u<<4) | (2u<<8) | (2u<<12) | (2u<<14);
  R(GA+MODER) &= ~((3u<<4)|(3u<<8)|(3u<<12)|(3u<<14)); /* PA2, PA4, PA6, PA7: entradas */
  R(GB+MODER) &= ~0xFu;                                /* PB0 y PB1: entradas */
  R(GB+PUPDR) = (R(GB+PUPDR) & ~0xFu) | 1u;
  /* PA13 y PA14 (programacion) no se tocan nunca */
  R(0xE000ED20u) = 0xC0000000u;                        /* SysTick, menos prioridad que TIM3 */
  reloj();
  __asm volatile("cpsie i");
  for (;;) {
    if (saludo()) metronomo();
    apagado();
  }
}

/* ---------- arranque ---------- */
extern uint32_t _sdata, _edata, _sidata, _sbss, _ebss, _pila;
__attribute__((noreturn,used)) void Reset_Handler(void) {
  volatile uint32_t *d = &_sdata; const uint32_t *o = &_sidata;
  while (d < &_edata) *d++ = *o++;
  for (d = &_sbss; d < &_ebss; ) *d++ = 0;
  principal();
}
__attribute__((noreturn,used)) void Fallo(void) {      /* ante un error: todo apagado y reiniciar */
  R(GA+BSRR) = MOSFETS;
  R(SCB+0x0C) = 0x05FA0004u;
  for (;;) { }
}
__attribute__((section(".vectores"),used)) const void *const vectores[48] = {
  &_pila, (void *)Reset_Handler, (void *)Fallo, (void *)Fallo, 0,0,0,0,0,0,0, (void *)Fallo, 0,0,
  (void *)Fallo, (void *)SysTick_Handler,
  [16 ... 31] = (void *)Fallo, [32] = (void *)TIM3_Handler, [33 ... 47] = (void *)Fallo };
