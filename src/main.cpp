/*
 * ============================================================
 *  LEITOR / GRAVADOR DE TAGS RFID - MIFARE Classic
 * ============================================================
 *  Modo LEITURA (padrão):
 *    Aproxime a tag — o conteúdo é exibido no Serial.
 *
 *  Modo ESCRITA (pressione o botão):
 *    1. Envie o código pelo Serial Monitor (max 16 chars) + Enter
 *    2. Aproxime a tag — o código é gravado e verificado
 *    3. Retorna automaticamente ao modo leitura
 *
 *  Pressionar o botão novamente cancela e volta ao modo leitura.
 *
 *  LIGAÇÕES:
 *  ┌─────────────────────────────────────────┐
 *  │ MFRC522       │ Arduino Nano            │
 *  ├───────────────┼─────────────────────────┤
 *  │ VCC           │ 3.3V                    │
 *  │ GND           │ GND                     │
 *  │ RST           │ D9                      │
 *  │ SDA (SS)      │ D10                     │
 *  │ MOSI          │ D11                     │
 *  │ MISO          │ D12                     │
 *  │ SCK           │ D13                     │
 *  ├───────────────┼─────────────────────────┤
 *  │ LED VERDE     │ D7  (+ resistor 220Ω)   │
 *  │ LED VERMELHO  │ D6  (+ resistor 220Ω)   │
 *  │ BOTÃO         │ D5  (outro lado → GND)  │
 *  └─────────────────────────────────────────┘
 *  O botão usa o pull-up interno do Arduino (INPUT_PULLUP).
 * ============================================================
 */

#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>

// ===================== PINOS =====================
#define PIN_SS           10
#define PIN_RST           9
#define PIN_LED_VERDE     7
#define PIN_LED_VERMELHO  6
#define PIN_BOTAO         5   // GND ao pressionar (pull-up interno)

// ===================== RFID =====================
const uint8_t BLOCO_GRAVACAO = 4;

MFRC522 rfid(PIN_SS, PIN_RST);
MFRC522::MIFARE_Key chave;

// ===================== ESTADOS =====================
enum Estado {
  LENDO,               // aguarda tag para leitura
  AGUARDANDO_CODIGO,   // aguarda código via Serial
  AGUARDANDO_TAG       // aguarda tag para gravar
};
Estado estado = LENDO;
char codigoPendente[17] = {0};

// ===================== DEBOUNCE =====================
uint32_t ultimoPressionamento = 0;
const uint16_t DEBOUNCE_MS = 300;

// ===================== PROTÓTIPOS =====================
bool     autenticarBloco(uint8_t bloco);
bool     gravarBloco(uint8_t bloco, const char* codigo);
bool     lerBloco(uint8_t bloco, char* saida, uint8_t tamanho);
void     piscarLED(uint8_t pino, uint8_t vezes, uint16_t ms);
void     exibirUID();
void     imprimirModo();

// ===================== SETUP =====================
void setup() {
  Serial.begin(9600);
  SPI.begin();
  rfid.PCD_Init();

  pinMode(PIN_LED_VERDE,    OUTPUT);
  pinMode(PIN_LED_VERMELHO, OUTPUT);
  pinMode(PIN_BOTAO,        INPUT_PULLUP);
  digitalWrite(PIN_LED_VERDE,    LOW);
  digitalWrite(PIN_LED_VERMELHO, LOW);

  for (uint8_t i = 0; i < 6; i++) chave.keyByte[i] = 0xFF;

  Serial.println(F("=============================="));
  Serial.println(F("  LEITOR/GRAVADOR DE TAGS RFID"));
  Serial.println(F("=============================="));
  imprimirModo();
}

