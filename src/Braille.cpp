#include "Braille.h"

// Tables live in flash where the board has it, so they cost no RAM.
#if defined(__AVR__)
  #include <avr/pgmspace.h>
#else
  #ifndef PROGMEM
    #define PROGMEM
  #endif
  #ifndef pgm_read_byte
    #define pgm_read_byte(a) (*(const uint8_t*)(a))
  #endif
#endif

// Letter patterns a..z. Bit 0..5 = dot 1..6.
static const uint8_t LETTERS[26] PROGMEM = {
  0x01, 0x03, 0x09, 0x19, 0x11, 0x0B, 0x1B, 0x13, 0x0A, 0x1A, // a..j
  0x05, 0x07, 0x0D, 0x1D, 0x15, 0x0F, 0x1F, 0x17, 0x0E, 0x1E, // k..t
  0x25, 0x27, 0x3A, 0x2D, 0x3D, 0x35                          // u..z
};

static const uint8_t SIGN_CAPITAL = 0x20; // dot 6
static const uint8_t SIGN_NUMBER  = 0x3C; // dots 3,4,5,6
static const uint8_t SIGN_LETTER  = 0x30; // dots 5,6

// Single-cell punctuation, English Braille.
// '(' and ')' share one cell, so a decoded cell comes back as '('.
static const char PUNCT_CHARS[] PROGMEM = {
  ' ', ',', '\'', ';', ':', '.', '!', '?', '-', '(', ')', '"', '/'
};
static const uint8_t PUNCT_CELLS[] PROGMEM = {
  0x00, 0x02, 0x04, 0x06, 0x12, 0x32, 0x16, 0x26, 0x24, 0x36, 0x36, 0x34, 0x0C
};
static const uint8_t PUNCT_COUNT = 13;

BrailleClass Braille;

static uint8_t letterCell(uint8_t index) {
  return pgm_read_byte(&LETTERS[index]);
}

// Index 0..25 of a letter cell, or 0xFF when the cell is not a letter.
static uint8_t letterIndex(uint8_t cell) {
  for (uint8_t i = 0; i < 26; i++) {
    if (letterCell(i) == cell) return i;
  }
  return 0xFF;
}

static uint8_t punctCell(char c) {
  for (uint8_t i = 0; i < PUNCT_COUNT; i++) {
    if ((char)pgm_read_byte(&PUNCT_CHARS[i]) == c) return pgm_read_byte(&PUNCT_CELLS[i]);
  }
  return 0xFF;
}

uint8_t BrailleClass::encode(char c) const {
  if (c >= 'a' && c <= 'z') return letterCell((uint8_t)(c - 'a'));
  if (c >= 'A' && c <= 'Z') return letterCell((uint8_t)(c - 'A'));
  if (c >= '1' && c <= '9') return letterCell((uint8_t)(c - '1')); // 1..9 use a..i
  if (c == '0') return letterCell(9);                              // 0 uses j
  uint8_t p = punctCell(c);
  if (p != 0xFF) return p;
  return 0x00;
}

char BrailleClass::decode(uint8_t cell) const {
  cell &= 0x3F;
  if (cell == 0x00) return ' ';
  uint8_t i = letterIndex(cell);
  if (i != 0xFF) return (char)('a' + i);
  for (uint8_t j = 1; j < PUNCT_COUNT; j++) { // skip space at index 0
    if (pgm_read_byte(&PUNCT_CELLS[j]) == cell) return (char)pgm_read_byte(&PUNCT_CHARS[j]);
  }
  return 0; // signs and unknown cells
}

bool BrailleClass::dot(uint8_t cell, uint8_t n) const {
  if (n < 1 || n > 6) return false;
  return (cell >> (n - 1)) & 0x01;
}

uint8_t BrailleClass::capitalSign() const { return SIGN_CAPITAL; }
uint8_t BrailleClass::numberSign() const  { return SIGN_NUMBER; }
uint8_t BrailleClass::letterSign() const  { return SIGN_LETTER; }

size_t BrailleClass::textToCells(const char* text, uint8_t* cells, size_t maxCells) const {
  if (text == 0 || cells == 0) return 0;

  size_t n = 0;
  bool inNumber = false;
  for (size_t i = 0; text[i] != '\0'; i++) {
    char c = text[i];
    bool isDigit = (c >= '0' && c <= '9');
    bool isLetter = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');

    if (isDigit && !inNumber) {
      if (n >= maxCells) break;
      cells[n++] = SIGN_NUMBER;
      inNumber = true;
    } else if (!isDigit && inNumber) {
      // A letter straight after a number needs the letter sign, or a reader
      // would take it for another digit.
      if (isLetter) {
        if (n >= maxCells) break;
        cells[n++] = SIGN_LETTER;
      }
      inNumber = false;
    }

    if (c >= 'A' && c <= 'Z') {
      if (n >= maxCells) break;
      cells[n++] = SIGN_CAPITAL;
    }

    if (n >= maxCells) break;
    cells[n++] = encode(c);
  }
  return n;
}

size_t BrailleClass::cellsToText(const uint8_t* cells, size_t count,
                                 char* text, size_t maxLen) const {
  if (text == 0 || maxLen == 0) return 0;
  if (cells == 0) { text[0] = '\0'; return 0; }

  size_t n = 0;
  bool capital = false;
  bool inNumber = false;

  for (size_t i = 0; i < count && n + 1 < maxLen; i++) {
    uint8_t cell = cells[i] & 0x3F;

    if (cell == SIGN_CAPITAL) { capital = true;  continue; }
    if (cell == SIGN_NUMBER)  { inNumber = true; continue; }
    if (cell == SIGN_LETTER)  { inNumber = false; continue; }

    if (inNumber) {
      uint8_t index = letterIndex(cell);
      if (index < 10) {
        text[n++] = (index == 9) ? '0' : (char)('1' + index);
        continue;
      }
      inNumber = false; // anything else ends the number
    }

    char c = decode(cell);
    if (c == 0) continue; // unknown cell

    if (capital && c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    capital = false;

    text[n++] = c;
  }

  text[n] = '\0';
  return n;
}
