#ifndef R1_CALCULATOR_H
#define R1_CALCULATOR_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>

/* Zero initialize one per calculator. Only the current number is editable.
 * A nonzero scale starts at the decimal point and grows with each digit. */
struct r1_calculator {
  double value, subtotal;
  uint64_t digits, scale;
  char op, add;
  unsigned char length, error;
  char text[16];
};

static inline const char *r1_calc_display(struct r1_calculator *c) {
  return c->text[0] ? c->text : "0";
}

static inline void r1_calc_error(struct r1_calculator *c) {
  *c = (struct r1_calculator){.error = 1, .text = "Error"};
}

/* Keep full precision for subsequent arithmetic. Reduce the displayed
 * precision if necessary so even the exponent and sign fit together. */
static inline void r1_calc_result(struct r1_calculator *c) {
  if (c->value == 0) c->value = 0; /* suppress negative zero */
  for (int precision = 15; precision >= 8; --precision) {
    int n = snprintf(c->text, sizeof c->text, "%.*g", precision, c->value);
    if (n > 0 && n < (int)sizeof c->text) return;
  }
  r1_calc_error(c);
}

static inline void r1_calculate(struct r1_calculator *c, char key) {
  if (key == 'C') {
    *c = (struct r1_calculator){0};
    return;
  }

  if ((key >= '0' && key <= '9') || key == '.') {
    if (c->length >= sizeof c->text - 1) return;
    c->error = 0;
    if (key == '.') {
      if (c->scale) return;
      if (!c->length) c->text[c->length++] = '0';
      c->scale = 1;
    } else {
      if (c->length == 1 && c->text[0] == '0') c->length = 0;
      c->digits = c->digits * 10 + (unsigned)(key - '0');
      c->scale *= 10;
    }
    c->text[c->length++] = key;
    c->text[c->length] = 0;
    return;
  }

  if (key == '<') {
    if (!c->length) return;
    if (c->scale == 1) {
      c->scale = 0;
    } else {
      c->digits /= 10;
      c->scale /= 10;
    }
    if (c->length > 1) --c->length;
    else c->text[0] = '0';
    c->text[c->length] = 0;
    return;
  }

  int product = key == '*' || key == '/';
  if (c->error || (!product && key != '+' && key != '-' && key != '=')) return;

  /* A second operator replaces the first. Equals with a missing operand
   * reuses the displayed number. Finish products before adding their term. */
  if (c->length || key == '=') {
    double rhs = c->length ? (double)c->digits / (double)(c->scale ? c->scale : 1)
                           : c->value;
    c->length = 0;
    c->digits = c->scale = 0;
    switch (c->op) {
    case '*': c->value *= rhs; break;
    case '/':
      if (rhs == 0) {
        r1_calc_error(c);
        return;
      }
      c->value /= rhs;
      break;
    case '+':
    case '-':
      c->subtotal = c->value;
      c->add = c->op;
      c->value = rhs;
      break;
    default: c->value = rhs; break;
    }
  }
  if (!product && c->add) {
    c->value = c->add == '+' ? c->subtotal + c->value : c->subtotal - c->value;
    c->add = 0;
  }
  if (!isfinite(c->value)) {
    r1_calc_error(c);
    return;
  }
  c->op = key == '=' ? 0 : key;
  r1_calc_result(c);
}
#endif