// ===================== LOOP =====================
void loop() {

  // ---------- Verifica botão (com debounce) ----------
  if (digitalRead(PIN_BOTAO) == LOW) {
    uint32_t agora = millis();
    if (agora - ultimoPressionamento > DEBOUNCE_MS) {
      ultimoPressionamento = agora;

      if (estado == LENDO) {
        // Entra no modo escrita
        estado = AGUARDANDO_CODIGO;
        Serial.println(F("\n>>> MODO ESCRITA <<<"));
        Serial.println(F("Envie o codigo a gravar (max 16 chars) + Enter:"));
      } else {
        // Cancela e volta ao modo leitura
        estado = LENDO;
        Serial.println(F("\n>>> Cancelado. MODO LEITURA <<<"));
        imprimirModo();
      }

      // Aguarda o botão ser solto antes de continuar
      while (digitalRead(PIN_BOTAO) == LOW);
    }
    return;
  }

  // =========================================================
  //  MODO LEITURA
  // =========================================================
  if (estado == LENDO) {
    if (!rfid.PICC_IsNewCardPresent()) return;
    if (!rfid.PICC_ReadCardSerial())   return;

    Serial.println(F("------------------------------"));
    exibirUID();

    if (!autenticarBloco(BLOCO_GRAVACAO)) {
      Serial.println(F("[ERRO] Falha na autenticacao!"));
      piscarLED(PIN_LED_VERMELHO, 3, 150);
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      return;
    }

    char lido[17] = {0};
    if (!lerBloco(BLOCO_GRAVACAO, lido, sizeof(lido))) {
      Serial.println(F("[ERRO] Falha ao ler bloco!"));
      piscarLED(PIN_LED_VERMELHO, 3, 150);
    } else {
      Serial.print(F("Conteudo: ["));
      Serial.print(lido);
      Serial.println(F("]"));
      piscarLED(PIN_LED_VERDE, 1, 300);
    }

    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    return;
  }

  // =========================================================
  //  MODO ESCRITA — etapa 1: aguarda código via Serial
  // =========================================================
  if (estado == AGUARDANDO_CODIGO) {
    if (!Serial.available()) return;

    String linha = Serial.readStringUntil('\n');
    linha.trim();

    if (linha.length() == 0 || linha.length() > 16) {
      Serial.println(F("[ERRO] Codigo invalido! Use entre 1 e 16 caracteres."));
      Serial.println(F("Envie o codigo a gravar (max 16 chars) + Enter:"));
      return;
    }

    linha.toCharArray(codigoPendente, sizeof(codigoPendente));
    Serial.print(F("Codigo recebido: ["));
    Serial.print(codigoPendente);
    Serial.println(F("] — Aproxime a tag para gravar..."));
    estado = AGUARDANDO_TAG;
    return;
  }

  // =========================================================
  //  MODO ESCRITA — etapa 2: aguarda tag e grava
  // =========================================================
  if (estado == AGUARDANDO_TAG) {
    if (!rfid.PICC_IsNewCardPresent()) return;
    if (!rfid.PICC_ReadCardSerial())   return;

    Serial.println(F("------------------------------"));
    exibirUID();

    if (!autenticarBloco(BLOCO_GRAVACAO)) {
      Serial.println(F("[ERRO] Falha na autenticacao!"));
      piscarLED(PIN_LED_VERMELHO, 3, 150);
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      return;
    }

    Serial.print(F("Gravando: ["));
    Serial.print(codigoPendente);
    Serial.println(F("]..."));

    if (!gravarBloco(BLOCO_GRAVACAO, codigoPendente)) {
      Serial.println(F("[ERRO] Falha ao gravar na tag!"));
      piscarLED(PIN_LED_VERMELHO, 3, 150);
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      return;
    }

    // Lê de volta para verificar
    char lido[17] = {0};
    if (!lerBloco(BLOCO_GRAVACAO, lido, sizeof(lido))) {
      Serial.println(F("[ERRO] Falha ao verificar gravacao!"));
      piscarLED(PIN_LED_VERMELHO, 3, 150);
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      return;
    }

    if (strncmp(lido, codigoPendente, strlen(codigoPendente)) != 0) {
      Serial.println(F("[ERRO] Verificacao falhou! Conteudo diferente."));
      Serial.print(F("  Esperado: ")); Serial.println(codigoPendente);
      Serial.print(F("  Lido:     ")); Serial.println(lido);
      piscarLED(PIN_LED_VERMELHO, 5, 150);
      rfid.PICC_HaltA();
      rfid.PCD_StopCrypto1();
      return;
    }

    Serial.println(F("[OK] Gravacao confirmada!"));
    Serial.print(F("  Codigo na tag: ["));
    Serial.print(lido);
    Serial.println(F("]"));

    digitalWrite(PIN_LED_VERDE, HIGH);
    delay(2000);
    digitalWrite(PIN_LED_VERDE, LOW);

    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();

    // Volta automaticamente ao modo leitura
    Serial.println(F("------------------------------"));
    estado = LENDO;
    imprimirModo();
  }
}

// ===================== FUNÇÕES =====================

void exibirUID() {
  Serial.print(F("UID: "));
  for (uint8_t i = 0; i < rfid.uid.size; i++) {
    if (rfid.uid.uidByte[i] < 0x10) Serial.print(F("0"));
    Serial.print(rfid.uid.uidByte[i], HEX);
    if (i < rfid.uid.size - 1) Serial.print(F(":"));
  }
  Serial.println();
}

void imprimirModo() {
  Serial.println(F(">>> MODO LEITURA — Aproxime a tag..."));
  Serial.println(F("    (Pressione o botao para gravar)"));
}

bool autenticarBloco(uint8_t bloco) {
  MFRC522::StatusCode status = rfid.PCD_Authenticate(
    MFRC522::PICC_CMD_MF_AUTH_KEY_A, bloco, &chave, &(rfid.uid));
  return status == MFRC522::STATUS_OK;
}

bool gravarBloco(uint8_t bloco, const char* codigo) {
  byte buffer[16];
  memset(buffer, 0x00, 16);
  uint8_t len = (uint8_t)strlen(codigo);
  if (len > 16) len = 16;
  memcpy(buffer, codigo, len);
  return rfid.MIFARE_Write(bloco, buffer, 16) == MFRC522::STATUS_OK;
}

bool lerBloco(uint8_t bloco, char* saida, uint8_t tamanho) {
  byte buffer[18];
  byte sz = sizeof(buffer);
  if (rfid.MIFARE_Read(bloco, buffer, &sz) != MFRC522::STATUS_OK) return false;
  uint8_t copiar = (tamanho - 1 < 16) ? tamanho - 1 : 16;
  memcpy(saida, buffer, copiar);
  saida[copiar] = '\0';
  return true;
}

void piscarLED(uint8_t pino, uint8_t vezes, uint16_t ms) {
  for (uint8_t i = 0; i < vezes; i++) {
    digitalWrite(pino, HIGH); delay(ms);
    digitalWrite(pino, LOW);  delay(ms);
  }
}
